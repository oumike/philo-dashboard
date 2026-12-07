// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <libssh/libssh.h>

#include <cstdint>
#include <string>

// The SSH side of the moshi-hook client (ported from rhino-moshi): one SSH
// session to a host, direct-tcpip channels to its gateway, one-shot HTTP
// requests and a WebSocket over such a channel. Everything here blocks, so it
// only runs on a host's link task (src/moshi.cpp), and a session is only ever
// touched by that one task.
namespace moshi_ssh {

// Once, before anything else here.
void begin();

// The device key from its exported base64 form; generates a new one when
// `stored` is empty or unreadable, and then sets `created` to its export.
ssh_key loadOrCreateKey(const std::string& stored, std::string& created);
std::string publicKey(ssh_key key);  // "ssh-ed25519 AAAA..."

enum class Result {
  Ok,
  Unreachable,     // TCP or SSH handshake failed
  HostKeyUnknown,  // nothing pinned yet: fingerprint() needs trusting
  HostKeyChanged,  // pinned key differs: refuse
  AuthRefused,     // the host does not accept the device's key
};

class Link {
 public:
  ~Link() { close(); }
  Result connect(const std::string& address, int port, const std::string& user, const std::string& pinned,
                 ssh_key key);
  void close();
  bool isOpen() const { return session_ != nullptr; }

  // A new channel to the gateway, or nullptr (see error()).
  ssh_channel openGateway();

  const std::string& error() const { return error_; }
  const std::string& fingerprint() const { return fingerprint_; }  // host key, "SHA256:..."

 private:
  bool readFingerprint();

  ssh_session session_ = nullptr;
  std::string error_;
  std::string fingerprint_;
};

// Closes and frees a channel; tolerates nullptr.
void closeChannel(ssh_channel ch);

// One HTTP/1.0 request over a fresh gateway channel. Returns the status, or
// -1 if the channel or exchange failed. `body` goes as JSON when not empty.
int request(Link& link, const char* method, const char* path, const std::string& body, std::string& response,
            size_t maxResponse = 8192);

// A WebSocket client over an open channel: text frames (plus ping, pong and
// close), fragments reassembled, messages above kMaxMessage drained and
// reported rather than buffered.
class WsClient {
 public:
  static constexpr size_t kMaxMessage = 32768;
  enum class Poll { Nothing, Message, Oversized, Closed };

  ~WsClient() { reset(); }
  // Takes ownership of `ch` and upgrades `path`.
  bool open(ssh_channel ch, const char* path, std::string& error);
  void reset();
  bool isOpen() const { return ch_ != nullptr; }

  bool sendText(const std::string& text);
  bool sendPing();

  // Non-blocking unless data is waiting: then reads one whole message.
  Poll poll();
  const char* message() const { return buf_.data(); }
  size_t messageLength() const { return len_; }
  void trim();  // let go of a large buffer

  uint32_t lastReceived() const { return lastRx_; }  // millis() of the last frame of any kind

 private:
  bool sendFrame(uint8_t opcode, const uint8_t* data, size_t len);
  bool readHeader(bool& fin, uint8_t& opcode, uint64_t& len);
  bool control(uint8_t opcode, uint64_t len);
  bool readExact(void* dst, size_t len);
  bool skip(size_t len);

  ssh_channel ch_ = nullptr;
  std::string buf_;
  size_t len_ = 0;
  uint32_t lastRx_ = 0;
};

}  // namespace moshi_ssh
