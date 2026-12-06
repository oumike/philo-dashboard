// SPDX-License-Identifier: GPL-3.0-or-later
#include "feeds.h"

#include <Arduino.h>
#include <esp_crt_bundle.h>
#include <esp_http_client.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <mutex>

#include "feed_data.h"
#include "net.h"

namespace feeds {

class Feed {
 public:
  std::string key;
  Call call;
  size_t maxBytes = 0;
  std::function<bool(Call&, std::string&)> prepare;
  std::function<bool(int, std::string&, std::string&)> digest;
  // Below: guarded by mu.
  uint32_t everySec = 600;
  uint32_t nextMs = 0;
  bool due = true;
  int failures = 0;
  uint32_t idleSinceMs = 0;  // no widget holds it since then; 0 = in use
  Snapshot snap;
};

namespace {

constexpr size_t kBodyCap = 256 * 1024;
constexpr uint32_t kStack = 24 * 1024;  // calendar digests parse in this task
constexpr const char* kUserAgent = "Mozilla/5.0 (compatible; Philo/" PHILO_VERSION ")";
// A feed no widget holds is kept (not fetched) this long, so a UI rebuild,
// such as a rotation, picks its data back up instead of fetching again.
constexpr uint32_t kKeepIdleMs = 5 * 60 * 1000;

std::mutex mu;
std::vector<std::shared_ptr<Feed>> feeds;
TaskHandle_t task = nullptr;

// The body grows in a malloc'd buffer (PSRAM on the Tab5); a bad_alloc can't
// unwind through the C client.
struct Sink {
  char* buf = nullptr;
  size_t size = 0, cap = 0, limit = kBodyCap;
  bool overflow = false;
  ~Sink() { free(buf); }
  bool grow(size_t want) {
    if (want <= cap) return true;
    if (want > limit) return false;
    char* p = static_cast<char*>(realloc(buf, want));
    if (!p) return false;
    buf = p;
    cap = want;
    return true;
  }
};

esp_err_t onEvent(esp_http_client_event_t* e) {
  Sink* s = static_cast<Sink*>(e->user_data);
  if (!s || s->overflow) return ESP_OK;
  if (e->event_id == HTTP_EVENT_ON_HEADER && e->header_key && e->header_value &&
      !strcasecmp(e->header_key, "Content-Length")) {
    const long n = strtol(e->header_value, nullptr, 10);
    if (n > 0 && !s->grow(size_t(n))) s->overflow = true;
    return ESP_OK;
  }
  if (e->event_id != HTTP_EVENT_ON_DATA || e->data_len <= 0) return ESP_OK;
  // Bodies from a redirect's 3xx reply are dropped by the client itself.
  const size_t need = s->size + size_t(e->data_len);
  if (need > s->cap && !s->grow(std::min(s->limit, std::max(need + 4096, s->cap + s->cap / 2)))) {
    s->overflow = true;
    return ESP_OK;
  }
  memcpy(s->buf + s->size, e->data, size_t(e->data_len));
  s->size = need;
  return ESP_OK;
}

esp_http_client_method_t methodOf(const std::string& m) {
  if (m == "POST") return HTTP_METHOD_POST;
  if (m == "PROPFIND") return HTTP_METHOD_PROPFIND;
  if (m == "REPORT") return HTTP_METHOD_REPORT;
  return HTTP_METHOD_GET;
}

// Credentials and tokens stay out of the log.
std::string shown(const std::string& url) { return url.substr(0, url.find('?')); }

Reply perform(const Call& c, size_t maxBytes) {
  Reply r;
  Sink sink;
  if (maxBytes) sink.limit = maxBytes;
  esp_http_client_config_t cfg = {};
  cfg.url = c.url.c_str();
  cfg.event_handler = onEvent;
  cfg.user_data = &sink;
  cfg.crt_bundle_attach = esp_crt_bundle_attach;
  cfg.timeout_ms = 15000;
  cfg.buffer_size = 4096;  // some services send long headers
  cfg.buffer_size_tx = 2048;
  cfg.max_redirection_count = 5;
  esp_http_client_handle_t h = esp_http_client_init(&cfg);
  if (!h) {
    r.error = "Out of memory";
    return r;
  }
  esp_http_client_set_method(h, methodOf(c.method));
  esp_http_client_set_header(h, "User-Agent", kUserAgent);
  esp_http_client_set_header(h, "Accept", "application/json, text/plain, */*");
  for (auto& [k, v] : c.headers) esp_http_client_set_header(h, k.c_str(), v.c_str());
  if (!c.body.empty()) esp_http_client_set_post_field(h, c.body.data(), int(c.body.size()));
  std::unique_lock<std::mutex> tls(net::tlsLock());
  const esp_err_t err = esp_http_client_perform(h);
  tls.unlock();
  r.status = err == ESP_OK ? esp_http_client_get_status_code(h) : 0;
  esp_http_client_cleanup(h);

  if (err != ESP_OK) {
    r.error = err == ESP_ERR_HTTP_CONNECT ? "Can't connect" : "No connection";
  } else if (sink.overflow) {
    r.error = "Reply too large";
  } else if (r.status < 200 || r.status >= 300) {
    r.error = philo::httpError(r.status);
  }
  // Services explain errors in the body; widgets may want it.
  if (!sink.overflow && sink.size) r.body.assign(sink.buf, sink.size);
  Serial.printf("[feeds] %s %s -> %d (%u bytes)%s%s\n", c.method.c_str(), shown(c.url).c_str(), r.status,
                unsigned(sink.size), r.error.empty() ? "" : " ", r.error.c_str());
  return r;
}

struct Result {
  int status = 0;
  std::string error;
  std::shared_ptr<const std::string> body;
};

Result fetch(const Feed& f) {
  Result r;
  Call c = f.call;
  if (f.prepare && !f.prepare(c, r.error)) {
    if (r.error.empty()) r.error = "Not ready";
    return r;
  }
  Reply rep = perform(c, f.maxBytes);
  r.status = rep.status;
  r.error = std::move(rep.error);
  bool keep = rep.status != 0;
  if (f.digest && rep.status) {
    std::string err;
    if (r.error.empty()) {
      if (!f.digest(rep.status, rep.body, err)) {
        r.error = err.empty() ? "Bad reply from the service" : err;
        keep = false;
      }
    } else {
      f.digest(rep.status, rep.body, err);
      if (!err.empty()) r.error = err;
      keep = false;  // raw error replies mean nothing to a digesting reader
    }
  }
  if (keep && (r.error.empty() || !rep.body.empty())) r.body = std::make_shared<const std::string>(std::move(rep.body));
  return r;
}

// The feed to fetch now, or null and how long until one is due.
std::shared_ptr<Feed> next(uint32_t now, uint32_t& waitMs) {
  std::lock_guard<std::mutex> l(mu);
  waitMs = 60000;
  std::shared_ptr<Feed> pick;
  for (auto it = feeds.begin(); it != feeds.end();) {
    if (it->use_count() == 1) {  // only this list holds it
      Feed& idle = **it;
      if (!idle.idleSinceMs) idle.idleSinceMs = now | 1;
      if (now - idle.idleSinceMs > kKeepIdleMs)
        it = feeds.erase(it);
      else
        ++it;
      continue;
    }
    auto f = *it;
    ++it;
    f->idleSinceMs = 0;
    const int32_t left = f->due ? 0 : int32_t(f->nextMs - now);
    if (left <= 0) {
      if (!pick) pick = f;
      waitMs = 0;
    } else {
      waitMs = std::min<uint32_t>(waitMs, uint32_t(left));
    }
  }
  return pick;
}

void run(void*) {
  for (;;) {
    uint32_t waitMs;
    auto f = next(millis(), waitMs);
    if (!f) {
      ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(waitMs));
      continue;
    }
    if (!net::connected() || !net::timeSet()) {
      // TLS needs the clock for certificate dates.
      f.reset();
      ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(2000));
      continue;
    }
    Result r = fetch(*f);
    std::lock_guard<std::mutex> l(mu);
    Snapshot& s = f->snap;
    ++s.version;
    s.status = r.status;
    s.error = r.error;
    if (r.error.empty()) {
      s.body = r.body ? r.body : std::make_shared<const std::string>();
      s.fetchedMs = millis();
      f->failures = 0;
    } else {
      if (!s.body && r.body) s.body = r.body;  // the error reply, until a good one comes
      ++f->failures;
    }
    f->due = false;
    f->nextMs = millis() + 1000 * philo::retryDelaySec(f->everySec, f->failures);
  }
}

}  // namespace

void begin() {
  if (task) return;
  xTaskCreate(run, "feeds", kStack, nullptr, 1, &task);
}

Reply request(const Call& c, size_t maxBytes) { return perform(c, maxBytes); }

Handle subscribe(const Request& r) {
  std::string key = r.key;
  if (key.empty()) {
    key = r.method + " " + r.url;
    for (auto& [k, v] : r.headers) key += "\n" + k + ": " + v;
    key += "\n" + r.body;
  }
  const uint32_t every = std::clamp(r.everySec, philo::kMinFeedSec, philo::kMaxFeedSec);
  Handle h;
  {
    std::lock_guard<std::mutex> l(mu);
    for (auto& f : feeds) {
      if (f->key == key) {
        f->idleSinceMs = 0;
        if (every < f->everySec) {
          f->everySec = every;
          if (!f->failures) f->due = true;
        }
        return f;
      }
    }
    h = std::make_shared<Feed>();
    h->key = std::move(key);
    h->call = Call{r.url, r.method, r.body, r.headers};
    h->maxBytes = r.maxBytes;
    h->prepare = r.prepare;
    h->digest = r.digest;
    h->everySec = every;
    feeds.push_back(h);
  }
  if (task) xTaskNotifyGive(task);
  return h;
}

void refresh(const std::string& prefix) {
  {
    std::lock_guard<std::mutex> l(mu);
    for (auto& f : feeds)
      if (f->key.compare(0, prefix.size(), prefix) == 0) {
        f->due = true;
        f->failures = 0;
      }
  }
  if (task) xTaskNotifyGive(task);
}

bool latest(const Handle& h, uint32_t& version, Snapshot& out) {
  if (!h) return false;
  std::lock_guard<std::mutex> l(mu);
  if (h->snap.version == version) return false;
  out = h->snap;
  version = out.version;
  return true;
}

}  // namespace feeds
