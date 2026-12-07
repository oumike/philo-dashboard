// SPDX-License-Identifier: GPL-3.0-or-later
#include "moshi_ssh.h"

#include <Arduino.h>
#include <esp_random.h>

#include <algorithm>
#include <cstring>

#include "libssh_esp32.h"
#include "moshi_proto.h"

namespace moshi_ssh {

namespace {

constexpr long kConnectTimeoutS = 10;
constexpr int kReadTimeoutMs = 10000;  // once a frame has started, the rest is close behind

}  // namespace

void begin() { libssh_begin(); }

ssh_key loadOrCreateKey(const std::string& stored, std::string& created) {
  created.clear();
  ssh_key key = nullptr;
  if (!stored.empty() && ssh_pki_import_privkey_base64(stored.c_str(), nullptr, nullptr, nullptr, &key) == SSH_OK)
    return key;
  Serial.println("[moshi] generating the ed25519 device key");
  if (ssh_pki_generate(SSH_KEYTYPE_ED25519, 0, &key) != SSH_OK) return nullptr;
  char* priv = nullptr;
  if (ssh_pki_export_privkey_base64(key, nullptr, nullptr, nullptr, &priv) != SSH_OK) {
    ssh_key_free(key);
    return nullptr;
  }
  created = priv;
  ssh_string_free_char(priv);
  return key;
}

std::string publicKey(ssh_key key) {
  char* pub = nullptr;
  if (!key || ssh_pki_export_pubkey_base64(key, &pub) != SSH_OK) return {};
  std::string out = std::string("ssh-ed25519 ") + pub;
  ssh_string_free_char(pub);
  return out;
}

// ---- the SSH session -----------------------------------------------------------

bool Link::readFingerprint() {
  ssh_key srv = nullptr;
  if (ssh_get_server_publickey(session_, &srv) != SSH_OK) return false;
  unsigned char* hash = nullptr;
  size_t len = 0;
  const int rc = ssh_get_publickey_hash(srv, SSH_PUBLICKEY_HASH_SHA256, &hash, &len);
  ssh_key_free(srv);
  if (rc != SSH_OK) return false;
  char* fp = ssh_get_fingerprint_hash(SSH_PUBLICKEY_HASH_SHA256, hash, len);
  ssh_clean_pubkey_hash(&hash);
  fingerprint_ = fp ? fp : "";
  ssh_string_free_char(fp);
  return !fingerprint_.empty();
}

Result Link::connect(const std::string& address, int port, const std::string& user, const std::string& pinned,
                     ssh_key key) {
  close();
  error_.clear();
  fingerprint_.clear();
  session_ = ssh_new();
  if (!session_) {
    error_ = "Out of memory";
    return Result::Unreachable;
  }
  unsigned int p = port;
  long timeout = kConnectTimeoutS;
  ssh_options_set(session_, SSH_OPTIONS_HOST, address.c_str());
  ssh_options_set(session_, SSH_OPTIONS_PORT, &p);
  ssh_options_set(session_, SSH_OPTIONS_USER, user.c_str());
  ssh_options_set(session_, SSH_OPTIONS_HOSTKEYS, "ssh-ed25519");
  ssh_options_set(session_, SSH_OPTIONS_TIMEOUT, &timeout);

  if (ssh_connect(session_) != SSH_OK) {
    error_ = ssh_get_error(session_);
    close();
    return Result::Unreachable;
  }
  if (!readFingerprint()) {
    error_ = "Could not read the host key";
    close();
    return Result::Unreachable;
  }
  if (pinned.empty()) {
    close();
    return Result::HostKeyUnknown;
  }
  if (pinned != fingerprint_) {
    close();
    return Result::HostKeyChanged;
  }
  if (ssh_userauth_publickey(session_, nullptr, key) != SSH_AUTH_SUCCESS) {
    error_ = ssh_get_error(session_);
    close();
    return Result::AuthRefused;
  }
  return Result::Ok;
}

void Link::close() {
  if (!session_) return;
  ssh_disconnect(session_);
  ssh_free(session_);
  session_ = nullptr;
}

ssh_channel Link::openGateway() {
  if (!session_) {
    error_ = "Not connected";
    return nullptr;
  }
  ssh_channel ch = ssh_channel_new(session_);
  if (!ch) {
    error_ = "Out of memory";
    return nullptr;
  }
  if (ssh_channel_open_forward(ch, philo::moshi::kGatewayHost, philo::moshi::kGatewayPort, "127.0.0.1", 0) !=
      SSH_OK) {
    error_ = ssh_get_error(session_);
    ssh_channel_free(ch);
    return nullptr;
  }
  return ch;
}

void closeChannel(ssh_channel ch) {
  if (!ch) return;
  if (ssh_channel_is_open(ch)) {
    ssh_channel_send_eof(ch);
    ssh_channel_close(ch);
  }
  ssh_channel_free(ch);
}

int request(Link& link, const char* method, const char* path, const std::string& body, std::string& response,
            size_t maxResponse) {
  response.clear();
  ssh_channel ch = link.openGateway();
  if (!ch) return -1;
  std::string req = std::string(method) + " " + path + " HTTP/1.0\r\nHost: 127.0.0.1\r\n";
  if (!body.empty())
    req += "Content-Type: application/json\r\nContent-Length: " + std::to_string(body.size()) + "\r\n";
  req += "\r\n";
  // The body (a plan can be many KB) goes out as is, never copied into req.
  if (ssh_channel_write(ch, req.data(), req.size()) != int(req.size()) ||
      (!body.empty() && ssh_channel_write(ch, body.data(), body.size()) != int(body.size()))) {
    closeChannel(ch);
    return -1;
  }
  std::string raw;
  char buf[512];
  int n;
  while ((n = ssh_channel_read_timeout(ch, buf, sizeof buf, 0, kReadTimeoutMs)) > 0) {
    if (raw.size() + n > maxResponse + 1024) break;  // headers + capped body
    raw.append(buf, n);
  }
  closeChannel(ch);
  return philo::moshi::splitHttp(raw, response);
}

// ---- WebSocket -----------------------------------------------------------------

void WsClient::reset() {
  closeChannel(ch_);
  ch_ = nullptr;
  std::string().swap(buf_);
  len_ = 0;
}

bool WsClient::open(ssh_channel ch, const char* path, std::string& error) {
  reset();
  ch_ = ch;
  // The key only proves the server speaks WebSocket; it needn't be secret.
  const std::string req = std::string("GET ") + path +
                          " HTTP/1.1\r\nHost: 127.0.0.1\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                          "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n";
  if (ssh_channel_write(ch_, req.data(), req.size()) != int(req.size())) {
    error = "Write failed";
    reset();
    return false;
  }
  std::string headers;
  char c;
  while (headers.size() < 4 || headers.compare(headers.size() - 4, 4, "\r\n\r\n") != 0) {
    if (headers.size() > 2048 || ssh_channel_read_timeout(ch_, &c, 1, 0, kReadTimeoutMs) != 1) {
      error = "No upgrade response";
      reset();
      return false;
    }
    headers += c;
  }
  if (headers.find(" 101 ") == std::string::npos) {
    error = headers.substr(0, headers.find('\r'));
    reset();
    return false;
  }
  lastRx_ = millis();
  return true;
}

bool WsClient::sendFrame(uint8_t opcode, const uint8_t* data, size_t len) {
  if (!ch_ || len > 0xffff) return false;
  uint8_t hdr[8] = {uint8_t(0x80 | opcode)};
  size_t h = 2;
  if (len < 126) {
    hdr[1] = 0x80 | len;
  } else {
    hdr[1] = 0x80 | 126;
    hdr[2] = len >> 8;
    hdr[3] = len & 0xff;
    h = 4;
  }
  const uint32_t m = esp_random();
  uint8_t* mask = hdr + h;
  memcpy(mask, &m, 4);
  h += 4;
  if (ssh_channel_write(ch_, hdr, h) != int(h)) return false;
  uint8_t chunk[256];
  for (size_t off = 0; off < len; off += sizeof chunk) {
    const size_t n = std::min(sizeof chunk, len - off);
    for (size_t i = 0; i < n; i++) chunk[i] = data[off + i] ^ mask[(off + i) % 4];
    if (ssh_channel_write(ch_, chunk, n) != int(n)) return false;
  }
  return true;
}

bool WsClient::sendText(const std::string& text) {
  return sendFrame(0x1, reinterpret_cast<const uint8_t*>(text.data()), text.size());
}

bool WsClient::sendPing() { return sendFrame(0x9, nullptr, 0); }

bool WsClient::readExact(void* dst, size_t len) {
  auto* p = static_cast<uint8_t*>(dst);
  while (len) {
    const int n = ssh_channel_read_timeout(ch_, p, len, 0, kReadTimeoutMs);
    if (n <= 0) return false;
    p += n;
    len -= n;
  }
  return true;
}

bool WsClient::skip(size_t len) {
  uint8_t sink[256];
  while (len) {
    const size_t n = std::min(sizeof sink, len);
    if (!readExact(sink, n)) return false;
    len -= n;
  }
  return true;
}

void WsClient::trim() {
  if (buf_.capacity() > 8192) std::string().swap(buf_);
  len_ = 0;
}

bool WsClient::readHeader(bool& fin, uint8_t& opcode, uint64_t& len) {
  uint8_t h[2];
  if (!readExact(h, 2)) return false;
  fin = h[0] & 0x80;
  opcode = h[0] & 0x0f;
  len = h[1] & 0x7f;
  if (len == 126) {
    uint8_t e[2];
    if (!readExact(e, 2)) return false;
    len = (e[0] << 8) | e[1];
  } else if (len == 127) {
    uint8_t e[8];
    if (!readExact(e, 8)) return false;
    len = 0;
    for (uint8_t b : e) len = (len << 8) | b;
  }
  if (h[1] & 0x80) return false;  // servers must not mask
  lastRx_ = millis();
  return true;
}

// Reads and answers a control frame. False on close or a broken frame.
bool WsClient::control(uint8_t opcode, uint64_t len) {
  if (len > 125) return false;
  uint8_t payload[125];
  if (!readExact(payload, len)) return false;
  if (opcode == 0x8) {
    sendFrame(0x8, payload, len >= 2 ? 2 : 0);
    return false;
  }
  if (opcode == 0x9) sendFrame(0xA, payload, len);
  return true;
}

WsClient::Poll WsClient::poll() {
  if (!ch_) return Poll::Closed;
  const int avail = ssh_channel_poll(ch_, 0);
  if (avail == SSH_ERROR || avail == SSH_EOF) {
    reset();
    return Poll::Closed;
  }
  if (avail <= 0) return Poll::Nothing;

  // A message may span several frames; read until FIN on a data frame.
  len_ = 0;
  bool oversized = false;
  while (true) {
    bool fin;
    uint8_t opcode;
    uint64_t len;
    if (!readHeader(fin, opcode, len)) break;
    if (opcode >= 0x8) {
      if (!control(opcode, len)) break;
      if (len_ == 0 && !oversized) return Poll::Nothing;
      continue;  // a control frame between fragments
    }
    if (oversized || len_ + len > kMaxMessage) {
      oversized = true;
      if (!skip(len)) break;
    } else {
      if (buf_.size() < len_ + len + 1) buf_.resize(len_ + len + 1);
      if (!readExact(&buf_[len_], len)) break;
      len_ += len;
      buf_[len_] = 0;
    }
    if (fin) return oversized ? Poll::Oversized : Poll::Message;
  }
  reset();
  return Poll::Closed;
}

}  // namespace moshi_ssh
