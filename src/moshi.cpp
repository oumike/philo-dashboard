// SPDX-License-Identifier: GPL-3.0-or-later
#include "moshi.h"

#include <Arduino.h>
#include <LittleFS.h>
#include <esp_random.h>
#include <freertos/FreeRTOS.h>
#include <freertos/idf_additions.h>
#include <freertos/task.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <mutex>

#include "moshi_ssh.h"
#include "net.h"

namespace moshi {

namespace pm = philo::moshi;

namespace {

constexpr const char* kDir = "/moshi";
constexpr const char* kFile = "/moshi/hosts.json";
constexpr const char* kTmp = "/moshi/hosts.tmp";
constexpr const char* kKeyFile = "/moshi/key";

constexpr uint32_t kGraceMs = 3 * 60 * 1000;  // a link outlives its last viewer by this
constexpr uint32_t kFirstBackoffMs = 2000;
constexpr uint32_t kMaxBackoffMs = 60000;
constexpr uint32_t kAuthRetryMs = 30000;           // the key may be added any moment
constexpr uint32_t kIncompatibleRetryMs = 300000;  // an upgrade takes a while
// The gateway pushes on change only, so a quiet socket is normal: ping it,
// and give up if not even a pong comes back.
constexpr uint32_t kPingAfterMs = 30000;
constexpr uint32_t kDeadAfterMs = 75000;
constexpr uint32_t kRotateMs = 10000;  // looking at a blocked agent this device can't answer
constexpr int kMaxMessagesPerPoll = 4;
constexpr uint32_t kStack = 32 * 1024;

struct Host {
  std::string id, name, address, user, hostKey;
  int port = 22;
};

// What one link's task works with; only that task touches it.
struct Session {
  moshi_ssh::Link ssh;
  moshi_ssh::WsClient ws;
  pm::Agents agents;
  pm::Usage usage;
  std::shared_ptr<pm::Card> card;
  Status status = Status::Connecting;
  uint32_t gen = 0;
  uint32_t backoff = 0, nextAt = 0, lastPing = 0;
  std::string watchId, watchSource, watchSession;
  bool watchDirty = false;
  uint32_t watchedSince = 0;
  size_t rotate = 0;
  std::string answeredKey;
  bool active = false;
};

// One host's link. Everything but `s` is guarded by mu.
struct Link {
  std::string hostId;  // "" = a free slot
  uint32_t gen = 0;    // bumped when its host changes or goes: the task starts over
  uint32_t wantedAt = 0;
  bool retryNow = false;
  TaskHandle_t task = nullptr;
  Snapshot snap;
  std::string focusId;
  bool reqPending = false;
  std::string reqPath, reqBody, reqKey;
  Session s;
};

std::mutex mu;
std::vector<Host> hosts;
std::array<Link, kMaxHosts> links;
uint32_t revs = 0;
ssh_key deviceKey = nullptr;  // set once in begin()
std::string keyLine;
JsonDocument agentsFilter, usageFilter;

// Never 0: that is "nothing seen yet".
void bump(Link& l) {
  if (++revs == 0) ++revs;
  l.snap.rev = revs;
}

Host* findHost(const std::string& id) {
  for (Host& h : hosts)
    if (h.id == id) return &h;
  return nullptr;
}

Link* findLink(const std::string& id) {
  if (id.empty()) return nullptr;
  for (Link& l : links)
    if (l.hostId == id) return &l;
  return nullptr;
}

void wake(Link& l) {
  if (l.task) xTaskNotifyGive(l.task);
}

std::string trimmed(const char* s, size_t max) {
  std::string v = s ? s : "";
  while (!v.empty() && isspace(uint8_t(v.front()))) v.erase(v.begin());
  while (!v.empty() && isspace(uint8_t(v.back()))) v.pop_back();
  return v.size() > max ? v.substr(0, max) : v;
}

std::string randomId() {
  static const char* const abc = "abcdefghijklmnopqrstuvwxyz0123456789";
  std::string s;
  for (int i = 0; i < 8; i++) s += abc[esp_random() % 36];
  return s;
}

// Caller holds mu.
void store() {
  JsonDocument d;
  JsonArray arr = d["hosts"].to<JsonArray>();
  for (const Host& h : hosts) {
    JsonObject o = arr.add<JsonObject>();
    o["id"] = h.id;
    o["name"] = h.name;
    o["address"] = h.address;
    o["port"] = h.port;
    o["user"] = h.user;
    if (!h.hostKey.empty()) o["hostKey"] = h.hostKey;
  }
  if (!LittleFS.exists(kDir)) LittleFS.mkdir(kDir);
  File f = LittleFS.open(kTmp, "w");
  if (!f) {
    Serial.println("[moshi] can't write hosts");
    return;
  }
  const bool ok = serializeJson(d, f) > 0;
  f.close();
  if (ok) {
    LittleFS.remove(kFile);
    LittleFS.rename(kTmp, kFile);
  }
}

void load() {
  File f = LittleFS.open(kFile, "r");
  if (!f) return;
  JsonDocument d;
  const bool ok = deserializeJson(d, f) == DeserializationError::Ok;
  f.close();
  if (!ok) return;
  std::lock_guard<std::mutex> l(mu);
  for (JsonObjectConst o : d["hosts"].as<JsonArrayConst>()) {
    Host h;
    h.id = o["id"] | "";
    h.name = o["name"] | "";
    h.address = o["address"] | "";
    h.port = o["port"] | 22;
    h.user = o["user"] | "";
    h.hostKey = o["hostKey"] | "";
    if (!h.id.empty() && hosts.size() < kMaxHosts) hosts.push_back(std::move(h));
  }
}

void loadKey() {
  std::string stored, created;
  if (File f = LittleFS.open(kKeyFile, "r")) {
    stored = f.readString().c_str();
    f.close();
  }
  deviceKey = moshi_ssh::loadOrCreateKey(stored, created);
  if (!created.empty()) {
    if (!LittleFS.exists(kDir)) LittleFS.mkdir(kDir);
    if (File f = LittleFS.open(kKeyFile, "w")) {
      f.print(created.c_str());
      f.close();
    }
  }
  if (deviceKey) keyLine = pm::authorizedKeysLine(moshi_ssh::publicKey(deviceKey), "philo-dashboard");
  else Serial.println("[moshi] no device key");
}

// ---- the link task -------------------------------------------------------------
// Only the task's own Session is touched unlocked; anything in Link takes mu,
// and drops it before anything that blocks.

bool isPending(const Session& s) {
  const pm::Card* c = s.card.get();
  if (!c || c->key().empty() || c->key() == s.answeredKey) return false;
  // Requests can outlive their dialog, so only a blocked agent waits on one.
  // The frame's status reverts to "working" 30 minutes into a block while the
  // tree (read from the screen) still says blocked, so either will do.
  if (c->oversized() || c->blocked()) return true;
  const int i = s.agents.indexOf(s.watchId);
  return i >= 0 && s.agents.list()[i].state == pm::State::Blocked;
}

// Caller holds mu.
void publishLocked(Link& l) {
  Session& s = l.s;
  l.snap.agents = s.agents.list();
  l.snap.workspaces = s.agents.workspaceCount();
  l.snap.loaded = s.agents.loaded();
  l.snap.usage = s.usage.accounts();
  l.snap.watched = s.watchId;
  l.snap.card = s.card;
  l.snap.pending = isPending(s);
  bump(l);
}

void publish(Link& l) {
  std::lock_guard<std::mutex> g(mu);
  if (l.gen == l.s.gen) publishLocked(l);
}

void disconnect(Session& s) {
  s.ws.reset();
  s.ssh.close();
}

// Back to a blank session, e.g. for another host.
void resetSession(Session& s) {
  disconnect(s);
  s.agents.clear();
  s.usage.clear();
  s.card.reset();
  s.status = Status::Connecting;
  s.backoff = s.nextAt = 0;
  s.watchId.clear();
  s.watchSource.clear();
  s.watchSession.clear();
  s.watchDirty = false;
  s.rotate = 0;
  s.answeredKey.clear();
}

void setStatus(Link& l, Status st, const std::string& detail) {
  l.s.status = st;
  std::lock_guard<std::mutex> g(mu);
  if (l.gen != l.s.gen) return;
  l.snap.status = st;
  l.snap.detail = pm::ascii(detail);
  if (st != Status::Online) {
    l.snap.card.reset();
    l.snap.pending = false;
    if (l.reqPending) {
      l.reqPending = false;
      l.snap.sending = false;
      l.snap.result = "Not sent: the connection dropped";
      l.snap.resultSeq++;
    }
  }
  bump(l);
}

void fail(Link& l, Status st, const std::string& detail, bool retry) {
  Session& s = l.s;
  disconnect(s);
  s.card.reset();
  s.nextAt = 0;
  if (retry) {
    uint32_t wait;
    if (st == Status::AuthRefused) {
      wait = kAuthRetryMs;
    } else if (st == Status::Incompatible) {
      wait = kIncompatibleRetryMs;
    } else {
      s.backoff = s.backoff ? std::min(s.backoff * 2, kMaxBackoffMs) : kFirstBackoffMs;
      wait = s.backoff;
    }
    s.nextAt = (millis() + wait) | 1;
    Serial.printf("[moshi] %s; retry in %us\n", detail.c_str(), unsigned(wait / 1000));
  }
  setStatus(l, st, detail);
}

void attempt(Link& l) {
  Session& s = l.s;
  Host h;
  {
    std::lock_guard<std::mutex> g(mu);
    if (const Host* p = findHost(l.hostId)) h = *p;
  }
  disconnect(s);
  if (h.id.empty()) return;
  if (!deviceKey) {
    fail(l, Status::Waiting, "No device key", false);
    return;
  }
  if (!net::connected()) {
    fail(l, Status::Waiting, "Wi-Fi is down", true);
    return;
  }
  Serial.printf("[moshi] connecting to %s@%s:%d\n", h.user.c_str(), h.address.c_str(), h.port);
  const uint32_t t0 = millis();
  moshi_ssh::Result r;
  {
    // The handshake's crypto wants internal RAM, like a TLS one.
    std::lock_guard<std::mutex> tls(net::tlsLock());
    r = s.ssh.connect(h.address, h.port, h.user, h.hostKey, deviceKey);
  }
  {
    std::lock_guard<std::mutex> g(mu);
    if (l.gen == s.gen) l.snap.seenKey = s.ssh.fingerprint();
  }
  switch (r) {
    case moshi_ssh::Result::Ok: break;
    case moshi_ssh::Result::Unreachable: fail(l, Status::Waiting, s.ssh.error(), true); return;
    case moshi_ssh::Result::HostKeyUnknown: fail(l, Status::HostKeyUnknown, "", false); return;
    case moshi_ssh::Result::HostKeyChanged: fail(l, Status::HostKeyChanged, "Pinned " + h.hostKey, false); return;
    case moshi_ssh::Result::AuthRefused: fail(l, Status::AuthRefused, s.ssh.error(), true); return;
  }

  std::string body, version, err;
  const int status = moshi_ssh::request(s.ssh, "GET", "/v1/version", "", body);
  if (status < 0) {
    fail(l, Status::Waiting, s.ssh.error().empty() ? "moshi-hook isn't answering" : s.ssh.error(), true);
    return;
  }
  if (status == 404) {
    fail(l, Status::Incompatible, "moshi-hook is older than 0.3.1", true);
    return;
  }
  if (status != 200) {
    fail(l, Status::Waiting, "/v1/version: HTTP " + std::to_string(status), true);
    return;
  }
  if (!pm::checkVersion(body, version, err)) {
    fail(l, Status::Incompatible, err, true);
    return;
  }
  ssh_channel ch = s.ssh.openGateway();
  if (!ch || !s.ws.open(ch, "/events", err)) {
    fail(l, Status::Waiting, ch ? "/events: " + err : s.ssh.error(), true);
    return;
  }
  s.watchDirty = true;
  s.backoff = s.nextAt = 0;
  s.lastPing = millis();
  Serial.printf("[moshi] online: moshi-hook %s on %s in %u ms\n", version.c_str(), h.name.c_str(),
                unsigned(millis() - t0));
  {
    std::lock_guard<std::mutex> g(mu);
    if (l.gen == s.gen) l.snap.version = version;
  }
  setStatus(l, Status::Online, "");
}

// Picks the agent to watch: the focused one, else a blocked one, rotating
// through them while the watched one has nothing this device can answer.
void steer(Link& l) {
  Session& s = l.s;
  std::string focusId;
  {
    std::lock_guard<std::mutex> g(mu);
    focusId = l.focusId;
  }
  const auto& list = s.agents.list();
  const pm::Agent* target = nullptr;
  const int fi = focusId.empty() ? -1 : s.agents.indexOf(focusId);
  std::vector<int> waiting;
  if (fi >= 0) {
    target = &list[fi];
  } else {
    waiting = s.agents.waitingOrder();
    if (!waiting.empty()) {
      if (s.rotate >= waiting.size()) s.rotate = 0;
      target = &list[waiting[s.rotate]];
    }
  }
  const std::string id = target ? target->id : "";
  const std::string session = target ? target->session : "";
  if (id != s.watchId || session != s.watchSession) {
    s.watchId = id;
    s.watchSource = target ? target->kind : "";
    s.watchSession = session;
    s.card.reset();
    s.watchDirty = true;
    s.watchedSince = millis();
    publish(l);
    return;
  }
  if (fi < 0 && waiting.size() > 1 && millis() - s.watchedSince > kRotateMs &&
      !(isPending(s) && s.card->answerable())) {
    s.rotate++;
    s.watchedSince = millis();
  }
}

void runRequest(Link& l) {
  Session& s = l.s;
  std::string path, body, key;
  {
    std::lock_guard<std::mutex> g(mu);
    if (!l.reqPending) return;
    path = l.reqPath;
    body = l.reqBody;
    key = l.reqKey;
  }
  std::string resp;
  const int status = moshi_ssh::request(s.ssh, "POST", path.c_str(), body, resp, 1024);
  Serial.printf("[moshi] POST %s -> %d %s\n", path.c_str(), status, resp.c_str());
  std::string result;
  if (status == 200) {
    result = "Sent";
  } else if (status == 409) {
    result = "Already answered";  // stale: never retried
  } else if (status < 0) {
    result = "Not sent: no answer from moshi-hook";
  } else {
    JsonDocument e;
    result = "Not sent: ";
    result += (!deserializeJson(e, resp) && e["error"].is<const char*>()) ? pm::ascii(e["error"].as<const char*>())
                                                                         : "HTTP " + std::to_string(status);
  }
  if (status == 200 || status == 409) s.answeredKey = key;
  std::lock_guard<std::mutex> g(mu);
  if (l.gen != s.gen) return;
  l.reqPending = false;
  l.snap.sending = false;
  l.snap.result = result;
  l.snap.resultSeq++;
  publishLocked(l);
}

void handleMessage(Link& l) {
  Session& s = l.s;
  // Tabs carry `"agentStatus":"working"`; only the top-level frame is an object.
  const char* msg = s.ws.message();
  const size_t len = s.ws.messageLength();
  bool changed = false;
  if (strstr(msg, "\"workspaces\":{")) {
    JsonDocument d;
    if (deserializeJson(d, msg, len, DeserializationOption::Filter(agentsFilter)) == DeserializationError::Ok) {
      if (JsonObjectConst ws = d["workspaces"]) changed |= s.agents.update(ws);
    }
  }
  if (!s.watchSession.empty() && strstr(msg, "\"agentStatus\":{")) {
    auto c = std::make_shared<pm::Card>();
    // Frames for a previous watch can still be in flight after a re-watch.
    if (c->parse(msg, len, s.watchSession)) {
      s.card = std::move(c);
      changed = true;
    }
  }
  if (strstr(msg, "\"usage\":[")) {
    JsonDocument d;
    if (deserializeJson(d, msg, len, DeserializationOption::Filter(usageFilter)) == DeserializationError::Ok) {
      if (JsonArrayConst u = d["usage"]) changed |= s.usage.update(u);
    }
  }
  if (changed) publish(l);
}

void pollOnline(Link& l) {
  Session& s = l.s;
  if (!net::connected()) {
    fail(l, Status::Waiting, "Wi-Fi is down", true);
    return;
  }
  steer(l);
  if (s.watchDirty) {
    s.watchDirty = false;
    if (!s.ws.sendText(pm::watchFrame(s.watchSource, s.watchSession))) {
      fail(l, Status::Waiting, "Connection lost", true);
      return;
    }
  }
  runRequest(l);
  for (int i = 0; i < kMaxMessagesPerPoll; i++) {
    const auto p = s.ws.poll();
    if (p == moshi_ssh::WsClient::Poll::Nothing) break;
    if (p == moshi_ssh::WsClient::Poll::Closed) {
      fail(l, Status::Waiting, "Connection lost", true);
      return;
    }
    if (p == moshi_ssh::WsClient::Poll::Oversized) {
      // Workspace frames stay well under the cap; a huge one is a plan.
      if (!s.watchSession.empty()) {
        auto c = std::make_shared<pm::Card>();
        c->markOversized();
        s.card = std::move(c);
        publish(l);
      }
      continue;
    }
    handleMessage(l);
    s.ws.trim();
  }
  const uint32_t now = millis();
  const uint32_t quiet = now - s.ws.lastReceived();
  if (quiet > kDeadAfterMs) {
    fail(l, Status::Waiting, "moshi-hook stopped answering", true);
  } else if (quiet > kPingAfterMs && now - s.lastPing > kPingAfterMs) {
    s.lastPing = now;
    if (!s.ws.sendPing()) fail(l, Status::Waiting, "Connection lost", true);
  }
}

void run(void* arg) {
  Link& l = links[reinterpret_cast<uintptr_t>(arg)];
  Session& s = l.s;
  for (;;) {
    bool active, stale, retryNow;
    {
      std::lock_guard<std::mutex> g(mu);
      stale = l.gen != s.gen;
      s.gen = l.gen;
      active = !l.hostId.empty() && millis() - l.wantedAt < kGraceMs;
      retryNow = l.retryNow;
      l.retryNow = false;
    }
    if (stale || (!active && s.active)) {
      resetSession(s);
      std::lock_guard<std::mutex> g(mu);
      if (l.gen == s.gen && !l.hostId.empty()) {
        l.snap.status = Status::Connecting;
        l.snap.detail.clear();
        l.snap.card.reset();
        l.snap.pending = false;
        // An answer meant for the old session must not reach the new one.
        l.reqPending = false;
        l.snap.sending = false;
        bump(l);
      }
    }
    s.active = active;
    if (!active) {
      ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(5000));
      continue;
    }
    if (retryNow && s.status != Status::Online && s.status != Status::Connecting) {
      s.backoff = 0;
      setStatus(l, Status::Connecting, "");
    }
    switch (s.status) {
      case Status::Connecting: attempt(l); break;
      case Status::Online: pollOnline(l); break;
      default:
        if (s.nextAt && int32_t(millis() - s.nextAt) >= 0) {
          s.nextAt = 0;
          setStatus(l, Status::Connecting, "");  // shown first, attempted on the next round
        }
        break;
    }
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(s.status == Status::Online ? 50 : 250));
  }
}

}  // namespace

// ---- setup and hosts -----------------------------------------------------------

void begin() {
  moshi_ssh::begin();
  pm::Agents::buildFilter(agentsFilter);
  pm::Usage::buildFilter(usageFilter);
  pm::Card().parse("", 0, "");  // builds its filter now, before any task races to
  load();
  loadKey();
}

const char* statusText(Status s) {
  switch (s) {
    case Status::NoHost: return "No host";
    case Status::Connecting: return "Connecting";
    case Status::Online: return "Online";
    case Status::Waiting: return "Offline";
    case Status::HostKeyUnknown: return "Trust host key?";
    case Status::HostKeyChanged: return "Host key changed";
    case Status::AuthRefused: return "Key not authorized";
    case Status::Incompatible: return "Update moshi-hook";
  }
  return "";
}

namespace {

const char* statusId(Status s) {
  switch (s) {
    case Status::NoHost: return "idle";
    case Status::Connecting: return "connecting";
    case Status::Online: return "online";
    case Status::Waiting: return "offline";
    case Status::HostKeyUnknown: return "hostKeyUnknown";
    case Status::HostKeyChanged: return "hostKeyChanged";
    case Status::AuthRefused: return "authRefused";
    case Status::Incompatible: return "incompatible";
  }
  return "";
}

}  // namespace

void toJson(JsonObject out) {
  std::lock_guard<std::mutex> g(mu);
  out["key"] = keyLine;
  JsonArray arr = out["hosts"].to<JsonArray>();
  for (const Host& h : hosts) {
    JsonObject o = arr.add<JsonObject>();
    o["id"] = h.id;
    o["name"] = h.name;
    o["address"] = h.address;
    o["port"] = h.port;
    o["user"] = h.user;
    o["hostKey"] = h.hostKey;
    const Link* l = findLink(h.id);
    // A host no widget shows has no link: "idle".
    const bool live = l && millis() - l->wantedAt < kGraceMs;
    o["status"] = live ? statusId(l->snap.status) : "idle";
    o["detail"] = live ? l->snap.detail : "";
    o["seen"] = l ? l->snap.seenKey : "";
  }
}

bool save(JsonObjectConst in, std::string& id, std::string& err) {
  id = trimmed(in["id"] | "", 16);
  Host next;
  next.name = trimmed(in["name"] | "", 40);
  next.address = trimmed(in["address"] | "", 120);
  next.user = trimmed(in["user"] | "", 64);
  next.port = in["port"] | 22;
  if (next.address.empty() || next.user.empty()) {
    err = "Address and user name are needed";
    return false;
  }
  if (next.address.find_first_of(" /@") != std::string::npos) {
    err = "Just the host name or IP address, please";
    return false;
  }
  if (next.port < 1 || next.port > 65535) {
    err = "That port won't do";
    return false;
  }
  if (next.name.empty()) next.name = next.address;
  std::lock_guard<std::mutex> g(mu);
  if (id.empty()) {
    if (hosts.size() >= kMaxHosts) {
      err = "That is enough hosts";
      return false;
    }
    do next.id = randomId();
    while (findHost(next.id));
    id = next.id;
    hosts.push_back(next);
  } else {
    Host* h = findHost(id);
    if (!h) {
      err = "No such host";
      return false;
    }
    next.id = id;
    // Another machine: its key is another one too.
    next.hostKey = next.address == h->address && next.port == h->port ? h->hostKey : "";
    const bool reconnect = next.address != h->address || next.port != h->port || next.user != h->user ||
                           next.hostKey != h->hostKey;
    *h = next;
    if (Link* l = findLink(id)) {
      l->snap.name = next.name;
      if (reconnect) {
        l->gen++;
        l->snap.seenKey.clear();
      }
      bump(*l);
      wake(*l);
    }
  }
  store();
  return true;
}

bool remove(const std::string& id) {
  std::lock_guard<std::mutex> g(mu);
  auto it = std::find_if(hosts.begin(), hosts.end(), [&](const Host& h) { return h.id == id; });
  if (it == hosts.end()) return false;
  hosts.erase(it);
  if (Link* l = findLink(id)) {
    l->hostId.clear();
    l->gen++;
    l->reqPending = false;
    l->focusId.clear();
    l->snap = Snapshot();
    bump(*l);
    wake(*l);
  }
  store();
  return true;
}

bool trust(const std::string& id, std::string& err) {
  std::lock_guard<std::mutex> g(mu);
  Host* h = findHost(id);
  Link* l = findLink(id);
  if (!h) {
    err = "No such host";
    return false;
  }
  if (!l || l->snap.status != Status::HostKeyUnknown || l->snap.seenKey.empty()) {
    err = "No new host key to trust";
    return false;
  }
  h->hostKey = l->snap.seenKey;
  Serial.printf("[moshi] trusted %s's key %s\n", h->name.c_str(), h->hostKey.c_str());
  store();
  l->retryNow = true;
  wake(*l);
  return true;
}

bool forget(const std::string& id) {
  std::lock_guard<std::mutex> g(mu);
  Host* h = findHost(id);
  if (!h) return false;
  h->hostKey.clear();
  store();
  if (Link* l = findLink(id)) {
    l->retryNow = true;
    wake(*l);
  }
  return true;
}

// ---- the UI --------------------------------------------------------------------

bool view(const std::string& host, Snapshot& out) {
  std::lock_guard<std::mutex> g(mu);
  const Host* h = findHost(host);
  if (!h) {
    if (out.rev == 0 && out.status == Status::NoHost) return false;
    out = Snapshot();
    return true;
  }
  Link* l = findLink(host);
  if (!l) {
    for (Link& free : links)
      if (free.hostId.empty()) {
        l = &free;
        break;
      }
    if (!l) return false;  // can't be: one slot per host
    l->hostId = host;
    l->gen++;
    l->retryNow = false;
    l->focusId.clear();
    l->reqPending = false;
    l->snap = Snapshot();
    l->snap.status = Status::Connecting;
    l->snap.name = h->name;
    bump(*l);
  }
  const bool idle = millis() - l->wantedAt >= kGraceMs;
  l->wantedAt = millis();
  if (!l->task) {
    const uintptr_t slot = l - links.data();
    if (xTaskCreatePinnedToCoreWithCaps(run, "moshi", kStack, reinterpret_cast<void*>(slot), 1, &l->task,
                                        tskNO_AFFINITY, MALLOC_CAP_SPIRAM) != pdPASS) {
      l->task = nullptr;
      Serial.println("[moshi] can't start a link task");
    }
  } else if (idle) {
    wake(*l);
  }
  if (out.rev == l->snap.rev) return false;
  out = l->snap;
  return true;
}

void focus(const std::string& host, const std::string& agentId) {
  std::lock_guard<std::mutex> g(mu);
  if (Link* l = findLink(host)) {
    if (l->focusId == agentId) return;
    l->focusId = agentId;
    wake(*l);
  }
}

bool answer(const std::string& host, const std::string& cardKey, bool approve, const std::vector<int>& choices,
            std::string& err) {
  std::lock_guard<std::mutex> g(mu);
  Link* l = findLink(host);
  if (!l || l->snap.status != Status::Online) {
    err = "Not connected";
    return false;
  }
  const pm::Card* c = l->snap.card.get();
  if (!c || c->key() != cardKey || !l->snap.pending) {
    err = "That request is gone";
    return false;
  }
  if (l->reqPending) {
    err = "Still sending";
    return false;
  }
  std::string body;
  const char* path = c->answerRequest(approve, choices, body);
  if (!path) {
    err = "Answer this one in the terminal";
    return false;
  }
  l->reqPath = path;
  l->reqBody = std::move(body);
  l->reqKey = cardKey;
  l->reqPending = true;
  l->snap.sending = true;
  bump(*l);
  wake(*l);
  return true;
}

void retry(const std::string& host) {
  std::lock_guard<std::mutex> g(mu);
  if (Link* l = findLink(host)) {
    l->retryNow = true;
    wake(*l);
  }
}

}  // namespace moshi
