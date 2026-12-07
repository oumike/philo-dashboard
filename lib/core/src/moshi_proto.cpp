// SPDX-License-Identifier: GPL-3.0-or-later
#include "moshi_proto.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace philo::moshi {

State parseState(const char* s) {
  if (!s) return State::Unknown;
  if (!strcmp(s, "blocked")) return State::Blocked;
  if (!strcmp(s, "done")) return State::Done;
  if (!strcmp(s, "working")) return State::Working;
  if (!strcmp(s, "idle")) return State::Idle;
  return State::Unknown;
}

const char* stateName(State s) {
  switch (s) {
    case State::Blocked: return "blocked";
    case State::Done: return "done";
    case State::Working: return "working";
    case State::Idle: return "idle";
    default: return "unknown";
  }
}

// ---- agents --------------------------------------------------------------------

void Agents::buildFilter(JsonDocument& filter) {
  JsonObject g = filter["workspaces"]["groups"][0].to<JsonObject>();
  g["label"] = true;
  JsonObject t = g["children"][0].to<JsonObject>();
  for (const char* k : {"id", "label", "agent", "agentStatus", "sessionId", "title", "cwd", "statusChangedAt",
                        "statusChangedAtApprox"})
    t[k] = true;
}

namespace {

int rank(const Agent& a) {
  if (a.state == State::Blocked) return 0;
  if (a.unseen || a.state == State::Done) return 1;
  return 2;
}

bool sameVisible(const Agent& a, const Agent& b) {
  return a.id == b.id && a.state == b.state && a.title == b.title && a.workspace == b.workspace &&
         a.kind == b.kind && a.changedAt == b.changedAt && a.unseen == b.unseen && a.tab == b.tab &&
         a.session == b.session;
}

}  // namespace

bool Agents::update(JsonObjectConst workspaces) {
  std::vector<Agent> next;
  int groups = 0;
  for (JsonObjectConst g : workspaces["groups"].as<JsonArrayConst>()) {
    groups++;
    for (JsonObjectConst t : g["children"].as<JsonArrayConst>()) {
      if (!t["agent"].is<const char*>()) continue;  // a shell tab
      Agent a;
      a.id = t["id"] | "";
      a.workspace = g["label"] | "";
      a.tab = t["label"] | "";
      a.kind = t["agent"] | "";
      a.session = t["sessionId"] | "";
      a.title = t["title"] | "";
      a.cwd = t["cwd"] | "";
      a.state = parseState(t["agentStatus"]);
      a.changedAt = t["statusChangedAt"] | 0.0;
      a.approx = t["statusChangedAtApprox"] | false;
      const int old = indexOf(a.id);
      if (old >= 0) {
        const Agent& prev = list_[old];
        const bool wasBusy = prev.state == State::Working || prev.state == State::Blocked;
        const bool nowFinished = a.state == State::Done || a.state == State::Idle;
        a.unseen = (prev.unseen || (wasBusy && nowFinished)) && a.state != State::Working;
      }
      next.push_back(std::move(a));
    }
  }
  std::stable_sort(next.begin(), next.end(), [](const Agent& a, const Agent& b) {
    const int ra = rank(a), rb = rank(b);
    if (ra != rb) return ra < rb;
    return a.changedAt > b.changedAt;
  });
  bool changed = !loaded_ || next.size() != list_.size() || groups != workspaces_;
  for (size_t i = 0; !changed && i < next.size(); i++) changed = !sameVisible(next[i], list_[i]);
  list_ = std::move(next);
  workspaces_ = groups;
  loaded_ = true;
  return changed;
}

void Agents::clear() {
  list_.clear();
  workspaces_ = 0;
  loaded_ = false;
}

int Agents::indexOf(const std::string& id) const {
  for (size_t i = 0; i < list_.size(); i++)
    if (list_[i].id == id) return int(i);
  return -1;
}

int Agents::count(State s) const {
  int n = 0;
  for (const Agent& a : list_) n += a.state == s;
  return n;
}

bool Agents::markSeen(const std::string& id) {
  const int i = indexOf(id);
  if (i < 0 || !list_[i].unseen) return false;
  list_[i].unseen = false;
  return true;
}

std::vector<int> Agents::waitingOrder() const {
  std::vector<int> out;
  for (size_t i = 0; i < list_.size(); i++)
    if (list_[i].state == State::Blocked && !list_[i].session.empty()) out.push_back(int(i));
  std::stable_sort(out.begin(), out.end(), [&](int x, int y) { return list_[x].changedAt < list_[y].changedAt; });
  return out;
}

// ---- usage ---------------------------------------------------------------------

namespace {

constexpr size_t kMaxAccounts = 6, kMaxWindows = 4;

// Days since 1970-01-01 of a proleptic Gregorian date (Howard Hinnant's algorithm).
long daysFromCivil(int y, unsigned m, unsigned d) {
  y -= m <= 2;
  const long era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = unsigned(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + long(doe) - 719468;
}

}  // namespace

time_t parseIsoTime(const char* s) {
  if (!s) return 0;
  int y, mo, d, h, mi, sec, n = 0;
  if (sscanf(s, "%4d-%2d-%2dT%2d:%2d:%2d%n", &y, &mo, &d, &h, &mi, &sec, &n) != 6) return 0;
  if (mo < 1 || mo > 12 || d < 1 || d > 31) return 0;
  const char* p = s + n;
  if (*p == '.')
    while (isdigit(uint8_t(*++p))) {
    }
  long offset = 0;
  if (*p == '+' || *p == '-') {
    int oh = 0, om = 0;
    if (sscanf(p + 1, "%2d:%2d", &oh, &om) >= 1) offset = (oh * 3600L + om * 60L) * (*p == '-' ? -1 : 1);
  }
  return time_t(daysFromCivil(y, mo, d) * 86400L + h * 3600L + mi * 60L + sec - offset);
}

void Usage::buildFilter(JsonDocument& filter) {
  JsonObject a = filter["usage"][0].to<JsonObject>();
  a["agent"] = true;
  a["accountLabel"] = true;
  JsonObject w = a["windows"][0].to<JsonObject>();
  w["label"] = true;
  w["usedPercentage"] = true;
  w["resetsAt"] = true;
}

bool Usage::update(JsonArrayConst accounts) {
  std::vector<UsageAccount> next;
  for (JsonObjectConst a : accounts) {
    if (next.size() >= kMaxAccounts) break;
    UsageAccount acc;
    acc.agent = a["agent"] | "";
    acc.label = a["accountLabel"] | "";
    for (JsonObjectConst w : a["windows"].as<JsonArrayConst>()) {
      if (acc.windows.size() >= kMaxWindows) break;
      UsageWindow win;
      win.label = w["label"] | "";
      win.used = std::clamp(int(std::lround(w["usedPercentage"] | 0.0)), 0, 999);
      win.resetsAt = parseIsoTime(w["resetsAt"] | "");
      acc.windows.push_back(std::move(win));
    }
    next.push_back(std::move(acc));
  }
  const bool changed = !received_ || next != accounts_;
  accounts_ = std::move(next);
  received_ = true;
  return changed;
}

void Usage::clear() {
  accounts_.clear();
  received_ = false;
}

// ---- the pending request -------------------------------------------------------

void Card::buildFilter(JsonDocument& filter) {
  JsonObject s = filter["agentStatus"].to<JsonObject>();
  s["source"] = true;
  s["session"] = true;
  s["status"] = true;
  JsonObject a = s["pendingApproval"].to<JsonObject>();
  for (const char* k : {"actionId", "title", "message", "toolName"}) a[k] = true;
  s["planMenu"]["title"] = true;
  s["planMenu"]["options"] = true;
  JsonObject p = s["pendingPrompt"].to<JsonObject>();
  for (const char* k : {"kind", "toolUseId", "plan"}) p[k] = true;
  JsonObject q = p["questions"][0].to<JsonObject>();
  for (const char* k : {"question", "header", "multiSelect"}) q[k] = true;
  q["options"][0]["label"] = true;
  q["options"][0]["description"] = true;
}

bool Card::parse(const char* frame, size_t len, const std::string& session) {
  static const JsonDocument filter = [] {
    JsonDocument f;
    buildFilter(f);
    return f;
  }();
  doc_.clear();
  oversized_ = false;
  key_.clear();
  if (deserializeJson(doc_, frame, len, DeserializationOption::Filter(filter)) != DeserializationError::Ok ||
      !status() || session != this->session()) {
    doc_.clear();
    return false;
  }
  switch (kind()) {
    case Kind::Approval: key_ = std::string("a:") + (approval()["actionId"] | ""); break;
    case Kind::Plan: key_ = std::string("p:") + (prompt()["toolUseId"] | ""); break;
    case Kind::Question: key_ = std::string("q:") + (prompt()["toolUseId"] | ""); break;
    case Kind::Menu: key_ = std::string("m:") + menuTitle(); break;
    case Kind::None: break;
  }
  return true;
}

void Card::markOversized() {
  doc_.clear();
  oversized_ = true;
  key_ = "oversized";
}

bool Card::blocked() const { return !strcmp(status()["status"] | "", "blocked"); }

Card::Kind Card::kind() const {
  if (oversized_ || !status()) return Kind::None;
  // The native question/plan card wins over an approval.
  const char* k = prompt()["kind"] | "";
  if (!strcmp(k, "question")) return Kind::Question;
  if (!strcmp(k, "plan")) return Kind::Plan;
  // A permission dialog also matches the plan-menu scraper; the approval wins.
  if (approval()) return Kind::Approval;
  if (status()["planMenu"]) return Kind::Menu;
  return Kind::None;
}

size_t Card::questionCount() const {
  const Kind k = kind();
  if (k == Kind::Question) return prompt()["questions"].size();
  return k == Kind::Plan || k == Kind::Menu ? 1 : 0;
}

JsonArrayConst Card::options(size_t q) const {
  if (kind() == Kind::Question) return question(q)["options"];
  return status()["planMenu"]["options"];
}

size_t Card::optionCount(size_t q) const { return options(q).size(); }

const char* Card::optionLabel(size_t q, size_t i) const {
  JsonVariantConst o = options(q)[i];
  if (o.is<const char*>()) return o.as<const char*>();
  return o["label"] | "";
}

const char* Card::optionDescription(size_t q, size_t i) const { return options(q)[i]["description"] | ""; }

bool Card::answerable(std::string* why) const {
  const char* inTerminal = "Answer this in the terminal.";
  std::string reason;
  if (oversized_) {
    reason = "Too big to show here. Answer this in the terminal.";
  } else {
    switch (kind()) {
      case Kind::None: reason = "Nothing to answer."; break;
      case Kind::Approval:
        if (!*(approval()["actionId"] | "")) reason = inTerminal;
        break;
      case Kind::Menu: reason = inTerminal; break;
      case Kind::Plan:
        if (!optionCount(0)) reason = "Waiting for the plan menu...";
        else if (!*plan() || !*(prompt()["toolUseId"] | "")) reason = inTerminal;
        break;
      case Kind::Question: {
        const size_t n = questionCount();
        if (!n || n > kMaxQuestions || !*(prompt()["toolUseId"] | "")) reason = inTerminal;
        for (size_t q = 0; q < n && reason.empty(); q++) {
          if (question(q)["multiSelect"] | false) reason = "Multiple choice: answer this in the terminal.";
          else if (!optionCount(q)) reason = inTerminal;
        }
        break;
      }
    }
  }
  if (why) *why = reason;
  return reason.empty();
}

const char* Card::answerRequest(bool approve, const std::vector<int>& choices, std::string& body) const {
  body.clear();
  if (!answerable()) return nullptr;
  JsonDocument d;
  d["source"] = source();
  d["sessionId"] = session();
  const char* path = nullptr;
  switch (kind()) {
    case Kind::Approval:
      d["actionId"] = approval()["actionId"] | "";
      d["decision"] = approve ? "approve" : "deny";
      path = "/v1/approvals/answer";
      break;
    case Kind::Plan: {
      const size_t n = optionCount(0);
      if (choices.empty() || choices[0] < 0 || choices[0] >= int(n)) return nullptr;
      d["toolUseId"] = prompt()["toolUseId"] | "";
      JsonObject p = d["prompt"].to<JsonObject>();
      p["title"] = menuTitle();
      p["plan"] = plan();
      JsonArray o = p["options"].to<JsonArray>();
      for (size_t i = 0; i < n; i++) o.add(optionLabel(0, i));
      p["optionIndex"] = choices[0];
      path = "/v1/plans/answer";
      break;
    }
    case Kind::Question: {
      const size_t n = questionCount();
      if (choices.size() < n) return nullptr;
      d["toolUseId"] = prompt()["toolUseId"] | "";
      JsonArray qs = d["questions"].to<JsonArray>();
      JsonArray as = d["answers"].to<JsonArray>();
      for (size_t q = 0; q < n; q++) {
        if (choices[q] < 0 || choices[q] >= int(optionCount(q))) return nullptr;
        JsonObject qo = qs.add<JsonObject>();
        qo["question"] = questionText(q);
        qo["multiSelect"] = false;
        JsonArray o = qo["options"].to<JsonArray>();
        for (size_t i = 0; i < optionCount(q); i++) o.add(optionLabel(q, i));
        as.add<JsonObject>()["optionIndexes"].add(choices[q]);
      }
      path = "/v1/questions/answer";
      break;
    }
    default: return nullptr;
  }
  serializeJson(d, body);
  return path;
}

// ---- protocol bits -------------------------------------------------------------

bool checkVersion(const std::string& body, std::string& version, std::string& err) {
  static const char* const kNeeded[] = {"events.watch.workspaces", "events.watch.agent-status", "approvals.answer"};
  JsonDocument d;
  if (deserializeJson(d, body) != DeserializationError::Ok || !d.is<JsonObject>()) {
    err = "Unreadable /v1/version";
    return false;
  }
  version = d["version"] | "";
  for (const char* cap : kNeeded) {
    bool found = false;
    for (JsonVariantConst c : d["capabilities"].as<JsonArrayConst>()) found |= c == cap;
    if (!found) {
      err = "moshi-hook " + (version.empty() ? std::string("?") : version) + " lacks " + cap;
      return false;
    }
  }
  return true;
}

std::string watchFrame(const std::string& source, const std::string& session) {
  JsonDocument d;
  JsonObject w = d["watch"].to<JsonObject>();
  w["workspaces"] = true;
  w["usage"] = true;
  if (!session.empty()) {
    w["agent"]["source"] = source;
    w["agent"]["session"] = session;
  }
  std::string out;
  serializeJson(d, out);
  return out;
}

int splitHttp(const std::string& raw, std::string& body) {
  body.clear();
  // "HTTP/1.1 200 OK"
  if (raw.compare(0, 5, "HTTP/") != 0) return -1;
  const size_t sp = raw.find(' ');
  if (sp == std::string::npos || sp + 4 > raw.size()) return -1;
  int status = 0;
  for (size_t i = sp + 1; i < sp + 4; i++) {
    if (!isdigit(uint8_t(raw[i]))) return -1;
    status = status * 10 + (raw[i] - '0');
  }
  const size_t at = raw.find("\r\n\r\n");
  if (at != std::string::npos) body = raw.substr(at + 4);
  return status;
}

std::string authorizedKeysLine(const std::string& publicKey, const std::string& comment) {
  char opts[96];
  snprintf(opts, sizeof opts, "restrict,port-forwarding,permitopen=\"%s:%d\",command=\"false\" ", kGatewayHost,
           kGatewayPort);
  return opts + publicKey + " " + comment;
}

std::string ascii(const std::string& s) {
  std::string out;
  out.reserve(s.size());
  for (size_t i = 0; i < s.size();) {
    const uint8_t c = s[i];
    if (c < 0x80) {
      if (c == '\n' || c >= 0x20) out += char(c == 0x7f ? ' ' : c);
      else if (c == '\t') out += ' ';
      i++;
      continue;
    }
    // One UTF-8 sequence; a broken one is skipped a byte at a time.
    const int n = c >= 0xf0 ? 4 : c >= 0xe0 ? 3 : c >= 0xc0 ? 2 : 1;
    uint32_t cp = n == 4 ? c & 0x07 : n == 3 ? c & 0x0f : c & 0x1f;
    bool ok = n > 1 && i + n <= s.size();
    for (int k = 1; ok && k < n; k++) {
      const uint8_t b = s[i + k];
      ok = (b & 0xc0) == 0x80;
      cp = (cp << 6) | (b & 0x3f);
    }
    i += ok ? n : 1;
    if (!ok) continue;
    switch (cp) {
      case 0x00a0: case 0x2002: case 0x2003: case 0x2009: out += ' '; break;
      case 0x2018: case 0x2019: case 0x201b: case 0x2032: out += '\''; break;
      case 0x201c: case 0x201d: case 0x2033: out += '"'; break;
      case 0x2010: case 0x2011: case 0x2012: case 0x2013: case 0x2014: case 0x2212: out += '-'; break;
      case 0x2026: out += "..."; break;
      case 0x2022: case 0x00b7: case 0x25cf: case 0x2219: out += '*'; break;
      case 0x2192: out += "->"; break;
      case 0x2190: out += "<-"; break;
      case 0x00d7: out += 'x'; break;
      default: break;
    }
  }
  return out;
}

}  // namespace philo::moshi
