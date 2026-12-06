// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// Calendar data for the calendar widget, from any of: an iCal (.ics) link,
// a CalDAV server, Google Calendar or Microsoft 365 / Outlook.com. Everything
// here is network-free so it gets native tests; src/calendars.cpp does the
// fetching and the sign-ins.
//
// Times are Unix seconds (UTC). "Local" means the process time zone (the
// device's TZ setting), used for floating and all-day times.
namespace philo::cal {

struct Event {
  int64_t start = 0, end = 0;  // end is exclusive; all-day ends at local midnight
  bool allDay = false;
  std::string title, location;
};

// Events overlapping [from, to), sorted by start (all-day first on a tie), at
// most `max`. Text is cleaned to ASCII for the device fonts.
using Events = std::vector<Event>;

// ---- iCalendar (RFC 5545) ----------------------------------------------------
// Handles folding, escapes, DATE and DATE-TIME (UTC, floating or TZID with
// the file's VTIMEZONE, else an IANA/Windows name it knows), DURATION, RRULE
// (DAILY/WEEKLY/MONTHLY/YEARLY with INTERVAL, COUNT, UNTIL, BYDAY, BYMONTHDAY,
// BYMONTH, BYSETPOS), RDATE, EXDATE, RECURRENCE-ID overrides and cancelled
// events.
bool parseIcs(std::string_view ics, int64_t from, int64_t to, size_t max, Events& out, std::string& err);

// "webcal://..." -> "https://..."; anything else unchanged.
std::string icsUrl(std::string_view link);

// ---- CalDAV (RFC 4791) ---------------------------------------------------------
// The Authorization header value for a user name and (app) password.
std::string basicAuth(std::string_view user, std::string_view pass);
// Bodies to send. Discovery: PROPFIND the server for the principal, the
// principal for its calendar home, then the home (Depth 1) for calendars.
std::string davPrincipalBody();
std::string davHomeBody();
std::string davCalendarsBody();
// REPORT (Depth 1) on a calendar for events in [from, to).
std::string davReportBody(int64_t from, int64_t to);

// Href inside <current-user-principal> / <calendar-home-set>.
bool parseDavHref(std::string_view xml, std::string_view prop, std::string& out, std::string& err);
struct CalendarInfo {
  std::string id, name;  // id: Google calendar id, Graph id or CalDAV href
};
// Collections that hold events (VEVENT), from the Depth 1 PROPFIND.
bool parseDavCalendars(std::string_view xml, std::vector<CalendarInfo>& out, std::string& err);
// The REPORT's multistatus: every calendar-data, parsed as iCal.
bool parseDavReport(std::string_view xml, int64_t from, int64_t to, size_t max, Events& out, std::string& err);
// "https://host/a/b" + "/x/y/" -> "https://host/x/y/"; absolute hrefs as they are.
std::string resolveUrl(std::string_view base, std::string_view href);

// ---- Google Calendar API -------------------------------------------------------
std::string googleEventsUrl(std::string_view calendarId, int64_t from, int64_t to);
constexpr const char* kGoogleCalendarsUrl =
    "https://www.googleapis.com/calendar/v3/users/me/calendarList?minAccessRole=reader&fields=items(id,summary,primary)";
bool parseGoogleEvents(std::string_view json, size_t max, Events& out, std::string& err);
bool parseGoogleCalendars(std::string_view json, std::vector<CalendarInfo>& out, std::string& err);

// ---- Microsoft Graph -----------------------------------------------------------
// Ask with the header Prefer: outlook.timezone="UTC".
std::string graphEventsUrl(std::string_view calendarId, int64_t from, int64_t to);
constexpr const char* kGraphCalendarsUrl = "https://graph.microsoft.com/v1.0/me/calendars?$select=id,name,isDefaultCalendar";
bool parseGraphEvents(std::string_view json, size_t max, Events& out, std::string& err);
bool parseGraphCalendars(std::string_view json, std::vector<CalendarInfo>& out, std::string& err);

// ---- OAuth device sign-in (RFC 8628), for Google and Microsoft -----------------
enum class Provider { Google, Microsoft };
struct DeviceCode {
  std::string deviceCode, userCode, verifyUrl;
  int interval = 5, expiresIn = 900;
};
struct Token {
  std::string access, refresh;  // refresh may be empty (keep the old one)
  int expiresIn = 3600;
};
// What to POST (application/x-www-form-urlencoded) for each step. tenant is
// Microsoft's ("common", "consumers", "organizations" or a tenant id).
std::string deviceCodeUrl(Provider p, std::string_view tenant);
std::string deviceCodeBody(Provider p, std::string_view clientId);
std::string tokenUrl(Provider p, std::string_view tenant);
std::string deviceTokenBody(Provider p, std::string_view clientId, std::string_view secret, std::string_view deviceCode);
std::string refreshBody(Provider p, std::string_view clientId, std::string_view secret, std::string_view refresh);
bool parseDeviceCode(std::string_view json, DeviceCode& out, std::string& err);
// pending is set (and false returned) while the user hasn't finished; slowDown
// when the service asks to poll less often.
bool parseToken(std::string_view json, Token& out, bool& pending, bool& slowDown, std::string& err);

// Google does not allow calendar scopes in the device flow, so it uses the
// "Desktop app" code flow with PKCE: the browser ends on http://127.0.0.1/?code=...
// (a page that fails to load) and the user pastes that address back.
inline constexpr const char* kGoogleRedirect = "http://127.0.0.1";
std::string pkceChallenge(std::string_view verifier);  // base64url(SHA-256(verifier))
std::string googleAuthUrl(std::string_view clientId, std::string_view challenge, std::string_view state);
std::string googleCodeBody(std::string_view clientId, std::string_view secret, std::string_view code,
                           std::string_view verifier);
// Pulls code and state out of the pasted address (or a bare code). false and err
// when it holds an error or nothing usable.
bool parseRedirect(std::string_view pasted, std::string& code, std::string& state, std::string& err);

// ---- Compact form the feeds keep (and the widget reads) ------------------------
std::string eventsToJson(const Events& e);
bool eventsFromJson(std::string_view json, Events& out, std::string& err);

// ---- Helpers (exposed for tests) -----------------------------------------------
// Days since 1970-01-01 for a proleptic Gregorian date, and back.
int64_t daysFromCivil(int y, int m, int d);
void civilFromDays(int64_t days, int& y, int& m, int& d);
// Local wall time -> UTC via the process time zone (mktime).
int64_t localToUtc(int y, int mo, int d, int h, int mi, int s);
// "2026-12-05T10:00:00-05:00", "...Z" or "2026-12-05" (local midnight).
bool parseIsoTime(std::string_view s, int64_t& out);
// POSIX TZ rule for an IANA or Windows zone name; "" when unknown.
const char* posixZone(std::string_view name);

}  // namespace philo::cal
