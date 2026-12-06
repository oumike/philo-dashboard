// SPDX-License-Identifier: GPL-3.0-or-later
#include "pairing.h"

#include <algorithm>
#include <cstdio>

namespace philo {

namespace {

// Compares without stopping at the first difference.
bool sameSecret(const std::string& a, const std::string& b) {
  if (a.size() != b.size()) return false;
  unsigned char d = 0;
  for (size_t i = 0; i < a.size(); ++i) d |= static_cast<unsigned char>(a[i] ^ b[i]);
  return d == 0;
}

}  // namespace

std::string Pairing::hex(int words) {
  std::string s;
  char b[9];
  for (int i = 0; i < words; ++i) {
    std::snprintf(b, sizeof b, "%08lx", static_cast<unsigned long>(rng_()));
    s += b;
  }
  return s;
}

std::string Pairing::start(const std::string& client, uint32_t now) {
  id_ = hex(4);
  char b[5];
  std::snprintf(b, sizeof b, "%04lu", static_cast<unsigned long>(rng_() % 10000));
  code_ = b;
  client_ = client;
  createdMs_ = now;
  attempts_ = 0;
  state_ = State::Pending;
  ++serial_;
  return id_;
}

void Pairing::expire(uint32_t now) {
  if ((state_ == State::Pending || state_ == State::Approved) && now - createdMs_ >= kRequestTtlMs)
    state_ = State::Expired;
}

bool Pairing::pending(uint32_t now) {
  expire(now);
  return state_ == State::Pending;
}

void Pairing::approve() {
  if (state_ == State::Pending) state_ = State::Approved;
}

void Pairing::deny() {
  if (state_ == State::Pending) state_ = State::Denied;
}

bool Pairing::matches(const std::string& id) const { return !id_.empty() && sameSecret(id, id_); }

std::string Pairing::issue(uint32_t now) {
  if (sessions_.size() >= kMaxSessions) {
    auto oldest = std::min_element(sessions_.begin(), sessions_.end(),
                                   [&](const Session& a, const Session& b) {
                                     return now - a.lastMs > now - b.lastMs;
                                   });
    sessions_.erase(oldest);
  }
  Session s{hex(4), now};
  sessions_.push_back(s);
  // Spent: the id and code can't be used again.
  id_.clear();
  code_.clear();
  state_ = State::Unknown;
  return s.token;
}

Pairing::State Pairing::poll(const std::string& id, uint32_t now, std::string& token) {
  if (!matches(id)) return State::Unknown;
  expire(now);
  const State s = state_;
  if (s == State::Approved) token = issue(now);
  return s;
}

Pairing::CodeResult Pairing::submit(const std::string& id, const std::string& code, uint32_t now,
                                    std::string& token, int& left) {
  left = 0;
  if (!matches(id)) return CodeResult::Unknown;
  expire(now);
  if (state_ != State::Pending && state_ != State::Approved) return CodeResult::Unknown;
  if (sameSecret(code, code_)) {
    token = issue(now);
    return CodeResult::Ok;
  }
  if (++attempts_ >= kMaxAttempts) {
    state_ = State::Denied;
    return CodeResult::Locked;
  }
  left = kMaxAttempts - attempts_;
  return CodeResult::Wrong;
}

bool Pairing::valid(const std::string& token, uint32_t now) {
  sessions_.erase(std::remove_if(sessions_.begin(), sessions_.end(),
                                 [&](const Session& s) { return now - s.lastMs >= kSessionIdleMs; }),
                  sessions_.end());
  if (token.empty()) return false;
  for (Session& s : sessions_) {
    if (sameSecret(token, s.token)) {
      s.lastMs = now;
      return true;
    }
  }
  return false;
}

void Pairing::revoke(const std::string& token) {
  sessions_.erase(std::remove_if(sessions_.begin(), sessions_.end(),
                                 [&](const Session& s) { return sameSecret(token, s.token); }),
                  sessions_.end());
}

}  // namespace philo
