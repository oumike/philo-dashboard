// SPDX-License-Identifier: GPL-3.0-or-later
#include <unity.h>

#include <cstdlib>
#include <ctime>
#include <string>

#include "calendar.h"

using namespace philo::cal;

void setUp() {
  setenv("TZ", "EST5EDT,M3.2.0,M11.1.0", 1);
  tzset();
}
void tearDown() {}

namespace {

int64_t utc(int y, int m, int d, int h = 0, int mi = 0) { return daysFromCivil(y, m, d) * 86400 + h * 3600 + mi * 60; }

std::string cal(const std::string& body) {
  return "BEGIN:VCALENDAR\r\nVERSION:2.0\r\nPRODID:-//test//EN\r\n" + body + "END:VCALENDAR\r\n";
}

const char* kNewYork =
    "BEGIN:VTIMEZONE\r\nTZID:America/New_York\r\n"
    "BEGIN:DAYLIGHT\r\nTZOFFSETFROM:-0500\r\nRRULE:FREQ=YEARLY;BYMONTH=3;BYDAY=2SU\r\nDTSTART:20070311T020000\r\nTZOFFSETTO:-0400\r\nEND:DAYLIGHT\r\n"
    "BEGIN:STANDARD\r\nTZOFFSETFROM:-0400\r\nRRULE:FREQ=YEARLY;BYMONTH=11;BYDAY=1SU\r\nDTSTART:20071104T020000\r\nTZOFFSETTO:-0500\r\nEND:STANDARD\r\n"
    "END:VTIMEZONE\r\n";

Events parse(const std::string& body, int64_t from, int64_t to, size_t max = 50) {
  Events e;
  std::string err;
  TEST_ASSERT_TRUE_MESSAGE(parseIcs(cal(body), from, to, max, e, err), err.c_str());
  return e;
}

}  // namespace

void test_dates() {
  TEST_ASSERT_EQUAL_INT64(0, daysFromCivil(1970, 1, 1));
  int y, m, d;
  civilFromDays(daysFromCivil(2028, 2, 29), y, m, d);
  TEST_ASSERT_EQUAL(2028, y);
  TEST_ASSERT_EQUAL(2, m);
  TEST_ASSERT_EQUAL(29, d);
  TEST_ASSERT_EQUAL_INT64(utc(2026, 7, 1, 4), localToUtc(2026, 7, 1, 0, 0, 0));  // EDT
  int64_t t;
  TEST_ASSERT_TRUE(parseIsoTime("2026-12-05T10:00:00-05:00", t));
  TEST_ASSERT_EQUAL_INT64(utc(2026, 12, 5, 15), t);
  TEST_ASSERT_TRUE(parseIsoTime("2026-12-05T15:00:00.0000000", t));
  TEST_ASSERT_EQUAL_INT64(utc(2026, 12, 5, 15), t);
  TEST_ASSERT_TRUE(parseIsoTime("2026-12-05", t));
  TEST_ASSERT_EQUAL_INT64(utc(2026, 12, 5, 5), t);
  TEST_ASSERT_EQUAL_STRING("EST5EDT,M3.2.0,M11.1.0", posixZone("America/New_York"));
  TEST_ASSERT_EQUAL_STRING("EST5EDT,M3.2.0,M11.1.0", posixZone("Eastern Standard Time"));
  TEST_ASSERT_EQUAL_STRING("", posixZone("Mars/Olympus"));
}

void test_simple_events_text_and_window() {
  Events e = parse(
      "BEGIN:VEVENT\r\nUID:a\r\nDTSTART:20261205T150000Z\r\nDTEND:20261205T160000Z\r\n"
      "SUMMARY:Caf\xC3\xA9 \xE2\x80\x9C"
      "chat\xE2\x80\x9D\\, then \r\n lunch \xF0\x9F\x8D\x95\r\nLOCATION:Room 1\\nUpstairs\r\n"
      "BEGIN:VALARM\r\nTRIGGER:-PT10M\r\nSUMMARY:Not me\r\nEND:VALARM\r\nEND:VEVENT\r\n"
      "BEGIN:VEVENT\r\nUID:b\r\nDTSTART;VALUE=DATE:20261206\r\nDTEND;VALUE=DATE:20261208\r\nSUMMARY:Trip\r\nEND:VEVENT\r\n"
      "BEGIN:VEVENT\r\nUID:c\r\nDTSTART:20260101T150000Z\r\nDURATION:PT1H\r\nSUMMARY:Old\r\nEND:VEVENT\r\n"
      "BEGIN:VEVENT\r\nUID:d\r\nDTSTART:20261205T170000Z\r\nSTATUS:CANCELLED\r\nSUMMARY:Off\r\nEND:VEVENT\r\n",
      utc(2026, 12, 5), utc(2026, 12, 12));
  TEST_ASSERT_EQUAL(2, e.size());
  TEST_ASSERT_EQUAL_STRING("Cafe \"chat\", then lunch", e[0].title.c_str());
  TEST_ASSERT_EQUAL_STRING("Room 1 Upstairs", e[0].location.c_str());
  TEST_ASSERT_EQUAL_INT64(utc(2026, 12, 5, 16), e[0].end);
  TEST_ASSERT_TRUE(e[1].allDay);
  TEST_ASSERT_EQUAL_INT64(utc(2026, 12, 6, 5), e[1].start);  // local midnight
  TEST_ASSERT_EQUAL_INT64(utc(2026, 12, 8, 5), e[1].end);
}

void test_zones() {
  Events e = parse(std::string(kNewYork) +
                       "BEGIN:VEVENT\r\nUID:s\r\nDTSTART;TZID=America/New_York:20260701T090000\r\n"
                       "DTEND;TZID=America/New_York:20260701T100000\r\nSUMMARY:Summer\r\nEND:VEVENT\r\n"
                       "BEGIN:VEVENT\r\nUID:w\r\nDTSTART;TZID=America/New_York:20261201T090000\r\nSUMMARY:Winter\r\nEND:VEVENT\r\n"
                       "BEGIN:VEVENT\r\nUID:b\r\nDTSTART;TZID=Europe/Berlin:20260701T090000\r\nSUMMARY:Berlin\r\nEND:VEVENT\r\n"
                       "BEGIN:VEVENT\r\nUID:x\r\nDTSTART;TZID=\"W. Europe Standard Time\":20261201T090000\r\nSUMMARY:Win\r\nEND:VEVENT\r\n"
                       "BEGIN:VEVENT\r\nUID:f\r\nDTSTART:20261201T090000\r\nSUMMARY:Floating\r\nEND:VEVENT\r\n",
                   utc(2026, 6, 1), utc(2027, 1, 1));
  TEST_ASSERT_EQUAL(5, e.size());
  TEST_ASSERT_EQUAL_STRING("Berlin", e[0].title.c_str());
  TEST_ASSERT_EQUAL_INT64(utc(2026, 7, 1, 7), e[0].start);
  TEST_ASSERT_EQUAL_STRING("Summer", e[1].title.c_str());
  TEST_ASSERT_EQUAL_INT64(utc(2026, 7, 1, 13), e[1].start);
  TEST_ASSERT_EQUAL_INT64(utc(2026, 7, 1, 14), e[1].end);
  TEST_ASSERT_EQUAL_STRING("Win", e[2].title.c_str());
  TEST_ASSERT_EQUAL_INT64(utc(2026, 12, 1, 8), e[2].start);
  TEST_ASSERT_EQUAL_INT64(utc(2026, 12, 1, 14), e[3].start);  // Winter (EST)
  TEST_ASSERT_EQUAL_INT64(utc(2026, 12, 1, 14), e[4].start);  // Floating, device zone
}

void test_weekly_with_exceptions_and_dst() {
  // Mon/Wed 9:00 New York from Oct 26; Oct 28 removed; Nov 2 moved to 11:00.
  Events e = parse(std::string(kNewYork) +
                       "BEGIN:VEVENT\r\nUID:standup\r\nDTSTART;TZID=America/New_York:20261026T090000\r\n"
                       "DTEND;TZID=America/New_York:20261026T093000\r\nRRULE:FREQ=WEEKLY;BYDAY=MO,WE;COUNT=6\r\n"
                       "EXDATE;TZID=America/New_York:20261028T090000\r\nSUMMARY:Standup\r\nEND:VEVENT\r\n"
                       "BEGIN:VEVENT\r\nUID:standup\r\nRECURRENCE-ID;TZID=America/New_York:20261102T090000\r\n"
                       "DTSTART;TZID=America/New_York:20261102T110000\r\nDTEND;TZID=America/New_York:20261102T113000\r\n"
                       "SUMMARY:Standup (late)\r\nEND:VEVENT\r\n",
                   utc(2026, 10, 1), utc(2026, 12, 1));
  // Oct 26, (28 gone), Nov 2 moved, Nov 4, 9, 11 -> COUNT 6 ends there.
  TEST_ASSERT_EQUAL(5, e.size());
  TEST_ASSERT_EQUAL_INT64(utc(2026, 10, 26, 13), e[0].start);  // EDT
  TEST_ASSERT_EQUAL_STRING("Standup (late)", e[1].title.c_str());
  TEST_ASSERT_EQUAL_INT64(utc(2026, 11, 2, 16), e[1].start);
  TEST_ASSERT_EQUAL_INT64(utc(2026, 11, 4, 14), e[2].start);  // EST after Nov 1
  TEST_ASSERT_EQUAL_INT64(utc(2026, 11, 4, 14, 30), e[2].end);
  TEST_ASSERT_EQUAL_INT64(utc(2026, 11, 11, 14), e[4].start);
}

void test_monthly_yearly_daily() {
  Events e = parse(
      "BEGIN:VEVENT\r\nUID:m\r\nDTSTART:20260130T170000Z\r\nRRULE:FREQ=MONTHLY;BYDAY=-1FR\r\nSUMMARY:Last Friday\r\nEND:VEVENT\r\n"
      "BEGIN:VEVENT\r\nUID:y\r\nDTSTART;VALUE=DATE:20000310\r\nRRULE:FREQ=YEARLY\r\nSUMMARY:Birthday\r\nEND:VEVENT\r\n"
      "BEGIN:VEVENT\r\nUID:d\r\nDTSTART:20150101T120000Z\r\nRRULE:FREQ=DAILY;INTERVAL=2\r\nSUMMARY:Every other day\r\nEND:VEVENT\r\n"
      "BEGIN:VEVENT\r\nUID:u\r\nDTSTART:20260301T120000Z\r\nRRULE:FREQ=DAILY;UNTIL=20260303T120000Z\r\nSUMMARY:Three\r\nEND:VEVENT\r\n"
      "BEGIN:VEVENT\r\nUID:p\r\nDTSTART:20260105T150000Z\r\nRRULE:FREQ=MONTHLY;BYDAY=MO,TU,WE,TH,FR;BYSETPOS=-1\r\nSUMMARY:Last workday\r\nEND:VEVENT\r\n",
      utc(2026, 3, 1), utc(2026, 4, 1));
  int fridays = 0, birthdays = 0, other = 0, three = 0, workday = 0;
  for (const Event& x : e) {
    if (x.title == "Last Friday") {
      ++fridays;
      TEST_ASSERT_EQUAL_INT64(utc(2026, 3, 27, 17), x.start);
    } else if (x.title == "Birthday") {
      ++birthdays;
      TEST_ASSERT_TRUE(x.allDay);
      TEST_ASSERT_EQUAL_INT64(utc(2026, 3, 10, 4), x.start);  // DST began Mar 8
    } else if (x.title == "Every other day") {
      ++other;
    } else if (x.title == "Three") {
      ++three;
    } else if (x.title == "Last workday") {
      ++workday;
      TEST_ASSERT_EQUAL_INT64(utc(2026, 3, 31, 15), x.start);
    }
  }
  TEST_ASSERT_EQUAL(1, fridays);
  TEST_ASSERT_EQUAL(1, birthdays);
  TEST_ASSERT_TRUE(other == 15 || other == 16);
  TEST_ASSERT_EQUAL(3, three);
  TEST_ASSERT_EQUAL(1, workday);
}

void test_max_and_errors() {
  Events e = parse("BEGIN:VEVENT\r\nUID:d\r\nDTSTART:20260101T120000Z\r\nRRULE:FREQ=DAILY\r\nSUMMARY:Daily\r\nEND:VEVENT\r\n",
                   utc(2026, 1, 1), utc(2027, 1, 1), 10);
  TEST_ASSERT_EQUAL(10, e.size());
  TEST_ASSERT_EQUAL_INT64(utc(2026, 1, 10, 12), e[9].start);
  std::string err;
  TEST_ASSERT_FALSE(parseIcs("<html><body>Sign in</body></html>", 0, 1, 5, e, err));
  TEST_ASSERT_TRUE(err.size() > 0);
  TEST_ASSERT_EQUAL_STRING("https://p01-caldav.icloud.com/x.ics", icsUrl(" webcal://p01-caldav.icloud.com/x.ics ").c_str());
}

void test_caldav() {
  std::string href, err;
  TEST_ASSERT_TRUE(parseDavHref(
      R"(<?xml version="1.0"?><multistatus xmlns="DAV:"><response><href>/</href><propstat><prop><current-user-principal><href>/123/principal/</href></current-user-principal></prop></propstat></response></multistatus>)",
      "current-user-principal", href, err));
  TEST_ASSERT_EQUAL_STRING("/123/principal/", href.c_str());
  TEST_ASSERT_EQUAL_STRING("https://caldav.icloud.com/123/principal/", resolveUrl("https://caldav.icloud.com/", href).c_str());
  TEST_ASSERT_EQUAL_STRING("https://p4-caldav.icloud.com/123/calendars/",
                           resolveUrl("https://caldav.icloud.com/123/principal/", "https://p4-caldav.icloud.com/123/calendars/").c_str());
  TEST_ASSERT_EQUAL_STRING("https://h.example/dav/cal/work/", resolveUrl("https://h.example/dav/cal/", "work/").c_str());

  std::vector<CalendarInfo> cals;
  TEST_ASSERT_TRUE(parseDavCalendars(
      R"(<d:multistatus xmlns:d="DAV:" xmlns:c="urn:ietf:params:xml:ns:caldav">)"
      R"(<d:response><d:href>/cal/</d:href><d:propstat><d:prop><d:resourcetype><d:collection/></d:resourcetype></d:prop></d:propstat></d:response>)"
      R"(<d:response><d:href>/cal/home/</d:href><d:propstat><d:prop><d:resourcetype><d:collection/><c:calendar/></d:resourcetype><d:displayname>Home &amp; Family</d:displayname><c:supported-calendar-component-set><c:comp name="VEVENT"/></c:supported-calendar-component-set></d:prop></d:propstat></d:response>)"
      R"(<d:response><d:href>/cal/tasks/</d:href><d:propstat><d:prop><d:resourcetype><d:collection/><c:calendar/></d:resourcetype><d:displayname>Tasks</d:displayname><c:supported-calendar-component-set><c:comp name="VTODO"/></c:supported-calendar-component-set></d:prop></d:propstat></d:response>)"
      R"(</d:multistatus>)",
      cals, err));
  TEST_ASSERT_EQUAL(1, cals.size());
  TEST_ASSERT_EQUAL_STRING("/cal/home/", cals[0].id.c_str());
  TEST_ASSERT_EQUAL_STRING("Home & Family", cals[0].name.c_str());

  Events e;
  TEST_ASSERT_TRUE(parseDavReport(
      R"(<multistatus xmlns="DAV:" xmlns:C="urn:ietf:params:xml:ns:caldav"><response><href>/a.ics</href><propstat><prop><C:calendar-data>BEGIN:VCALENDAR
BEGIN:VEVENT
UID:1
DTSTART:20261205T150000Z
SUMMARY:Dentist &lt;3
END:VEVENT
END:VCALENDAR
</C:calendar-data></prop></propstat></response><response><href>/b.ics</href><propstat><prop><C:calendar-data><![CDATA[BEGIN:VCALENDAR
BEGIN:VEVENT
UID:2
DTSTART:20261205T140000Z
SUMMARY:Gym
END:VEVENT
END:VCALENDAR
]]></C:calendar-data></prop></propstat></response></multistatus>)",
      utc(2026, 12, 5), utc(2026, 12, 6), 10, e, err));
  TEST_ASSERT_EQUAL(2, e.size());
  TEST_ASSERT_EQUAL_STRING("Gym", e[0].title.c_str());
  TEST_ASSERT_EQUAL_STRING("Dentist <3", e[1].title.c_str());
  TEST_ASSERT_NOT_EQUAL(std::string::npos, davReportBody(utc(2026, 12, 5), utc(2026, 12, 6)).find("start=\"20261205T000000Z\""));
  TEST_ASSERT_EQUAL_STRING("Basic dXNlcjpwYXNz", basicAuth("user", "pass").c_str());
  TEST_ASSERT_EQUAL_STRING("Basic YTpi", basicAuth("a", "b").c_str());
}

void test_google_and_graph() {
  Events e;
  std::string err;
  TEST_ASSERT_TRUE(parseGoogleEvents(
      R"({"items":[{"summary":"Lunch","start":{"dateTime":"2026-12-05T12:00:00-05:00"},"end":{"dateTime":"2026-12-05T13:00:00-05:00"},"location":"Cafe"},
                   {"summary":"Holiday","start":{"date":"2026-12-05"},"end":{"date":"2026-12-06"}},
                   {"status":"cancelled","start":{"date":"2026-12-05"}}]})",
      10, e, err));
  TEST_ASSERT_EQUAL(2, e.size());
  TEST_ASSERT_EQUAL_STRING("Holiday", e[0].title.c_str());
  TEST_ASSERT_TRUE(e[0].allDay);
  TEST_ASSERT_EQUAL_INT64(utc(2026, 12, 5, 17), e[1].start);
  TEST_ASSERT_FALSE(parseGoogleEvents(R"({"error":{"code":401,"message":"Invalid Credentials"}})", 10, e, err));
  TEST_ASSERT_EQUAL_STRING("Invalid Credentials", err.c_str());

  TEST_ASSERT_TRUE(parseGraphEvents(
      R"({"value":[{"subject":"Review","isAllDay":false,"isCancelled":false,"start":{"dateTime":"2026-12-05T15:00:00.0000000","timeZone":"UTC"},"end":{"dateTime":"2026-12-05T16:00:00.0000000","timeZone":"UTC"},"location":{"displayName":"Teams"}},
                   {"subject":"Off","isAllDay":true,"start":{"dateTime":"2026-12-07T00:00:00.0000000"},"end":{"dateTime":"2026-12-08T00:00:00.0000000"}}]})",
      10, e, err));
  TEST_ASSERT_EQUAL(2, e.size());
  TEST_ASSERT_EQUAL_INT64(utc(2026, 12, 5, 15), e[0].start);
  TEST_ASSERT_EQUAL_STRING("Teams", e[0].location.c_str());
  TEST_ASSERT_EQUAL_INT64(utc(2026, 12, 7, 5), e[1].start);

  std::vector<CalendarInfo> cals;
  TEST_ASSERT_TRUE(parseGoogleCalendars(R"({"items":[{"id":"x@group","summary":"Team"},{"id":"me@gmail.com","summary":"Me","primary":true}]})", cals, err));
  TEST_ASSERT_EQUAL_STRING("me@gmail.com", cals[0].id.c_str());
  TEST_ASSERT_TRUE(parseGraphCalendars(R"({"value":[{"id":"A","name":"Birthdays"},{"id":"B","name":"Calendar","isDefaultCalendar":true}]})", cals, err));
  TEST_ASSERT_EQUAL_STRING("B", cals[0].id.c_str());
}

void test_oauth_replies() {
  DeviceCode dc;
  std::string err;
  TEST_ASSERT_TRUE(parseDeviceCode(R"({"device_code":"D","user_code":"ABCD-EFGH","verification_uri":"https://microsoft.com/devicelogin","expires_in":900,"interval":5})", dc, err));
  TEST_ASSERT_EQUAL_STRING("ABCD-EFGH", dc.userCode.c_str());
  Token t;
  bool pending, slow;
  TEST_ASSERT_FALSE(parseToken(R"({"error":"authorization_pending"})", t, pending, slow, err));
  TEST_ASSERT_TRUE(pending);
  TEST_ASSERT_FALSE(parseToken(R"({"error":"invalid_grant","error_description":"AADSTS70000"})", t, pending, slow, err));
  TEST_ASSERT_FALSE(pending);
  TEST_ASSERT_TRUE(err.size() > 0);
  TEST_ASSERT_TRUE(parseToken(R"({"access_token":"A","refresh_token":"R","expires_in":3599})", t, pending, slow, err));
  TEST_ASSERT_EQUAL_STRING("R", t.refresh.c_str());
}

void test_google_sign_in() {
  // RFC 7636 appendix B.
  TEST_ASSERT_EQUAL_STRING("E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM",
                           pkceChallenge("dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk").c_str());
  const std::string u = googleAuthUrl("id.apps", "CH", "st");
  TEST_ASSERT_NOT_EQUAL(std::string::npos, u.find("redirect_uri=https%3A%2F%2Foumike.github.io%2Fphilo-dashboard%2Foauth.html&"));
  TEST_ASSERT_NOT_EQUAL(std::string::npos, u.find("code_challenge=CH&state=st"));
  std::string code, state, err;
  TEST_ASSERT_TRUE(parseRedirect(" http://127.0.0.1/?state=st&code=4%2F0Ab_x&scope=https%3A%2F%2Fwww.googleapis.com ", code, state, err));
  TEST_ASSERT_EQUAL_STRING("4/0Ab_x", code.c_str());
  TEST_ASSERT_EQUAL_STRING("st", state.c_str());
  TEST_ASSERT_FALSE(parseRedirect("http://127.0.0.1/?error=access_denied&state=st", code, state, err));
  TEST_ASSERT_EQUAL_STRING("Sign-in was cancelled", err.c_str());
  TEST_ASSERT_FALSE(parseRedirect("http://127.0.0.1/", code, state, err));

  TEST_ASSERT_EQUAL_STRING("n0|http://philo.local", googleState("n0", "http://philo.local").c_str());
  TEST_ASSERT_TRUE(deviceOrigin("http://philo.local"));
  TEST_ASSERT_TRUE(deviceOrigin("http://192.168.50.57:8080"));
  TEST_ASSERT_FALSE(deviceOrigin("https://philo.local"));
  TEST_ASSERT_FALSE(deviceOrigin("http://philo.local/x"));
  TEST_ASSERT_FALSE(deviceOrigin("http://evil.com@philo.local"));
  TEST_ASSERT_FALSE(deviceOrigin("http://philo.local:"));
  TEST_ASSERT_FALSE(deviceOrigin("http://"));
  TEST_ASSERT_FALSE(deviceOrigin("javascript:alert(1)"));
}

void test_sources_and_merge() {
  std::vector<Source> s;
  std::string err;
  TEST_ASSERT_TRUE(parseSources("", s, err));
  TEST_ASSERT_EQUAL(0, s.size());
  TEST_ASSERT_TRUE(parseSources(R"([{"a":"acc1","c":"/cal/home/","k":3},{"u":"webcal://x/y.ics","k":99},{"k":1}])", s, err));
  TEST_ASSERT_EQUAL(2, s.size());
  TEST_ASSERT_EQUAL_STRING("acc1", s[0].account.c_str());
  TEST_ASSERT_EQUAL_STRING("/cal/home/", s[0].calendar.c_str());
  TEST_ASSERT_EQUAL(3, s[0].color);
  TEST_ASSERT_EQUAL_STRING("webcal://x/y.ics", s[1].url.c_str());
  TEST_ASSERT_EQUAL(kSourceColors - 1, s[1].color);
  TEST_ASSERT_FALSE(parseSources("{}", s, err));
  TEST_ASSERT_FALSE(parseSources(R"([{"u":"a"},{"u":"b"},{"u":"c"},{"u":"d"},{"u":"e"},{"u":"f"},{"u":"g"}])", s, err));

  std::vector<Events> lists(2);
  lists[0].resize(2);
  lists[0][0].start = 300;
  lists[0][0].title = "late";
  lists[0][1].start = 100;
  lists[0][1].title = "early";
  lists[1].resize(2);
  lists[1][0].start = 200;
  lists[1][0].title = "middle";
  lists[1][1].start = 100;
  lists[1][1].allDay = true;
  lists[1][1].title = "all day";
  const Events m = mergeEvents(lists, 3);
  TEST_ASSERT_EQUAL(3, m.size());
  TEST_ASSERT_EQUAL_STRING("all day", m[0].title.c_str());
  TEST_ASSERT_EQUAL(1, m[0].source);
  TEST_ASSERT_EQUAL_STRING("early", m[1].title.c_str());
  TEST_ASSERT_EQUAL(0, m[1].source);
  TEST_ASSERT_EQUAL_STRING("middle", m[2].title.c_str());
  TEST_ASSERT_EQUAL(1, m[2].source);
}

void test_compact_round_trip() {
  Events in(2), out;
  in[0].start = utc(2026, 12, 5, 15);
  in[0].end = utc(2026, 12, 5, 16);
  in[0].title = "A \"quoted\" title";
  in[0].location = "Here";
  in[1].start = utc(2026, 12, 6, 5);
  in[1].end = utc(2026, 12, 7, 5);
  in[1].allDay = true;
  in[1].title = "Day";
  std::string err;
  TEST_ASSERT_TRUE(eventsFromJson(eventsToJson(in), out, err));
  TEST_ASSERT_EQUAL(2, out.size());
  TEST_ASSERT_EQUAL_INT64(in[0].start, out[0].start);
  TEST_ASSERT_EQUAL_STRING(in[0].title.c_str(), out[0].title.c_str());
  TEST_ASSERT_TRUE(out[1].allDay);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_dates);
  RUN_TEST(test_simple_events_text_and_window);
  RUN_TEST(test_zones);
  RUN_TEST(test_weekly_with_exceptions_and_dst);
  RUN_TEST(test_monthly_yearly_daily);
  RUN_TEST(test_max_and_errors);
  RUN_TEST(test_caldav);
  RUN_TEST(test_google_and_graph);
  RUN_TEST(test_oauth_replies);
  RUN_TEST(test_google_sign_in);
  RUN_TEST(test_sources_and_merge);
  RUN_TEST(test_compact_round_trip);
  return UNITY_END();
}
