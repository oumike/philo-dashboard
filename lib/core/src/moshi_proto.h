// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <ArduinoJson.h>

#include <cstdint>
#include <ctime>
#include <string>
#include <vector>

// What moshi-hook's gateway says, boiled down: the agents in its workspace
// tree, the accounts' usage windows, and the watched agent's pending request
// (an approval, plan menu or question) with the answer to send back. Ported
// from rhino-moshi. The connection itself is src/moshi.cpp.
namespace philo::moshi {

constexpr const char* kGatewayHost = "127.0.0.1";
constexpr int kGatewayPort = 24543;

enum class State : uint8_t { Blocked, Done, Working, Idle, Unknown };
State parseState(const char* s);
const char* stateName(State s);

// One agent tab from the workspace tree.
struct Agent {
  std::string id;         // tab id, e.g. "w2T:t1"
  std::string workspace;  // group label
  std::string tab;        // tab label
  std::string kind;       // "claude", "codex", "copilot", ...
  std::string session;    // agent session id, for the agent watch and answers
  std::string title;
  std::string cwd;
  State state = State::Unknown;
  double changedAt = 0;  // Unix seconds; 0 if unknown
  bool approx = false;   // changedAt is "at or before"
  bool unseen = false;   // finished since it was last looked at
};

// The agents, rebuilt from each `workspaces` frame. Sorted attention first:
// blocked, then finished-and-unseen or done, then the rest, each newest first.
class Agents {
 public:
  // Filter for deserializeJson that keeps only what update() reads.
  static void buildFilter(JsonDocument& filter);
  // Replace the list from the frame's `workspaces` object. True if anything
  // visible changed.
  bool update(JsonObjectConst workspaces);
  void clear();

  bool loaded() const { return loaded_; }
  const std::vector<Agent>& list() const { return list_; }
  int workspaceCount() const { return workspaces_; }
  int indexOf(const std::string& id) const;
  int count(State s) const;
  bool markSeen(const std::string& id);
  // Blocked agents with a session (so they can be watched), waiting longest first.
  std::vector<int> waitingOrder() const;

 private:
  std::vector<Agent> list_;
  bool loaded_ = false;
  int workspaces_ = 0;
};

// One rate-limit window of an account ("5h", "7d").
struct UsageWindow {
  std::string label;
  int used = 0;  // percent
  time_t resetsAt = 0;
  bool operator==(const UsageWindow& o) const {
    return label == o.label && used == o.used && resetsAt == o.resetsAt;
  }
};

// One signed-in agent account on the host.
struct UsageAccount {
  std::string agent;  // "claude-code", "codex"
  std::string label;  // "Pro (m...@g...com)"
  std::vector<UsageWindow> windows;
  bool operator==(const UsageAccount& o) const {
    return agent == o.agent && label == o.label && windows == o.windows;
  }
};

// The `{"usage":[...]}` frames.
class Usage {
 public:
  static void buildFilter(JsonDocument& filter);
  bool update(JsonArrayConst accounts);  // true if anything changed
  void clear();
  bool received() const { return received_; }
  const std::vector<UsageAccount>& accounts() const { return accounts_; }

 private:
  std::vector<UsageAccount> accounts_;
  bool received_ = false;
};

// "2026-10-15T05:20:00Z" (fractions and offsets allowed) to UTC epoch; 0 if unreadable.
time_t parseIsoTime(const char* s);

// The watched agent's pending request, from its `agentStatus` frames. The
// filtered frame is the backing store, so a plan's markdown (which the answer
// must echo back) is held once.
class Card {
 public:
  enum class Kind : uint8_t {
    None,      // nothing pending
    Approval,  // pendingApproval: approve / deny
    Plan,      // pendingPrompt kind "plan" with its planMenu
    Question,  // pendingPrompt kind "question"
    Menu,      // a planMenu with nothing to answer it through
  };
  static constexpr size_t kMaxQuestions = 8;

  static void buildFilter(JsonDocument& filter);
  // Parses an agentStatus frame (through the filter). False when it isn't
  // one, or is for another session than `session`.
  bool parse(const char* frame, size_t len, const std::string& session);
  void markOversized();  // a frame too big to buffer: something is pending, but can't be shown

  bool oversized() const { return oversized_; }
  Kind kind() const;
  // Identifies the request shown: "a:<actionId>", "p:<toolUseId>", ...; "" for none.
  const std::string& key() const { return key_; }
  const char* source() const { return status()["source"] | ""; }
  const char* session() const { return status()["session"] | ""; }
  bool blocked() const;

  const char* toolName() const { return approval()["toolName"] | ""; }
  const char* approvalTitle() const { return approval()["title"] | ""; }
  const char* approvalMessage() const { return approval()["message"] | ""; }
  const char* menuTitle() const { return status()["planMenu"]["title"] | ""; }
  const char* plan() const { return prompt()["plan"] | ""; }

  // Question q (Plan and Menu have one): its options to choose from.
  size_t questionCount() const;
  const char* questionHeader(size_t q) const { return question(q)["header"] | ""; }
  const char* questionText(size_t q) const { return question(q)["question"] | ""; }
  size_t optionCount(size_t q) const;
  const char* optionLabel(size_t q, size_t i) const;
  const char* optionDescription(size_t q, size_t i) const;

  // Whether this can be answered from here, and if not, why.
  bool answerable(std::string* why = nullptr) const;
  // The answer's endpoint and body: `approve` for approvals, `choices` (one
  // option index per question) for plans and questions. nullptr if invalid.
  const char* answerRequest(bool approve, const std::vector<int>& choices, std::string& body) const;

 private:
  JsonObjectConst status() const { return doc_["agentStatus"]; }
  JsonObjectConst approval() const { return status()["pendingApproval"]; }
  JsonObjectConst prompt() const { return status()["pendingPrompt"]; }
  JsonObjectConst question(size_t q) const { return prompt()["questions"][q]; }
  JsonArrayConst options(size_t q) const;

  JsonDocument doc_;
  bool oversized_ = false;
  std::string key_;
};

// The capabilities this client needs from /v1/version. False (with err) if
// the body is unreadable or something is missing.
bool checkVersion(const std::string& body, std::string& version, std::string& err);

// The /events watch frame: workspaces and usage, plus one agent when session isn't empty.
std::string watchFrame(const std::string& source, const std::string& session);

// Splits a raw HTTP/1.x reply. Returns the status, or -1 if it isn't one.
int splitHttp(const std::string& raw, std::string& body);

// The restricted authorized_keys line for the dashboard's public key
// ("ssh-ed25519 AAAA..."): only a tunnel to the gateway, and no commands.
std::string authorizedKeysLine(const std::string& publicKey, const std::string& comment);

// Host text for the dashboard's ASCII-only fonts: common punctuation becomes
// its ASCII look-alike, other non-ASCII characters and control codes go.
std::string ascii(const std::string& s);

}  // namespace philo::moshi
