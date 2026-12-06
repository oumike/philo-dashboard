// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Web config access. A browser asks (start); the device shows a one-time
// 4-digit code with Allow and Deny. The browser gets a session token once
// the code is typed into it (submit) or Allow is tapped (approve, then the
// browser's poll). One request at a time: a new one replaces the last.
namespace philo {

class Pairing {
 public:
  using Rng = uint32_t (*)();

  static constexpr uint32_t kRequestTtlMs = 120000;
  static constexpr int kMaxAttempts = 5;
  static constexpr uint32_t kSessionIdleMs = 12u * 60u * 60u * 1000u;
  static constexpr size_t kMaxSessions = 8;

  enum class State : uint8_t { Unknown, Pending, Approved, Denied, Expired };
  enum class CodeResult : uint8_t { Ok, Wrong, Locked, Unknown };

  explicit Pairing(Rng rng) : rng_(rng) {}

  // A browser asks; returns the request id it polls with.
  std::string start(const std::string& client, uint32_t now);

  // For the device's prompt. pending() expires a stale request.
  bool pending(uint32_t now);
  const std::string& code() const { return code_; }
  const std::string& client() const { return client_; }
  uint32_t serial() const { return serial_; }  // changes with each request
  void approve();
  void deny();

  // Approved hands out the token, once; afterwards the id is Unknown.
  State poll(const std::string& id, uint32_t now, std::string& token);
  // left: attempts remaining after a Wrong.
  CodeResult submit(const std::string& id, const std::string& code, uint32_t now,
                    std::string& token, int& left);

  // True for a live session, which it keeps alive.
  bool valid(const std::string& token, uint32_t now);
  void revoke(const std::string& token);
  void revokeAll() { sessions_.clear(); }

 private:
  struct Session {
    std::string token;
    uint32_t lastMs;
  };

  std::string hex(int words);
  std::string issue(uint32_t now);
  void expire(uint32_t now);
  bool matches(const std::string& id) const;

  Rng rng_;
  State state_ = State::Unknown;
  std::string id_, code_, client_;
  uint32_t createdMs_ = 0, serial_ = 0;
  int attempts_ = 0;
  std::vector<Session> sessions_;
};

}  // namespace philo
