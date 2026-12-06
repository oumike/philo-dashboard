// SPDX-License-Identifier: GPL-3.0-or-later
#include "calendars.h"

#include <Arduino.h>
#include <LittleFS.h>
#include <esp_random.h>

#include <algorithm>
#include <ctime>
#include <map>
#include <memory>
#include <mutex>

#include "net.h"

namespace calendars {
namespace {

using namespace philo::cal;

constexpr const char* kDir = "/cal";
constexpr const char* kFile = "/cal/accounts.json";
constexpr const char* kTmp = "/cal/accounts.new";
constexpr size_t kIcsMax = 3 * 1024 * 1024;
constexpr size_t kMaxEvents = 200;
constexpr uint32_t kEverySec = 15 * 60;
constexpr size_t kMaxAccounts = 8;

// Philo's own sign-in clients, from the build (tools/set_app_version.py reads
// them from the environment; CI from repository secrets). An account with no
// client ID of its own uses these.
#ifndef PHILO_GOOGLE_CLIENT_ID
#define PHILO_GOOGLE_CLIENT_ID ""
#endif
#ifndef PHILO_GOOGLE_CLIENT_SECRET
#define PHILO_GOOGLE_CLIENT_SECRET ""
#endif
#ifndef PHILO_MS_CLIENT_ID
#define PHILO_MS_CLIENT_ID ""
#endif

struct Account {
  std::string id, kind, name;
  std::string server, user, pass;              // caldav
  std::string clientId, clientSecret, tenant;  // google, microsoft
  std::string refresh, access;
  int64_t accessExp = 0;
  std::string problem;  // why it needs a new sign-in
};

struct SignIn {
  std::string state = "idle";  // idle, browser, waiting, working, done, failed
  std::string code, url, message, verifier, oauthState;
  uint32_t gen = 0;
};

struct List {
  bool busy = false, have = false;
  std::string error;
  std::vector<CalendarInfo> cals;
};

std::mutex mu;  // guards everything above the jobs
std::vector<Account> accounts;
std::map<std::string, SignIn> signins;
std::map<std::string, List> lists;
std::mutex tokenMu;  // one token refresh at a time

struct Job {
  uint32_t at;
  std::function<void()> fn;
};
std::mutex jobMu;
std::vector<Job> jobs;
TaskHandle_t worker = nullptr;

void post(std::function<void()> fn, uint32_t delayMs = 0) {
  {
    std::lock_guard<std::mutex> l(jobMu);
    jobs.push_back({millis() + delayMs, std::move(fn)});
  }
  if (worker) xTaskNotifyGive(worker);
}

void run(void*) {
  for (;;) {
    std::function<void()> fn;
    uint32_t wait = 60000;
    {
      std::lock_guard<std::mutex> l(jobMu);
      const uint32_t now = millis();
      auto pick = jobs.end();
      for (auto it = jobs.begin(); it != jobs.end(); ++it) {
        const int32_t left = int32_t(it->at - now);
        if (left <= 0) {
          if (pick == jobs.end()) pick = it;
        } else {
          wait = std::min<uint32_t>(wait, uint32_t(left));
        }
      }
      if (pick != jobs.end()) {
        fn = std::move(pick->fn);
        jobs.erase(pick);
        wait = 0;
      }
    }
    if (fn) fn();
    else ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(wait));
  }
}

std::string randomText(size_t n) {
  static const char* const abc = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._~";
  std::string s;
  for (size_t i = 0; i < n; ++i) s += abc[esp_random() % 66];
  return s;
}

std::string trimmed(const char* s, size_t max) {
  std::string v = s ? s : "";
  while (!v.empty() && isspace(uint8_t(v.front()))) v.erase(v.begin());
  while (!v.empty() && isspace(uint8_t(v.back()))) v.pop_back();
  return v.size() > max ? v.substr(0, max) : v;
}

int64_t now() { return int64_t(time(nullptr)); }

Account* find(const std::string& id) {
  for (Account& a : accounts)
    if (a.id == id) return &a;
  return nullptr;
}

// Caller holds mu.
void store() {
  JsonDocument d;
  JsonArray arr = d["accounts"].to<JsonArray>();
  for (const Account& a : accounts) {
    JsonObject o = arr.add<JsonObject>();
    o["id"] = a.id;
    o["kind"] = a.kind;
    o["name"] = a.name;
    if (a.kind == "caldav") {
      o["server"] = a.server;
      o["user"] = a.user;
      o["pass"] = a.pass;
    } else {
      o["clientId"] = a.clientId;
      if (!a.clientSecret.empty()) o["clientSecret"] = a.clientSecret;
      if (!a.tenant.empty()) o["tenant"] = a.tenant;
      if (!a.refresh.empty()) o["refresh"] = a.refresh;
      if (!a.problem.empty()) o["problem"] = a.problem;
    }
  }
  if (!LittleFS.exists(kDir)) LittleFS.mkdir(kDir);
  File f = LittleFS.open(kTmp, "w");
  if (!f) {
    Serial.println("[cal] can't write accounts");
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
  for (JsonObjectConst o : d["accounts"].as<JsonArrayConst>()) {
    Account a;
    a.id = o["id"] | "";
    a.kind = o["kind"] | "";
    a.name = o["name"] | "";
    a.server = o["server"] | "";
    a.user = o["user"] | "";
    a.pass = o["pass"] | "";
    a.clientId = o["clientId"] | "";
    a.clientSecret = o["clientSecret"] | "";
    a.tenant = o["tenant"] | "";
    a.refresh = o["refresh"] | "";
    a.problem = o["problem"] | "";
    if (!a.id.empty()) accounts.push_back(std::move(a));
  }
}

const feeds::Headers kForm = {{"Content-Type", "application/x-www-form-urlencoded"}};

feeds::Reply http(const std::string& method, const std::string& url, const std::string& body, feeds::Headers h,
                  size_t max = 512 * 1024) {
  feeds::Call c;
  c.method = method;
  c.url = url;
  c.body = body;
  c.headers = std::move(h);
  return feeds::request(c, max);
}

std::string idOf(const Account& a) {
  if (!a.clientId.empty()) return a.clientId;
  return a.kind == "google" ? PHILO_GOOGLE_CLIENT_ID : a.kind == "microsoft" ? PHILO_MS_CLIENT_ID : "";
}

std::string secretOf(const Account& a) {
  return a.clientId.empty() && a.kind == "google" ? PHILO_GOOGLE_CLIENT_SECRET : a.clientSecret;
}

Provider providerOf(const std::string& kind) { return kind == "google" ? Provider::Google : Provider::Microsoft; }

// Stores a token reply. Caller holds mu.
void keepToken(Account& a, const Token& t) {
  a.access = t.access;
  a.accessExp = now() + t.expiresIn;
  if (!t.refresh.empty() && t.refresh != a.refresh) {
    a.refresh = t.refresh;
    a.problem.clear();
    store();
  }
}

// A fresh access token for an OAuth account, refreshing it when needed.
// Blocks on the network: feeds and the worker task only.
bool accessToken(const std::string& id, std::string& tok, std::string& err) {
  std::lock_guard<std::mutex> once(tokenMu);
  Account copy;
  {
    std::lock_guard<std::mutex> l(mu);
    Account* a = find(id);
    if (!a) {
      err = "Calendar account removed";
      return false;
    }
    if (a->refresh.empty()) {
      err = "Sign in to " + a->name + " on the web page";
      return false;
    }
    if (!a->access.empty() && a->accessExp > now() + 120) {
      tok = a->access;
      return true;
    }
    copy = *a;
  }
  const Provider p = providerOf(copy.kind);
  feeds::Reply r = http("POST", tokenUrl(p, copy.tenant), refreshBody(p, idOf(copy), secretOf(copy), copy.refresh), kForm);
  Token t;
  bool pending = false, slow = false;
  if (!r.status) {
    err = r.error;
    return false;
  }
  if (!parseToken(r.body, t, pending, slow, err)) {
    if (r.status == 400 || r.status == 401) {
      std::lock_guard<std::mutex> l(mu);
      if (Account* a = find(id)) {
        a->refresh.clear();
        a->access.clear();
        a->problem = err;
        store();
      }
    }
    return false;
  }
  std::lock_guard<std::mutex> l(mu);
  Account* a = find(id);
  if (!a) {
    err = "Calendar account removed";
    return false;
  }
  if (t.refresh.empty()) t.refresh = a->refresh;
  keepToken(*a, t);
  tok = a->access;
  return true;
}

void dropAccessToken(const std::string& id) {
  std::lock_guard<std::mutex> l(mu);
  if (Account* a = find(id)) a->access.clear();
}

void setSignIn(const std::string& id, uint32_t gen, const char* state, const std::string& message) {
  std::lock_guard<std::mutex> l(mu);
  SignIn& s = signins[id];
  if (s.gen != gen) return;
  s.state = state;
  s.message = message;
}

void signedIn(const std::string& id, uint32_t gen, Token t) {
  {
    std::lock_guard<std::mutex> l(mu);
    Account* a = find(id);
    SignIn& s = signins[id];
    if (!a || s.gen != gen) return;
    if (t.refresh.empty()) {
      s.state = "failed";
      s.message = a->kind == "google"
                      ? "Google sent no refresh token. Remove the app's access in your Google account, then sign in again."
                      : "No refresh token came back (is offline_access allowed?)";
      return;
    }
    a->problem.clear();
    keepToken(*a, t);
    store();
    s.state = "done";
    s.message = "Signed in";
    s.code.clear();
    s.verifier.clear();
    lists.erase(id);
  }
  feeds::refresh("cal:" + id + ":");
}

void pollMicrosoft(std::string id, uint32_t gen, std::string deviceCode, int interval, uint32_t deadline) {
  Account copy;
  {
    std::lock_guard<std::mutex> l(mu);
    Account* a = find(id);
    if (!a || signins[id].gen != gen) return;
    copy = *a;
  }
  if (int32_t(millis() - deadline) > 0) {
    setSignIn(id, gen, "failed", "The code ran out. Start the sign-in again.");
    return;
  }
  feeds::Reply r = http("POST", tokenUrl(Provider::Microsoft, copy.tenant),
                        deviceTokenBody(Provider::Microsoft, idOf(copy), "", deviceCode), kForm);
  Token t;
  bool pending = false, slow = false;
  std::string err;
  if (r.status && parseToken(r.body, t, pending, slow, err)) {
    signedIn(id, gen, t);
    return;
  }
  if (!r.status) pending = true;  // network trouble: keep trying until the code runs out
  if (!pending) {
    setSignIn(id, gen, "failed", err);
    return;
  }
  if (slow) interval += 5;
  post([=]() { pollMicrosoft(id, gen, deviceCode, interval, deadline); }, interval * 1000);
}

void startMicrosoft(std::string id, uint32_t gen) {
  Account copy;
  {
    std::lock_guard<std::mutex> l(mu);
    Account* a = find(id);
    if (!a || signins[id].gen != gen) return;
    copy = *a;
  }
  feeds::Reply r = http("POST", deviceCodeUrl(Provider::Microsoft, copy.tenant),
                        deviceCodeBody(Provider::Microsoft, idOf(copy)), kForm);
  DeviceCode dc;
  std::string err;
  if (!r.status) {
    setSignIn(id, gen, "failed", r.error);
    return;
  }
  if (!parseDeviceCode(r.body, dc, err)) {
    Token t;
    bool pending, slow;
    std::string why;
    parseToken(r.body, t, pending, slow, why);  // Microsoft explains in the token error shape
    setSignIn(id, gen, "failed", why.empty() ? err : why);
    return;
  }
  {
    std::lock_guard<std::mutex> l(mu);
    SignIn& s = signins[id];
    if (s.gen != gen) return;
    s.state = "waiting";
    s.code = dc.userCode;
    s.url = dc.verifyUrl;
    s.message = "";
  }
  const uint32_t deadline = millis() + uint32_t(dc.expiresIn) * 1000;
  post([=]() { pollMicrosoft(id, gen, dc.deviceCode, dc.interval, deadline); }, dc.interval * 1000);
}

void exchangeGoogle(std::string id, uint32_t gen, std::string code) {
  Account copy;
  std::string verifier;
  {
    std::lock_guard<std::mutex> l(mu);
    Account* a = find(id);
    if (!a || signins[id].gen != gen) return;
    copy = *a;
    verifier = signins[id].verifier;
  }
  feeds::Reply r = http("POST", tokenUrl(Provider::Google, ""),
                        googleCodeBody(idOf(copy), secretOf(copy), code, verifier), kForm);
  Token t;
  bool pending, slow;
  std::string err;
  if (!r.status) {
    setSignIn(id, gen, "failed", r.error);
    return;
  }
  if (!parseToken(r.body, t, pending, slow, err)) {
    setSignIn(id, gen, "failed", err + ". Start the sign-in again.");
    return;
  }
  signedIn(id, gen, t);
}

// ---- calendar lists ----

feeds::Headers davHeaders(const Account& a, const char* depth) {
  return {{"Authorization", basicAuth(a.user, a.pass)},
          {"Depth", depth},
          {"Content-Type", "application/xml; charset=utf-8"}};
}

std::string davError(const feeds::Reply& r) {
  if (r.status == 401 || r.status == 403) return "Wrong user name or password (many services need an app password)";
  if (!r.error.empty()) return r.error;
  return "That server does not answer like a CalDAV server";
}

bool davList(const Account& a, std::vector<CalendarInfo>& out, std::string& err) {
  std::string base = a.server;
  if (base.find("://") == std::string::npos) base = "https://" + base;
  std::string href, e;
  feeds::Reply r = http("PROPFIND", base, davPrincipalBody(), davHeaders(a, "0"));
  if (r.status == 401 || r.status == 403) {
    err = davError(r);
    return false;
  }
  if (!(r.status == 207 && parseDavHref(r.body, "current-user-principal", href, e))) {
    const std::string wk = resolveUrl(base, "/.well-known/caldav");
    r = http("PROPFIND", wk, davPrincipalBody(), davHeaders(a, "0"));
    if (!(r.status == 207 && parseDavHref(r.body, "current-user-principal", href, e))) {
      err = davError(r);
      return false;
    }
    base = wk;
  }
  const std::string principal = resolveUrl(base, href);
  r = http("PROPFIND", principal, davHomeBody(), davHeaders(a, "0"));
  std::string home;
  if (!(r.status == 207 && parseDavHref(r.body, "calendar-home-set", home, e))) {
    err = davError(r);
    return false;
  }
  const std::string homeUrl = resolveUrl(principal, home);
  r = http("PROPFIND", homeUrl, davCalendarsBody(), davHeaders(a, "1"));
  if (r.status != 207 || !parseDavCalendars(r.body, out, err)) {
    if (r.status != 207) err = davError(r);
    return false;
  }
  for (CalendarInfo& c : out) c.id = resolveUrl(homeUrl, c.id);
  return true;
}

bool oauthList(const Account& a, std::vector<CalendarInfo>& out, std::string& err) {
  std::string tok;
  if (!accessToken(a.id, tok, err)) return false;
  const bool google = a.kind == "google";
  feeds::Reply r = http("GET", google ? kGoogleCalendarsUrl : kGraphCalendarsUrl, "", {{"Authorization", "Bearer " + tok}});
  if (r.status == 401) dropAccessToken(a.id);
  if (!r.status) {
    err = r.error;
    return false;
  }
  if (google ? parseGoogleCalendars(r.body, out, err) : parseGraphCalendars(r.body, out, err)) return true;
  if (!r.error.empty() && err == "Bad reply from the service") err = r.error;
  return false;
}

void fetchList(std::string id) {
  Account copy;
  {
    std::lock_guard<std::mutex> l(mu);
    Account* a = find(id);
    if (!a) return;
    copy = *a;
  }
  std::vector<CalendarInfo> cals;
  std::string err;
  bool ok;
  if (!net::connected() || !net::timeSet()) {
    ok = false;
    err = "Not online yet";
  } else {
    ok = copy.kind == "caldav" ? davList(copy, cals, err) : oauthList(copy, cals, err);
  }
  std::lock_guard<std::mutex> l(mu);
  if (!find(id)) return;
  List& li = lists[id];
  li.busy = false;
  li.have = ok;
  li.error = ok ? "" : err;
  li.cals = std::move(cals);
}

// Local midnight today (or the 1st) and `days` later (or the next month's 1st,
// whichever is later).
void window(int days, bool fromMonthStart, int64_t& from, int64_t& to) {
  const time_t t = time(nullptr);
  struct tm lt;
  localtime_r(&t, &lt);
  const int y = lt.tm_year + 1900, m = lt.tm_mon + 1;
  from = localToUtc(y, m, fromMonthStart ? 1 : lt.tm_mday, 0, 0, 0);
  to = localToUtc(y, m, lt.tm_mday + days, 0, 0, 0);
  if (fromMonthStart) to = std::max(to, localToUtc(y, m + 1, 1, 0, 0, 0));
}

}  // namespace

void begin() {
  load();
  if (!worker) xTaskCreate(run, "calendars", 16 * 1024, nullptr, 1, &worker);
}

bool hasBuiltIn(const std::string& kind) {
  if (kind == "google") return *PHILO_GOOGLE_CLIENT_ID && *PHILO_GOOGLE_CLIENT_SECRET;
  return kind == "microsoft" && *PHILO_MS_CLIENT_ID;
}

void toJson(JsonArray out) {
  std::lock_guard<std::mutex> l(mu);
  for (const Account& a : accounts) {
    JsonObject o = out.add<JsonObject>();
    o["id"] = a.id;
    o["kind"] = a.kind;
    o["name"] = a.name;
    if (a.kind == "caldav") {
      o["server"] = a.server;
      o["user"] = a.user;
      o["hasPassword"] = !a.pass.empty();
    } else {
      o["clientId"] = a.clientId;
      o["hasSecret"] = !a.clientSecret.empty();
      o["builtIn"] = a.clientId.empty();
      if (a.kind == "microsoft") o["tenant"] = a.tenant;
      o["signedIn"] = !a.refresh.empty();
      if (!a.problem.empty()) o["problem"] = a.problem;
    }
  }
}

bool save(JsonObjectConst in, std::string& id, std::string& err) {
  id = trimmed(in["id"] | "", 16);
  std::lock_guard<std::mutex> l(mu);
  Account fresh;
  Account* a = nullptr;
  if (id.empty()) {
    if (accounts.size() >= kMaxAccounts) {
      err = "That is enough accounts";
      return false;
    }
    fresh.kind = trimmed(in["kind"] | "", 16);
    if (fresh.kind != "caldav" && fresh.kind != "google" && fresh.kind != "microsoft") {
      err = "Unknown kind of account";
      return false;
    }
    a = &fresh;
  } else {
    a = find(id);
    if (!a) {
      err = "No such account";
      return false;
    }
  }
  Account next = *a;
  next.name = trimmed(in["name"] | "", 40);
  if (next.name.empty())
    next.name = next.kind == "caldav" ? "CalDAV" : next.kind == "google" ? "Google" : "Microsoft";
  bool credsChanged = false;
  if (next.kind == "caldav") {
    next.server = trimmed(in["server"] | "", 300);
    next.user = trimmed(in["user"] | "", 200);
    const std::string pass = trimmed(in["pass"] | "", 300);
    if (!pass.empty()) next.pass = pass;
    if (next.server.empty() || next.user.empty() || next.pass.empty()) {
      err = "Server, user name and password are needed";
      return false;
    }
    if (next.server.find("http://") != 0 && next.server.find("https://") != 0) next.server = "https://" + next.server;
    credsChanged = next.server != a->server || next.user != a->user || next.pass != a->pass;
  } else {
    next.clientId = trimmed(in["clientId"] | "", 200);
    const std::string secret = trimmed(in["clientSecret"] | "", 200);
    if (!secret.empty()) next.clientSecret = secret;
    if (next.clientId.empty()) next.clientSecret.clear();
    if (next.kind == "microsoft") {
      next.tenant = trimmed(in["tenant"] | "", 64);
      if (next.tenant.empty() || next.clientId.empty()) next.tenant = "common";
    }
    if (next.clientId.empty() && !hasBuiltIn(next.kind)) {
      err = next.kind == "google" ? "Client ID and client secret are needed" : "Application (client) ID is needed";
      return false;
    }
    if (!next.clientId.empty() && next.kind == "google" && next.clientSecret.empty()) {
      err = "Client ID and client secret are needed";
      return false;
    }
    credsChanged = next.clientId != a->clientId || next.clientSecret != a->clientSecret || next.tenant != a->tenant;
    if (credsChanged && !id.empty()) {
      next.refresh.clear();
      next.access.clear();
    }
  }
  if (id.empty()) {
    do next.id = randomText(8);
    while (next.id.find_first_of("-.~_") != std::string::npos || find(next.id));
    accounts.push_back(next);
    id = next.id;
  } else {
    *a = next;
  }
  if (credsChanged) lists.erase(id);
  store();
  feeds::refresh("cal:" + id + ":");
  return true;
}

bool remove(const std::string& id) {
  std::lock_guard<std::mutex> l(mu);
  auto it = std::find_if(accounts.begin(), accounts.end(), [&](const Account& a) { return a.id == id; });
  if (it == accounts.end()) return false;
  accounts.erase(it);
  signins[id].gen++;  // stops a sign-in in progress
  signins.erase(id);
  lists.erase(id);
  store();
  return true;
}

bool startSignIn(const std::string& id, const std::string& origin, std::string& url, std::string& err) {
  std::lock_guard<std::mutex> l(mu);
  Account* a = find(id);
  if (!a || a->kind == "caldav") {
    err = "No such account";
    return false;
  }
  if (a->kind == "google" && !deviceOrigin(origin)) {
    err = "Open the web page over http:// to sign in";
    return false;
  }
  SignIn& s = signins[id];
  const uint32_t gen = ++s.gen;
  s.code.clear();
  s.url.clear();
  s.message.clear();
  if (a->kind == "google") {
    std::string nonce;
    do nonce = randomText(20);
    while (nonce.find_first_of("-.~_") != std::string::npos);
    s.verifier = randomText(64);
    s.oauthState = googleState(nonce, origin);
    s.url = googleAuthUrl(idOf(*a), pkceChallenge(s.verifier), s.oauthState);
    s.state = "browser";
    url = s.url;
    return true;
  }
  s.state = "working";
  const std::string acct = id;
  post([acct, gen]() { startMicrosoft(acct, gen); });
  return true;
}

bool finishGoogle(const std::string& id, const std::string& pasted, std::string& err) {
  std::string code, state;
  if (!parseRedirect(pasted, code, state, err)) return false;
  std::lock_guard<std::mutex> l(mu);
  SignIn& s = signins[id];
  if (!find(id) || s.state != "browser") {
    err = "Start the sign-in first";
    return false;
  }
  if (!state.empty() && state != s.oauthState) {
    err = "That address is from an older sign-in. Use the newest one.";
    return false;
  }
  s.state = "working";
  s.message.clear();
  const uint32_t gen = s.gen;
  const std::string acct = id;
  post([acct, gen, code]() { exchangeGoogle(acct, gen, code); });
  return true;
}

bool finishGoogleReturn(const std::string& state, const std::string& code, const std::string& error,
                        std::string& err) {
  std::lock_guard<std::mutex> l(mu);
  for (auto& [id, s] : signins) {
    if (s.state != "browser" || s.oauthState.empty() || s.oauthState != state || !find(id)) continue;
    if (!error.empty() || code.empty()) {
      s.state = "failed";
      s.message = error == "access_denied" ? "Sign-in was cancelled" : "Google said: " + (error.empty() ? "no code" : error);
      err = s.message;
      return false;
    }
    s.state = "working";
    s.message.clear();
    const uint32_t gen = s.gen;
    const std::string acct = id;
    post([acct, gen, code]() { exchangeGoogle(acct, gen, code); });
    return true;
  }
  err = "This sign-in is not waiting any more. Start it again from the web page.";
  return false;
}

void signInJson(const std::string& id, JsonObject out) {
  std::lock_guard<std::mutex> l(mu);
  auto it = signins.find(id);
  if (it == signins.end()) {
    out["state"] = "idle";
    return;
  }
  out["state"] = it->second.state;
  if (!it->second.code.empty()) out["code"] = it->second.code;
  if (!it->second.url.empty()) out["url"] = it->second.url;
  if (!it->second.message.empty()) out["message"] = it->second.message;
}

bool startList(const std::string& id, std::string& err) {
  std::lock_guard<std::mutex> l(mu);
  if (!find(id)) {
    err = "No such account";
    return false;
  }
  List& li = lists[id];
  if (li.busy) return true;
  li.busy = true;
  const std::string acct = id;
  post([acct]() { fetchList(acct); });
  return true;
}

void listJson(const std::string& id, JsonObject out) {
  std::lock_guard<std::mutex> l(mu);
  auto it = lists.find(id);
  if (it == lists.end()) {
    out["busy"] = false;
    return;
  }
  out["busy"] = it->second.busy;
  if (!it->second.error.empty()) out["error"] = it->second.error;
  if (it->second.have) {
    JsonArray a = out["calendars"].to<JsonArray>();
    for (const CalendarInfo& c : it->second.cals) {
      JsonObject o = a.add<JsonObject>();
      o["id"] = c.id;
      o["name"] = c.name;
    }
  }
}

feeds::Request feed(const std::string& account, const std::string& calendar, const std::string& url, int days,
                    bool fromMonthStart) {
  days = std::clamp(days, 1, 62);
  feeds::Request r;
  r.everySec = kEverySec;
  auto win = std::make_shared<std::pair<int64_t, int64_t>>();
  const std::string tail = std::to_string(days) + (fromMonthStart ? "m" : "");

  if (account.empty()) {
    r.key = "cal::" + url + ":" + tail;
    r.url = icsUrl(url);
    r.maxBytes = kIcsMax;
    r.headers = {{"Accept", "text/calendar, */*"}};
    r.prepare = [win, days, fromMonthStart, url](feeds::Call& c, std::string& err) {
      if (url.empty()) {
        err = "Add an iCal link in the widget's options";
        return false;
      }
      window(days, fromMonthStart, win->first, win->second);
      return true;
    };
    r.digest = [win](int status, std::string& body, std::string& err) {
      if (status < 200 || status >= 300) {
        if (status == 401 || status == 403 || status == 404) err = "That calendar link no longer works";
        return false;
      }
      Events ev;
      if (!parseIcs(body, win->first, win->second, kMaxEvents, ev, err)) return false;
      body = eventsToJson(ev);
      return true;
    };
    return r;
  }

  r.key = "cal:" + account + ":" + calendar + ":" + tail;
  r.url = r.key;  // replaced in prepare
  std::string kind;
  {
    std::lock_guard<std::mutex> l(mu);
    if (Account* a = find(account)) kind = a->kind;
  }
  if (kind == "caldav") {
    r.prepare = [win, days, fromMonthStart, account, calendar](feeds::Call& c, std::string& err) {
      if (calendar.empty()) {
        err = "Pick a calendar in the widget's options";
        return false;
      }
      std::string user, pass;
      {
        std::lock_guard<std::mutex> l(mu);
        Account* a = find(account);
        if (!a) {
          err = "Calendar account removed";
          return false;
        }
        user = a->user;
        pass = a->pass;
      }
      window(days, fromMonthStart, win->first, win->second);
      c.url = calendar;
      c.method = "REPORT";
      c.body = davReportBody(win->first, win->second);
      c.headers = {{"Authorization", basicAuth(user, pass)},
                   {"Depth", "1"},
                   {"Content-Type", "application/xml; charset=utf-8"}};
      return true;
    };
    r.maxBytes = kIcsMax;
    r.digest = [win](int status, std::string& body, std::string& err) {
      if (status < 200 || status >= 300) {
        if (status == 401 || status == 403) err = "Wrong user name or password";
        return false;
      }
      Events ev;
      if (!parseDavReport(body, win->first, win->second, kMaxEvents, ev, err)) return false;
      body = eventsToJson(ev);
      return true;
    };
    return r;
  }

  const bool google = kind == "google";
  r.prepare = [win, days, fromMonthStart, account, calendar, google, kind](feeds::Call& c, std::string& err) {
    if (kind.empty()) {
      err = "Calendar account removed";
      return false;
    }
    std::string tok;
    if (!accessToken(account, tok, err)) return false;
    window(days, fromMonthStart, win->first, win->second);
    c.url = google ? googleEventsUrl(calendar, win->first, win->second) : graphEventsUrl(calendar, win->first, win->second);
    c.headers = {{"Authorization", "Bearer " + tok}};
    if (!google) c.headers.push_back({"Prefer", "outlook.timezone=\"UTC\""});
    return true;
  };
  r.digest = [account, google](int status, std::string& body, std::string& err) {
    Events ev;
    if (status == 401) {
      dropAccessToken(account);
      err = "Signing in again...";
      return false;
    }
    if (status < 200 || status >= 300) {
      // Both services explain errors in JSON; the parsers pull the message out.
      google ? parseGoogleEvents(body, 1, ev, err) : parseGraphEvents(body, 1, ev, err);
      if (err == "Bad reply from the service") err.clear();
      return false;
    }
    if (!(google ? parseGoogleEvents(body, kMaxEvents, ev, err) : parseGraphEvents(body, kMaxEvents, ev, err))) return false;
    body = eventsToJson(ev);
    return true;
  };
  return r;
}

}  // namespace calendars
