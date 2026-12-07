// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <ArduinoJson.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "moshi_proto.h"

// moshi-hook client: watches the coding agents on the user's machines through
// moshi-hook's gateway (over SSH, a tunnel to 127.0.0.1:24543), and answers
// their approvals, plans and questions. Hosts live in /moshi/hosts.json, the
// device's ed25519 key in /moshi/key; neither goes into backups.
//
// Each host's link runs in its own task while something looks at it (view()
// calls), and a few minutes after; the UI only ever reads snapshots.
namespace moshi {

constexpr size_t kMaxHosts = 4;

void begin();  // after scripts::begin (it mounts the file system)

// ---- hosts (web page) ----
// {key, fingerprint, hosts:[{id, name, address, port, user, hostKey, status, detail, seen}]}
void toJson(JsonObject out);
// Adds (no "id") or updates a host.
bool save(JsonObjectConst in, std::string& id, std::string& err);
bool remove(const std::string& id);
// Pins the host key the link last saw (after HostKeyUnknown).
bool trust(const std::string& id, std::string& err);
// Unpins it (after HostKeyChanged, when the change is expected).
bool forget(const std::string& id);

// ---- the UI ----
enum class Status : uint8_t {
  NoHost,          // no such host (removed, or none picked)
  Connecting,
  Online,
  Waiting,         // down; retrying (detail says why)
  HostKeyUnknown,  // trust() it first
  HostKeyChanged,  // refused; forget() if expected
  AuthRefused,     // the host lacks the device's key (retrying)
  Incompatible,    // moshi-hook too old (retrying now and then)
};
const char* statusText(Status s);  // short, for the UI

struct Snapshot {
  uint32_t rev = 0;  // changes with everything below
  Status status = Status::NoHost;
  std::string name;         // the host's
  std::string detail;       // why it's down
  std::string seenKey;      // the host key fingerprint the link saw
  std::string version;      // moshi-hook's
  bool loaded = false;      // agents arrived
  std::vector<philo::moshi::Agent> agents;
  int workspaces = 0;
  std::vector<philo::moshi::UsageAccount> usage;
  // The watched agent's request; `pending` when it is still waiting on it.
  std::string watched;  // agent id
  std::shared_ptr<const philo::moshi::Card> card;
  bool pending = false;
  bool sending = false;   // an answer is on its way
  std::string result;     // how the last answer went
  uint32_t resultSeq = 0;
};

// Keeps `host`'s link going and fills `out` when anything changed since
// out.rev (returns false, `out` untouched, when not).
bool view(const std::string& host, Snapshot& out);
// Watch this agent's requests (the sheet's choice); "" goes back to automatic.
void focus(const std::string& host, const std::string& agentId);
// Answers the request with key `cardKey`, if it is still the one pending.
bool answer(const std::string& host, const std::string& cardKey, bool approve, const std::vector<int>& choices,
            std::string& err);
void retry(const std::string& host);  // skip the back-off

}  // namespace moshi
