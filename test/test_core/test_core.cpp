// SPDX-License-Identifier: GPL-3.0-or-later
#include <unity.h>

#include <string>

#include "backup.h"
#include "config.h"
#include "feed_data.h"
#include "widget_types.h"
#include "layout.h"
#include "ota_logic.h"
#include "pairing.h"

using namespace philo;

void setUp() {}
void tearDown() {}

namespace {

PageCfg pageOf(std::initializer_list<Size> sizes) {
  PageCfg p;
  for (Size s : sizes) p.widgets.push_back({"layout", s});
  return p;
}

uint32_t seq = 0;
uint32_t counterRng() { return ++seq * 2654435761u; }

}  // namespace

// ---- layout ------------------------------------------------------------------

void test_mixed_page_fits_one_screen() {
  auto pages = pack({pageOf({Size::Eighth, Size::Half, Size::Eighth, Size::Quarter})});
  TEST_ASSERT_EQUAL(1, pages.size());
  const auto& it = pages[0].items;
  // The eighth starts half 0, the half takes half 1, the next eighth fills
  // the first row and the quarter the second.
  TEST_ASSERT_EQUAL(0, it[0].half);
  TEST_ASSERT_EQUAL(1, it[1].half);
  TEST_ASSERT_EQUAL(0, it[2].half);
  TEST_ASSERT_EQUAL(1, it[2].col);
  TEST_ASSERT_EQUAL(0, it[3].half);
  TEST_ASSERT_EQUAL(1, it[3].row);
}

void test_what_does_not_fit_is_left_out() {
  auto pages = pack({pageOf({Size::Half, Size::Quarter, Size::Half}), pageOf({}),
                     pageOf({Size::Eighth})});
  TEST_ASSERT_EQUAL(2, pages.size());
  TEST_ASSERT_EQUAL(2, pages[0].items.size());
  TEST_ASSERT_EQUAL(1, pages[0].items[1].src);
  TEST_ASSERT_EQUAL(2, pages[1].srcPage);  // the empty page is left out
}

void test_full_needs_an_empty_page() {
  auto pages = pack({pageOf({Size::Eighth, Size::Full, Size::Eighth})});
  TEST_ASSERT_EQUAL(1, pages.size());
  TEST_ASSERT_EQUAL(2, pages[0].items.size());
  TEST_ASSERT_EQUAL(2, pages[0].items[1].src);
}

void test_spots_go_first() {
  PageCfg p = pageOf({Size::Eighth, Size::Half, Size::Eighth, Size::Quarter, Size::Eighth});
  const int at[] = {kAtAuto, 0, 7, 4, 7};  // the second 7 is taken
  for (int i = 0; i < 5; ++i) p.widgets[i].at = at[i];
  auto pages = pack({p});
  const auto& it = pages[0].items;
  TEST_ASSERT_EQUAL(4, it.size());
  TEST_ASSERT_EQUAL(0, it[0].src);
  TEST_ASSERT_EQUAL(6, it[0].at());  // the only cell left
  TEST_ASSERT_EQUAL(0, it[1].at());
  TEST_ASSERT_EQUAL(7, it[2].at());
  TEST_ASSERT_EQUAL(4, it[3].at());
}

void test_pixel_rects_per_orientation() {
  Placed q;
  q.size = Size::Quarter;
  q.half = 1;
  q.row = 1;
  Rect l = pixelRect(q, 1280, 720);  // right half, bottom row
  TEST_ASSERT_EQUAL(640, l.x);
  TEST_ASSERT_EQUAL(360, l.y);
  TEST_ASSERT_EQUAL(640, l.w);
  TEST_ASSERT_EQUAL(360, l.h);
  Rect p = pixelRect(q, 720, 1280);  // bottom half, its bottom row
  TEST_ASSERT_EQUAL(0, p.x);
  TEST_ASSERT_EQUAL(960, p.y);
  TEST_ASSERT_EQUAL(720, p.w);
  TEST_ASSERT_EQUAL(320, p.h);
}

// ---- config and backups --------------------------------------------------------

void test_config_json_keeps_password_when_left_out() {
  Config c = defaultConfig();
  c.ssid = "home";
  c.pass = "secret";
  std::string err;
  TEST_ASSERT_TRUE(fromJson(R"({"wifi":{"ssid":"home"},"brightness":40})", c, err));
  TEST_ASSERT_EQUAL_STRING("secret", c.pass.c_str());
  TEST_ASSERT_EQUAL(40, c.brightness);
  TEST_ASSERT_EQUAL(std::string::npos, toJson(c, false).find("secret"));
}

void test_config_json_rejects_bad_input_untouched() {
  Config c = defaultConfig();
  std::string err;
  TEST_ASSERT_FALSE(fromJson(R"({"brightness":20,"pages":[{"widgets":[{"type":"Not ok!","size":"half"}]}]})", c, err));
  TEST_ASSERT_EQUAL(80, c.brightness);
  TEST_ASSERT_FALSE(fromJson(R"({"rotation":7})", c, err));
  TEST_ASSERT_FALSE(fromJson(R"({"bgOpacity":101})", c, err));
  TEST_ASSERT_TRUE(fromJson(R"({"bgOpacity":35})", c, err));
  Config back = defaultConfig();
  TEST_ASSERT_TRUE(fromJson(toJson(c, false), back, err));
  TEST_ASSERT_EQUAL(35, back.bgOpacity);
  TEST_ASSERT_FALSE(fromJson(R"({"autoUpdate":"yes"})", c, err));
  TEST_ASSERT_TRUE(fromJson(R"({"autoUpdate":true})", c, err));
  TEST_ASSERT_TRUE(fromJson(toJson(c, false), back, err));
  TEST_ASSERT_TRUE(back.autoUpdate);
}

void test_config_json_spots_and_page_limit() {
  Config c = defaultConfig();
  std::string err;
  TEST_ASSERT_TRUE(fromJson(R"({"pages":[{"widgets":[{"type":"a","size":"quarter","at":6}]},{"widgets":[]},
                               {"widgets":[{"type":"b","size":"eighth"}]}]})", c, err));
  TEST_ASSERT_EQUAL(kMaxPages, c.pages.size());
  TEST_ASSERT_EQUAL(6, c.pages[0].widgets[0].at);
  Config r = defaultConfig();
  TEST_ASSERT_TRUE(fromJson(toJson(c, false), r, err));
  TEST_ASSERT_EQUAL(6, r.pages[0].widgets[0].at);
  TEST_ASSERT_FALSE(fromJson(R"({"pages":[{"widgets":[{"type":"a","size":"quarter","at":5}]}]})", c, err));
  TEST_ASSERT_FALSE(fromJson(R"({"pages":[{"widgets":[{"type":"a","size":"half","at":2}]}]})", c, err));
  TEST_ASSERT_FALSE(fromJson(R"({"pages":[{"widgets":[{"type":"a","size":"eighth","at":8}]}]})", c, err));
}

void test_theme_json_and_auto_hours() {
  Config c = defaultConfig();
  std::string err;
  TEST_ASSERT_TRUE(fromJson(R"({"theme":"night"})", c, err));
  TEST_ASSERT_TRUE(c.theme == Theme::Night);
  Config r = defaultConfig();
  TEST_ASSERT_TRUE(fromJson(toJson(c, false), r, err));
  TEST_ASSERT_TRUE(r.theme == Theme::Night);
  TEST_ASSERT_FALSE(fromJson(R"({"theme":"neon"})", c, err));
  TEST_ASSERT_TRUE(c.theme == Theme::Night);
  TEST_ASSERT_TRUE(nightAt(Theme::Auto, 22));
  TEST_ASSERT_TRUE(nightAt(Theme::Auto, 6));
  TEST_ASSERT_FALSE(nightAt(Theme::Auto, 7));
  TEST_ASSERT_FALSE(nightAt(Theme::Auto, -1));
  TEST_ASSERT_FALSE(nightAt(Theme::Day, 23));
}

void test_widget_options_checked_and_merged() {
  registerWidgetType({"weather", "Weather", "", kAllSizes,
                      R"([{"key":"city","type":"text","default":"Boston","maxLen":8},
                          {"key":"units","type":"select","choices":["F","C"],"default":"F"},
                          {"key":"days","type":"number","min":1,"max":7,"default":5}])"});
  registerWidgetType({"tiny", "Tiny", "", sizeBit(Size::Eighth), "[]"});
  Config c = defaultConfig();
  std::string err;
  TEST_ASSERT_TRUE(fromJson(R"({"pages":[{"widgets":[{"type":"weather","size":"half","options":{"units":"C"}}]}]})", c, err));
  const WidgetType* t = findWidgetType("weather");
  TEST_ASSERT_NOT_NULL(t);
  TEST_ASSERT_EQUAL_STRING(R"({"city":"Boston","units":"C","days":5})",
                           mergedOptions(*t, c.pages[0].widgets[0].options).c_str());
  Config r = defaultConfig();
  TEST_ASSERT_TRUE(fromJson(toJson(c, false), r, err));
  TEST_ASSERT_EQUAL_STRING(R"({"units":"C"})", r.pages[0].widgets[0].options.c_str());

  TEST_ASSERT_FALSE(fromJson(R"({"pages":[{"widgets":[{"type":"weather","size":"half","options":{"units":"K"}}]}]})", c, err));
  TEST_ASSERT_FALSE(fromJson(R"({"pages":[{"widgets":[{"type":"weather","size":"half","options":{"days":9}}]}]})", c, err));
  TEST_ASSERT_FALSE(fromJson(R"({"pages":[{"widgets":[{"type":"weather","size":"half","options":{"city":"Far too long"}}]}]})", c, err));
  TEST_ASSERT_FALSE(fromJson(R"({"pages":[{"widgets":[{"type":"weather","size":"half","options":{"color":"red"}}]}]})", c, err));
  TEST_ASSERT_FALSE(fromJson(R"({"pages":[{"widgets":[{"type":"tiny","size":"half"}]}]})", c, err));
  unregisterWidgetType("tiny");
  TEST_ASSERT_NULL(findWidgetType("tiny"));
  TEST_ASSERT_NOT_NULL(findWidgetType("weather"));
  // A widget this firmware doesn't have survives a load, options and all.
  TEST_ASSERT_TRUE(fromJson(R"({"pages":[{"widgets":[{"type":"future","size":"quarter","options":{"x":1}}]}]})", c, err));
  TEST_ASSERT_EQUAL_STRING("future", c.pages[0].widgets[0].type.c_str());
  TEST_ASSERT_EQUAL_STRING(R"({"x":1})", c.pages[0].widgets[0].options.c_str());
}

void test_backup_round_trip() {
  Config c = defaultConfig();
  c.ssid = "home";
  c.pass = "secret";
  c.rotation = 2;
  std::string json = backupToJson(c, {"Tab5", "0.1.0", 1764800000});
  Config r;
  std::string err;
  TEST_ASSERT_TRUE(backupFromJson(json, r, err));
  TEST_ASSERT_EQUAL_STRING("secret", r.pass.c_str());
  TEST_ASSERT_EQUAL(2, r.rotation);
  TEST_ASSERT_EQUAL(c.pages.size(), r.pages.size());
  TEST_ASSERT_FALSE(backupFromJson(R"({"format":"other","config":{}})", r, err));
}

void test_backup_names() {
  std::string n = backupFileName(1764800000, {});
  TEST_ASSERT_TRUE(validBackupName(n));
  TEST_ASSERT_EQUAL_STRING("philo-20251203-221320-2.json", backupFileName(1764800000, {n}).c_str());
  TEST_ASSERT_EQUAL_STRING("philo-nodate-1.json", backupFileName(0, {}).c_str());
  TEST_ASSERT_FALSE(validBackupName("../philo-x.json"));
  TEST_ASSERT_FALSE(validBackupName("other.json"));
}

// ---- pairing ---------------------------------------------------------------------

void test_code_is_one_time() {
  Pairing p(counterRng);
  std::string id = p.start("1.2.3.4", 0), token, again;
  int left;
  TEST_ASSERT_TRUE(p.pending(10));
  TEST_ASSERT_EQUAL(4, p.code().size());
  const std::string code = p.code();
  TEST_ASSERT_EQUAL(int(Pairing::CodeResult::Ok), int(p.submit(id, code, 10, token, left)));
  TEST_ASSERT_TRUE(p.valid(token, 20));
  TEST_ASSERT_FALSE(p.pending(20));
  TEST_ASSERT_EQUAL(int(Pairing::CodeResult::Unknown), int(p.submit(id, code, 30, again, left)));
}

void test_wrong_codes_lock_out() {
  Pairing p(counterRng);
  std::string id = p.start("c", 0), token;
  const std::string bad = p.code() == "0000" ? "0001" : "0000";
  int left = 0;
  for (int i = 1; i < Pairing::kMaxAttempts; ++i) {
    TEST_ASSERT_EQUAL(int(Pairing::CodeResult::Wrong), int(p.submit(id, bad, 0, token, left)));
    TEST_ASSERT_EQUAL(Pairing::kMaxAttempts - i, left);
  }
  TEST_ASSERT_EQUAL(int(Pairing::CodeResult::Locked), int(p.submit(id, bad, 0, token, left)));
  TEST_ASSERT_EQUAL(int(Pairing::CodeResult::Unknown), int(p.submit(id, p.code(), 0, token, left)));
}

void test_allow_on_device_hands_token_to_poll_once() {
  Pairing p(counterRng);
  std::string id = p.start("c", 0), token;
  TEST_ASSERT_EQUAL(int(Pairing::State::Pending), int(p.poll(id, 5, token)));
  p.approve();
  TEST_ASSERT_EQUAL(int(Pairing::State::Approved), int(p.poll(id, 6, token)));
  TEST_ASSERT_TRUE(p.valid(token, 7));
  std::string second;
  TEST_ASSERT_EQUAL(int(Pairing::State::Unknown), int(p.poll(id, 8, second)));
}

void test_request_expires_and_sessions_idle_out() {
  Pairing p(counterRng);
  std::string id = p.start("c", 0), token;
  TEST_ASSERT_EQUAL(int(Pairing::State::Expired), int(p.poll(id, Pairing::kRequestTtlMs, token)));
  id = p.start("c", 0);
  p.approve();
  p.poll(id, 0, token);
  TEST_ASSERT_TRUE(p.valid(token, Pairing::kSessionIdleMs - 1));
  TEST_ASSERT_FALSE(p.valid(token, 2 * Pairing::kSessionIdleMs));
}

// ---- feeds ---------------------------------------------------------------------

void test_feed_urls_and_retry() {
  TEST_ASSERT_EQUAL_STRING("New%20York%2C%20NY", urlEncode("New York, NY").c_str());
  TEST_ASSERT_EQUAL_STRING("https://geocoding-api.open-meteo.com/v1/search?name=Boston&count=10&language=en&format=json",
                           geocodeUrl("Boston, MA").c_str());
  TEST_ASSERT_EQUAL_STRING("https://query1.finance.yahoo.com/v8/finance/chart/BRK-B?range=1d&interval=5m",
                           quoteUrl("BRK-B", true).c_str());
  TEST_ASSERT_EQUAL(600u, retryDelaySec(600, 0));
  TEST_ASSERT_EQUAL(15u, retryDelaySec(600, 1));
  TEST_ASSERT_EQUAL(60u, retryDelaySec(600, 3));
  TEST_ASSERT_EQUAL(30u, retryDelaySec(5, 9));  // capped at the (minimum) interval
  TEST_ASSERT_EQUAL(kMaxFeedSec, retryDelaySec(90 * 24 * 3600, 0));
  TEST_ASSERT_EQUAL_STRING("Not found", httpError(404).c_str());
}

void test_coords_and_geocode_hint() {
  Place p;
  TEST_ASSERT_TRUE(parseCoords(" 42.36, -71.06 ", p));
  TEST_ASSERT_EQUAL_FLOAT(-71.06f, float(p.lon));
  TEST_ASSERT_FALSE(parseCoords("Boston", p));
  TEST_ASSERT_FALSE(parseCoords("95,10", p));
  const char* json = R"({"results":[
    {"name":"Portland","latitude":45.5,"longitude":-122.7,"admin1":"Oregon","country_code":"US"},
    {"name":"Portland","latitude":43.7,"longitude":-70.3,"admin1":"Maine","country_code":"US"}]})";
  std::string err;
  TEST_ASSERT_TRUE(parseGeocode(json, "Portland, ME", p, err));
  TEST_ASSERT_EQUAL_FLOAT(43.7f, float(p.lat));
  TEST_ASSERT_TRUE(parseGeocode(json, "Portland", p, err));
  TEST_ASSERT_EQUAL_FLOAT(45.5f, float(p.lat));
  TEST_ASSERT_FALSE(parseGeocode(R"({"generationtime_ms":0.1})", "Nowhere", p, err));
  TEST_ASSERT_EQUAL_STRING("Place not found", err.c_str());
}

void test_forecast_parse() {
  const char* json = R"({"current":{"temperature_2m":21.4,"weather_code":2},
    "daily":{"time":["2026-12-04","2026-12-05"],"weather_code":[61,0],
    "temperature_2m_max":[22.0,25.5],"temperature_2m_min":[12.0,null]}})";
  Weather w;
  std::string err;
  TEST_ASSERT_TRUE(parseForecast(json, w, err));
  TEST_ASSERT_EQUAL_FLOAT(21.4f, float(w.temp));
  TEST_ASSERT_EQUAL(1, w.days);  // the day with a missing low is dropped
  TEST_ASSERT_EQUAL_STRING("Fri", w.dayName[0]);
  TEST_ASSERT_EQUAL_STRING("Rain", weatherShort(w.dayCode[0]));
  TEST_ASSERT_EQUAL_STRING("Partly cloudy", weatherText(w.code));
  TEST_ASSERT_EQUAL_STRING("Thu", weekdayOf("1970-01-01"));
  TEST_ASSERT_EQUAL_STRING("", weekdayOf("soon"));
  TEST_ASSERT_FALSE(parseForecast(R"({"error":true,"reason":"Bad latitude"})", w, err));
  TEST_ASSERT_EQUAL_STRING("Bad latitude", err.c_str());
}

void test_quote_parse() {
  const char* json = R"({"chart":{"result":[{"meta":{"symbol":"AAPL","regularMarketPrice":110.0,
    "chartPreviousClose":100.0,"currency":"USD"},"timestamp":[1,2,3],
    "indicators":{"quote":[{"open":[1,2,3],"close":[101.5,null,109.0]}]}}],"error":null}})";
  Quote q;
  std::string err;
  TEST_ASSERT_TRUE(parseQuote(json, q, err));
  TEST_ASSERT_EQUAL_STRING("AAPL", q.symbol.c_str());
  TEST_ASSERT_EQUAL_FLOAT(10.0f, float(q.changePct()));
  TEST_ASSERT_EQUAL(2, int(q.closes.size()));
  TEST_ASSERT_FALSE(parseQuote(
      R"({"chart":{"result":null,"error":{"code":"Not Found","description":"No data found, symbol may be delisted"}}})",
      q, err));
  TEST_ASSERT_EQUAL_STRING("No data found, symbol may be delisted", err.c_str());
}

void test_github_parse() {
  GithubUser u;
  std::string err;
  TEST_ASSERT_TRUE(parseGithubUser(R"({"login":"octocat","public_repos":8,"followers":9000})", u, err));
  TEST_ASSERT_EQUAL(8, u.repos);
  TEST_ASSERT_FALSE(parseGithubUser(R"({"message":"Not Found","status":"404"})", u, err));
  TEST_ASSERT_EQUAL_STRING("User not found", err.c_str());
  int n = 0;
  TEST_ASSERT_TRUE(parseSearchCount(R"({"total_count":3,"items":[{"title":"x"}]})", n, err));
  TEST_ASSERT_EQUAL(3, n);
  std::vector<std::string> lines;
  const char* events = R"([
    {"type":"PushEvent","repo":{"name":"o/a"},"payload":{"commits":[]}},
    {"type":"PullRequestEvent","repo":{"name":"o/b"},"payload":{"action":"opened"}},
    {"type":"CreateEvent","repo":{"name":"o/c"},"payload":{"ref_type":"branch"}},
    {"type":"WatchEvent","repo":{"name":"o/d"},"payload":{"action":"started"}}])";
  TEST_ASSERT_TRUE(parseGithubEvents(events, lines, 3, err));
  TEST_ASSERT_EQUAL(3, int(lines.size()));
  TEST_ASSERT_EQUAL_STRING("Pushed to o/a", lines[0].c_str());
  TEST_ASSERT_EQUAL_STRING("Opened PR in o/b", lines[1].c_str());
  TEST_ASSERT_EQUAL_STRING("New branch in o/c", lines[2].c_str());
  TEST_ASSERT_FALSE(parseGithubEvents(R"({"message":"API rate limit exceeded for 1.2.3.4."})", lines, 3, err));
  TEST_ASSERT_EQUAL_STRING("Rate limited", err.c_str());
}

void test_ota_versions() {
  TEST_ASSERT_EQUAL(0, ota::compareVersions("0.1.0", "v0.1.0"));
  TEST_ASSERT_EQUAL(-1, ota::compareVersions("0.1.0", "v0.1.1"));
  TEST_ASSERT_EQUAL(-1, ota::compareVersions("0.9.9", "v0.10.0"));
  TEST_ASSERT_EQUAL(1, ota::compareVersions("1.0.0", "v0.99.99"));
  TEST_ASSERT_EQUAL(0, ota::compareVersions("0.2", "v0.2.0"));
  // Build metadata and prerelease tails never make a build look newer.
  TEST_ASSERT_EQUAL(0, ota::compareVersions("0.2.0+abc", "v0.2.0"));
  TEST_ASSERT_EQUAL(0, ota::compareVersions("0.2.0-dev.3", "v0.2.0"));
}

void test_ota_tag_and_assets() {
  TEST_ASSERT_EQUAL_STRING("v1.2.3",
      ota::tagFromLocation("https://github.com/oumike/philo-dashboard/releases/tag/v1.2.3").c_str());
  TEST_ASSERT_EQUAL_STRING("", ota::tagFromLocation("https://github.com/oumike/philo-dashboard/releases").c_str());
  TEST_ASSERT_EQUAL_STRING("", ota::tagFromLocation(".../releases/tag/v1.2.3-alpha.1").c_str());
  TEST_ASSERT_EQUAL_STRING("", ota::tagFromLocation(".../releases/tag/v1.2").c_str());
  TEST_ASSERT_EQUAL_STRING("", ota::tagFromLocation(".../releases/tag/v1.2.3/../x").c_str());
  TEST_ASSERT_EQUAL_STRING(
      "https://github.com/oumike/philo-dashboard/releases/download/v1.2.3/philo-dashboard-tab5-v1.2.3-ota.bin",
      ota::assetUrl("tab5", "v1.2.3").c_str());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_mixed_page_fits_one_screen);
  RUN_TEST(test_what_does_not_fit_is_left_out);
  RUN_TEST(test_full_needs_an_empty_page);
  RUN_TEST(test_spots_go_first);
  RUN_TEST(test_pixel_rects_per_orientation);
  RUN_TEST(test_config_json_keeps_password_when_left_out);
  RUN_TEST(test_config_json_rejects_bad_input_untouched);
  RUN_TEST(test_config_json_spots_and_page_limit);
  RUN_TEST(test_theme_json_and_auto_hours);
  RUN_TEST(test_widget_options_checked_and_merged);
  RUN_TEST(test_backup_round_trip);
  RUN_TEST(test_backup_names);
  RUN_TEST(test_code_is_one_time);
  RUN_TEST(test_wrong_codes_lock_out);
  RUN_TEST(test_allow_on_device_hands_token_to_poll_once);
  RUN_TEST(test_request_expires_and_sessions_idle_out);
  RUN_TEST(test_feed_urls_and_retry);
  RUN_TEST(test_coords_and_geocode_hint);
  RUN_TEST(test_forecast_parse);
  RUN_TEST(test_quote_parse);
  RUN_TEST(test_github_parse);
  RUN_TEST(test_ota_versions);
  RUN_TEST(test_ota_tag_and_assets);
  return UNITY_END();
}
