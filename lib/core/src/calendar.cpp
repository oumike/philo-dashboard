// SPDX-License-Identifier: GPL-3.0-or-later
#include "calendar.h"

#include <ArduinoJson.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <map>
#include <set>

#include "feed_data.h"

namespace philo::cal {
namespace {

constexpr int64_t kDay = 86400;

// ---- small text helpers --------------------------------------------------------

bool ieq(std::string_view a, std::string_view b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i)
    if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
  return true;
}

std::vector<std::string_view> split(std::string_view s, char sep) {
  std::vector<std::string_view> out;
  size_t a = 0;
  for (;;) {
    const size_t b = s.find(sep, a);
    out.push_back(s.substr(a, b == std::string_view::npos ? std::string_view::npos : b - a));
    if (b == std::string_view::npos) break;
    a = b + 1;
  }
  return out;
}

bool toInt(std::string_view s, int& out) {
  if (s.empty()) return false;
  bool neg = false;
  size_t i = 0;
  if (s[0] == '+' || s[0] == '-') {
    neg = s[0] == '-';
    i = 1;
  }
  if (i >= s.size()) return false;
  long v = 0;
  for (; i < s.size(); ++i) {
    if (s[i] < '0' || s[i] > '9') return false;
    v = v * 10 + (s[i] - '0');
    if (v > 100000000) return false;
  }
  out = int(neg ? -v : v);
  return true;
}

int digits(std::string_view s, size_t at, size_t n) {
  int v = 0;
  for (size_t i = at; i < at + n; ++i) {
    if (i >= s.size() || s[i] < '0' || s[i] > '9') return -1;
    v = v * 10 + (s[i] - '0');
  }
  return v;
}

// UTF-8 to ASCII for the device fonts: accents dropped, smart quotes and
// dashes made plain, anything else left out. Runs of spaces collapse.
std::string ascii(std::string_view s) {
  static const char* const latin1 =  // U+00C0..U+00FF
      "AAAAAAACEEEEIIII"
      "DNOOOOOxOUUUUYTs"
      "aaaaaaaceeeeiiii"
      "dnooooo/ouuuuyty";
  std::string out;
  out.reserve(s.size());
  auto put = [&](char c) {
    if (c == ' ' && (out.empty() || out.back() == ' ')) return;
    out += c;
  };
  for (size_t i = 0; i < s.size();) {
    const unsigned char c = s[i];
    uint32_t cp;
    int n;
    if (c < 0x80) {
      cp = c;
      n = 1;
    } else if ((c & 0xE0) == 0xC0) {
      cp = c & 0x1F;
      n = 2;
    } else if ((c & 0xF0) == 0xE0) {
      cp = c & 0x0F;
      n = 3;
    } else if ((c & 0xF8) == 0xF0) {
      cp = c & 0x07;
      n = 4;
    } else {
      ++i;
      continue;
    }
    if (i + n > s.size()) break;
    bool bad = false;
    for (int k = 1; k < n; ++k) {
      const unsigned char d = s[i + k];
      if ((d & 0xC0) != 0x80) bad = true;
      cp = cp << 6 | (d & 0x3F);
    }
    i += bad ? 1 : n;
    if (bad) continue;
    if (cp < 0x20 || cp == 0x7F) put(' ');
    else if (cp < 0x80) put(char(cp));
    else if (cp == 0xA0 || cp == 0x2002 || cp == 0x2003 || cp == 0x2009) put(' ');
    else if (cp >= 0xC0 && cp <= 0xFF) put(latin1[cp - 0xC0]);
    else if (cp == 0x2018 || cp == 0x2019 || cp == 0x201B) put('\'');
    else if (cp == 0x201C || cp == 0x201D) put('"');
    else if (cp == 0x2013 || cp == 0x2014 || cp == 0x2212) put('-');
    else if (cp == 0x2026) out += "...";
    else if (cp == 0x2022 || cp == 0xB7) put('*');
    else if (cp == 0x152) out += "OE";
    else if (cp == 0x153) out += "oe";
  }
  while (!out.empty() && out.back() == ' ') out.pop_back();
  return out;
}

// ---- time zones ------------------------------------------------------------------

struct Rule {
  int month = 0, week = 0, wday = 0;  // Mm.w.d; week 5 = last
  int secs = 7200;                    // local time of the change
};
struct Zone {
  int stdOff = 0, dstOff = 0;  // seconds east of UTC
  bool dst = false;
  Rule start, end;  // into DST (in standard time), out of it (in DST time)
};

int weekday(int64_t days) { return int((days % 7 + 11) % 7); }  // 0 = Sunday; 1970-01-01 was a Thursday

int monthLength(int y, int m) {
  static const int n[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  const bool leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
  return m == 2 && leap ? 29 : n[m - 1];
}

// The day (days since epoch) of the week-th wday in month; week 5 or -1 = last.
int64_t nthWeekday(int y, int m, int week, int wday) {
  if (week > 0 && week < 5) {
    const int64_t first = daysFromCivil(y, m, 1);
    return first + (wday - weekday(first) + 7) % 7 + 7 * (week - 1);
  }
  const int64_t last = daysFromCivil(y, m, monthLength(y, m));
  const int back = week < 0 ? -week : 1;
  return last - (weekday(last) - wday + 7) % 7 - 7 * (back - 1);
}

bool parseOffset(std::string_view& s, int& secsWest) {
  size_t i = 0;
  int sign = 1;
  if (i < s.size() && (s[i] == '+' || s[i] == '-')) sign = s[i++] == '-' ? -1 : 1;
  int part[3] = {0, 0, 0}, k = 0;
  bool any = false;
  while (i < s.size() && k < 3) {
    int v = 0;
    bool got = false;
    while (i < s.size() && s[i] >= '0' && s[i] <= '9') {
      v = v * 10 + (s[i++] - '0');
      got = any = true;
    }
    if (!got) break;
    part[k++] = v;
    if (i < s.size() && s[i] == ':') ++i;
    else break;
  }
  if (!any) return false;
  secsWest = sign * (part[0] * 3600 + part[1] * 60 + part[2]);
  s.remove_prefix(i);
  return true;
}

bool skipName(std::string_view& s) {
  if (!s.empty() && s[0] == '<') {
    const size_t e = s.find('>');
    if (e == std::string_view::npos) return false;
    s.remove_prefix(e + 1);
    return true;
  }
  size_t i = 0;
  while (i < s.size() && std::isalpha(static_cast<unsigned char>(s[i]))) ++i;
  if (i < 3) return false;
  s.remove_prefix(i);
  return true;
}

bool parseRule(std::string_view& s, Rule& r) {
  if (s.empty() || s[0] != 'M') return false;  // Jn / n forms: not supported
  s.remove_prefix(1);
  const size_t end = s.find_first_of(",/");
  auto f = split(s.substr(0, end), '.');
  if (f.size() != 3 || !toInt(f[0], r.month) || !toInt(f[1], r.week) || !toInt(f[2], r.wday)) return false;
  s.remove_prefix(end == std::string_view::npos ? s.size() : end);
  r.secs = 7200;
  if (!s.empty() && s[0] == '/') {
    s.remove_prefix(1);
    int west;
    if (!parseOffset(s, west)) return false;
    r.secs = west;  // here a plain local time, may be negative or past 24h
  }
  return r.month >= 1 && r.month <= 12 && r.week >= 1 && r.week <= 5 && r.wday >= 0 && r.wday <= 6;
}

bool parsePosix(std::string_view s, Zone& z) {
  int west;
  if (!skipName(s) || !parseOffset(s, west)) return false;
  z = {};
  z.stdOff = -west;
  if (s.empty()) return true;
  if (!skipName(s)) return false;
  z.dstOff = z.stdOff + 3600;
  if (!s.empty() && s[0] != ',') {
    if (!parseOffset(s, west)) return false;
    z.dstOff = -west;
  }
  if (s.empty() || s[0] != ',') return true;  // no rule given: treat as standard
  s.remove_prefix(1);
  if (!parseRule(s, z.start) || s.empty() || s[0] != ',') return true;
  s.remove_prefix(1);
  if (!parseRule(s, z.end)) return true;
  z.dst = true;
  return true;
}

int64_t ruleWall(int y, const Rule& r) { return nthWeekday(y, r.month, r.week, r.wday) * kDay + r.secs; }

// Local wall seconds (days since epoch * 86400 + time of day) to UTC.
int64_t zoneToUtc(const Zone& z, int64_t wall) {
  if (!z.dst) return wall - z.stdOff;
  int y, m, d;
  civilFromDays(wall >= 0 ? wall / kDay : (wall - kDay + 1) / kDay, y, m, d);
  const int64_t s = ruleWall(y, z.start), e = ruleWall(y, z.end);
  const bool inDst = s < e ? (wall >= s && wall < e) : (wall >= s || wall < e);
  return wall - (inDst ? z.dstOff : z.stdOff);
}

struct ZoneRow {
  const char *name, *posix;
};
const ZoneRow kZones[] = {
#include "tz_table.inc"
};

// ---- iCalendar lines ---------------------------------------------------------------

struct Prop {
  std::string name;  // upper case
  std::vector<std::pair<std::string, std::string>> params;  // names upper case
  std::string value;
  const std::string* param(const char* n) const {
    for (auto& p : params)
      if (p.first == n) return &p.second;
    return nullptr;
  }
};

// Next unfolded content line; false at the end.
bool nextLine(std::string_view ics, size_t& pos, std::string& line) {
  line.clear();
  while (pos < ics.size()) {
    size_t e = ics.find('\n', pos);
    if (e == std::string_view::npos) e = ics.size();
    std::string_view l = ics.substr(pos, e - pos);
    if (!l.empty() && l.back() == '\r') l.remove_suffix(1);
    pos = e + 1;
    if (!l.empty() && (l[0] == ' ' || l[0] == '\t')) {
      line.append(l.substr(1));
    } else {
      line.assign(l);
    }
    // Folded continuation lines follow; take them too.
    while (pos < ics.size() && (ics[pos] == ' ' || ics[pos] == '\t')) {
      size_t f = ics.find('\n', pos);
      if (f == std::string_view::npos) f = ics.size();
      std::string_view c = ics.substr(pos + 1, f - pos - 1);
      if (!c.empty() && c.back() == '\r') c.remove_suffix(1);
      line.append(c);
      pos = f + 1;
    }
    if (!line.empty()) return true;
  }
  return false;
}

bool parseProp(const std::string& line, Prop& p) {
  p.params.clear();
  size_t i = 0;
  while (i < line.size() && line[i] != ';' && line[i] != ':') ++i;
  if (i >= line.size()) return false;
  p.name.assign(line, 0, i);
  for (char& c : p.name) c = char(std::toupper(static_cast<unsigned char>(c)));
  while (i < line.size() && line[i] == ';') {
    ++i;
    size_t eq = line.find('=', i);
    if (eq == std::string::npos) return false;
    std::string key = line.substr(i, eq - i);
    for (char& c : key) c = char(std::toupper(static_cast<unsigned char>(c)));
    i = eq + 1;
    std::string val;
    if (i < line.size() && line[i] == '"') {
      const size_t q = line.find('"', i + 1);
      if (q == std::string::npos) return false;
      val = line.substr(i + 1, q - i - 1);
      i = q + 1;
    } else {
      const size_t e = line.find_first_of(";:", i);
      val = line.substr(i, e == std::string::npos ? std::string::npos : e - i);
      i = e == std::string::npos ? line.size() : e;
    }
    p.params.emplace_back(std::move(key), std::move(val));
  }
  if (i >= line.size() || line[i] != ':') return false;
  p.value = line.substr(i + 1);
  return true;
}

std::string unescape(std::string_view v) {
  std::string out;
  for (size_t i = 0; i < v.size(); ++i) {
    if (v[i] == '\\' && i + 1 < v.size()) {
      const char n = v[++i];
      out += n == 'n' || n == 'N' ? ' ' : n;
    } else {
      out += v[i];
    }
  }
  return ascii(out);
}

// ---- iCalendar times ----------------------------------------------------------------

enum class Kind { Utc, Local, Zoned };
struct Time {
  int64_t wall = 0;  // local wall seconds in its zone
  bool date = false;
  Kind kind = Kind::Local;
  const Zone* zone = nullptr;
};

struct Zones {
  std::map<std::string, Zone> byId;  // VTIMEZONE and looked-up names
  const Zone* find(const std::string& tzid) {
    auto it = byId.find(tzid);
    if (it != byId.end()) return &it->second;
    // "/mozilla.org/.../America/New_York" and similar: try each suffix.
    for (size_t at = 0; at != std::string::npos; at = tzid.find('/', at + 1)) {
      const char* p = posixZone(std::string_view(tzid).substr(at == 0 ? 0 : at + 1));
      Zone z;
      if (*p && parsePosix(p, z)) return &(byId[tzid] = z);
      if (at == std::string::npos) break;
    }
    return nullptr;
  }
};

bool parseTimeValue(std::string_view v, bool dateOnly, Time& t) {
  const int y = digits(v, 0, 4), mo = digits(v, 4, 2), d = digits(v, 6, 2);
  if (y < 1600 || mo < 1 || mo > 12 || d < 1 || d > 31) return false;
  t.wall = daysFromCivil(y, mo, d) * kDay;
  t.date = dateOnly || v.size() == 8;
  if (t.date) return true;
  if (v.size() < 15 || v[8] != 'T') return false;
  const int h = digits(v, 9, 2), mi = digits(v, 11, 2), s = digits(v, 13, 2);
  if (h < 0 || mi < 0 || s < 0) return false;
  t.wall += h * 3600 + mi * 60 + std::min(s, 59);
  if (v.size() > 15 && (v[15] == 'Z' || v[15] == 'z')) t.kind = Kind::Utc;
  return true;
}

bool parseTime(const Prop& p, Zones& zones, Time& t) {
  t = {};
  const std::string* value = p.param("VALUE");
  if (!parseTimeValue(p.value, value && ieq(*value, "DATE"), t)) return false;
  if (t.kind == Kind::Utc || t.date) return true;
  if (const std::string* tzid = p.param("TZID")) {
    if (const Zone* z = zones.find(*tzid)) {
      t.kind = Kind::Zoned;
      t.zone = z;
    }
  }
  return true;
}

int64_t wallToUtc(int64_t wall, Kind kind, const Zone* zone) {
  switch (kind) {
    case Kind::Utc: return wall;
    case Kind::Zoned: return zoneToUtc(*zone, wall);
    default: break;
  }
  int y, m, d;
  const int64_t days = wall >= 0 ? wall / kDay : (wall - kDay + 1) / kDay;
  civilFromDays(days, y, m, d);
  const int64_t rest = wall - days * kDay;
  return localToUtc(y, m, d, int(rest / 3600), int(rest / 60 % 60), int(rest % 60));
}
int64_t toUtc(const Time& t) { return wallToUtc(t.wall, t.date ? Kind::Local : t.kind, t.zone); }

// "P1DT2H", "-PT15M", "P2W"
bool parseDuration(std::string_view s, int64_t& out) {
  int sign = 1;
  if (!s.empty() && (s[0] == '+' || s[0] == '-')) {
    sign = s[0] == '-' ? -1 : 1;
    s.remove_prefix(1);
  }
  if (s.empty() || s[0] != 'P') return false;
  int64_t total = 0, n = 0;
  bool time = false, any = false;
  for (size_t i = 1; i < s.size(); ++i) {
    const char c = s[i];
    if (c >= '0' && c <= '9') {
      n = n * 10 + (c - '0');
      continue;
    }
    switch (c) {
      case 'T': time = true; continue;
      case 'W': total += n * 7 * kDay; break;
      case 'D': total += n * kDay; break;
      case 'H': total += n * 3600; break;
      case 'M': total += time ? n * 60 : 0; break;
      case 'S': total += n; break;
      default: return false;
    }
    n = 0;
    any = true;
  }
  out = sign * total;
  return any;
}

// ---- VTIMEZONE ---------------------------------------------------------------

struct TzPart {
  bool daylight = false;
  int64_t since = 0;  // DTSTART wall
  int to = 0;         // TZOFFSETTO, seconds east
  Rule rule;
  bool hasRule = false;
  std::string rrule;
};

bool parseUtcOffset(std::string_view v, int& east) {
  // +HHMM[SS]
  if (v.size() < 5 || (v[0] != '+' && v[0] != '-')) return false;
  const int h = digits(v, 1, 2), m = digits(v, 3, 2), s = v.size() >= 7 ? digits(v, 5, 2) : 0;
  if (h < 0 || m < 0 || s < 0) return false;
  east = (v[0] == '-' ? -1 : 1) * (h * 3600 + m * 60 + s);
  return true;
}

void tzRule(std::string_view rrule, TzPart& p) {
  int month = 0, week = 0, wday = -1, minDay = 0, maxDay = 0;
  static const char* const days[] = {"SU", "MO", "TU", "WE", "TH", "FR", "SA"};
  for (auto kv : split(rrule, ';')) {
    const size_t eq = kv.find('=');
    if (eq == std::string_view::npos) continue;
    const auto k = kv.substr(0, eq), v = kv.substr(eq + 1);
    if (k == "BYMONTH") toInt(v, month);
    else if (k == "BYDAY") {
      std::string_view d = v.substr(0, v.find(','));
      if (d.size() < 2) continue;
      const auto name = d.substr(d.size() - 2);
      for (int i = 0; i < 7; ++i)
        if (name == days[i]) wday = i;
      if (d.size() > 2) toInt(d.substr(0, d.size() - 2), week);
    } else if (k == "BYMONTHDAY") {
      for (auto x : split(v, ',')) {
        int n;
        if (!toInt(x, n)) continue;
        if (!minDay || n < minDay) minDay = n;
        if (n > maxDay) maxDay = n;
      }
    }
  }
  if (!week && minDay > 0) week = minDay >= 22 && maxDay >= 28 ? 5 : (minDay - 1) / 7 + 1;
  if (week < 0) week = 5;
  if (month < 1 || month > 12 || week < 1 || week > 5 || wday < 0) return;
  p.rule.month = month;
  p.rule.week = week;
  p.rule.wday = wday;
  p.rule.secs = int(((p.since % kDay) + kDay) % kDay);
  p.hasRule = true;
}

Zone zoneFrom(const std::vector<TzPart>& parts, const std::string& tzid) {
  const TzPart *st = nullptr, *dl = nullptr;
  for (const TzPart& p : parts) {
    const TzPart*& slot = p.daylight ? dl : st;
    if (!slot || p.since >= slot->since) slot = &p;
  }
  Zone z;
  if (st && dl && st->hasRule && dl->hasRule) {
    z.stdOff = st->to;
    z.dstOff = dl->to;
    z.dst = true;
    z.start = dl->rule;
    z.end = st->rule;
    return z;
  }
  // One-off changes only: the named zone's rule if known, else its latest offset.
  const char* p = posixZone(tzid);
  if (*p && parsePosix(p, z)) return z;
  const TzPart* last = st;
  if (dl && (!last || dl->since > last->since)) last = dl;
  z.stdOff = last ? last->to : 0;
  return z;
}

// ---- recurrence --------------------------------------------------------------------

struct ByDay {
  int n = 0, wday = 0;  // n: 0 every, +k k-th, -k k-th from last
};
struct RRule {
  enum Freq { None, Daily, Weekly, Monthly, Yearly } freq = None;
  int interval = 1, count = 0;
  bool hasUntil = false;
  Time until;
  std::vector<ByDay> byDay;
  std::vector<int> byMonthDay, byMonth, bySetPos;
  int wkst = 1;  // Monday
};

bool parseRRule(std::string_view s, Zones& zones, RRule& r) {
  static const char* const days[] = {"SU", "MO", "TU", "WE", "TH", "FR", "SA"};
  auto dayOf = [&](std::string_view d) {
    for (int i = 0; i < 7; ++i)
      if (d == days[i]) return i;
    return -1;
  };
  for (auto kv : split(s, ';')) {
    const size_t eq = kv.find('=');
    if (eq == std::string_view::npos) continue;
    const auto k = kv.substr(0, eq), v = kv.substr(eq + 1);
    if (k == "FREQ") {
      r.freq = v == "DAILY" ? RRule::Daily : v == "WEEKLY" ? RRule::Weekly : v == "MONTHLY" ? RRule::Monthly
               : v == "YEARLY" ? RRule::Yearly : RRule::None;
    } else if (k == "INTERVAL") {
      if (!toInt(v, r.interval) || r.interval < 1) r.interval = 1;
    } else if (k == "COUNT") {
      if (!toInt(v, r.count) || r.count < 0) r.count = 0;
    } else if (k == "UNTIL") {
      Prop p;
      p.value.assign(v);
      r.hasUntil = parseTime(p, zones, r.until);
    } else if (k == "BYDAY") {
      for (auto d : split(v, ',')) {
        if (d.size() < 2) continue;
        ByDay b;
        b.wday = dayOf(d.substr(d.size() - 2));
        if (b.wday < 0) continue;
        if (d.size() > 2 && !toInt(d.substr(0, d.size() - 2), b.n)) continue;
        r.byDay.push_back(b);
      }
    } else if (k == "BYMONTHDAY" || k == "BYMONTH" || k == "BYSETPOS") {
      auto& list = k == "BYMONTHDAY" ? r.byMonthDay : k == "BYMONTH" ? r.byMonth : r.bySetPos;
      for (auto x : split(v, ',')) {
        int n;
        if (toInt(x, n) && n != 0) list.push_back(n);
      }
    } else if (k == "WKST") {
      const int d = dayOf(v);
      if (d >= 0) r.wkst = d;
    } else if (k == "BYWEEKNO" || k == "BYYEARDAY") {
      return false;  // not supported: show the first occurrence only
    }
  }
  return r.freq != RRule::None;
}

bool has(const std::vector<int>& v, int x) { return std::find(v.begin(), v.end(), x) != v.end(); }

// Days in month (y, m) that the rule picks, ascending.
std::vector<int64_t> monthDays(const RRule& r, int y, int m, int startDay, bool weekdaysAnywhere) {
  std::vector<int64_t> out;
  const int len = monthLength(y, m);
  const int64_t first = daysFromCivil(y, m, 1);
  if (!r.byMonthDay.empty()) {
    for (int md : r.byMonthDay) {
      const int d = md > 0 ? md : len + 1 + md;
      if (d < 1 || d > len) continue;
      const int64_t day = first + d - 1;
      if (!r.byDay.empty()) {
        bool ok = false;
        for (const ByDay& b : r.byDay) ok |= b.wday == weekday(day);
        if (!ok) continue;
      }
      out.push_back(day);
    }
  } else if (!r.byDay.empty()) {
    for (const ByDay& b : r.byDay) {
      if (b.n == 0 || weekdaysAnywhere) {
        for (int64_t day = first + (b.wday - weekday(first) + 7) % 7; day < first + len; day += 7) out.push_back(day);
      } else if (b.n > 0 && b.n <= 5) {
        const int64_t day = nthWeekday(y, m, b.n, b.wday);
        if (day < first + len) out.push_back(day);
      } else if (b.n < 0 && b.n >= -5) {
        const int64_t day = nthWeekday(y, m, b.n, b.wday);
        if (day >= first) out.push_back(day);
      }
    }
  } else if (startDay <= len) {
    out.push_back(first + startDay - 1);
  }
  std::sort(out.begin(), out.end());
  out.erase(std::unique(out.begin(), out.end()), out.end());
  return out;
}

std::vector<int64_t> applySetPos(const RRule& r, std::vector<int64_t> days) {
  if (r.bySetPos.empty() || days.empty()) return days;
  std::vector<int64_t> out;
  const int n = int(days.size());
  for (int p : r.bySetPos) {
    const int i = p > 0 ? p - 1 : n + p;
    if (i >= 0 && i < n) out.push_back(days[i]);
  }
  std::sort(out.begin(), out.end());
  out.erase(std::unique(out.begin(), out.end()), out.end());
  return out;
}

// ---- events --------------------------------------------------------------------------

struct Raw {
  std::string uid, title, location;
  Time start;
  bool hasStart = false, hasEnd = false, hasDuration = false, cancelled = false;
  Time end;
  int64_t duration = 0;
  std::string rrule;
  std::vector<Prop> exdates, rdates;
  bool hasRecurrenceId = false;
  Prop recurrenceId;
};

void finishEvent(Raw& r, Zones& zones, int64_t from, int64_t to, std::set<std::pair<std::string, int64_t>>& overridden,
                 Events& out) {
  if (!r.hasStart) return;
  const Time& s = r.start;
  int64_t len;
  if (r.hasEnd) len = r.end.wall - s.wall;
  else if (r.hasDuration) len = r.duration;
  else len = s.date ? kDay : 0;
  if (len < 0) len = 0;
  const auto emit = [&](int64_t wall) {
    Event e;
    e.allDay = s.date;
    e.start = wallToUtc(wall, s.date ? Kind::Local : s.kind, s.zone);
    if (r.hasEnd && !s.date && r.end.kind != s.kind) {
      e.end = e.start + (toUtc(r.end) - toUtc(s));  // end in another zone
    } else {
      e.end = wallToUtc(wall + len, s.date ? Kind::Local : s.kind, s.zone);
    }
    if (e.end < e.start) e.end = e.start;
    if (e.start >= to || (e.end <= from && !(e.end == e.start && e.start >= from))) return false;
    e.title = r.title.empty() ? "(No title)" : r.title;
    e.location = r.location;
    out.push_back(std::move(e));
    return true;
  };
  if (r.hasRecurrenceId) {
    if (!r.cancelled) emit(s.wall);
    return;
  }
  if (r.cancelled) return;

  std::set<int64_t> skip;
  for (const Prop& p : r.exdates)
    for (auto v : split(p.value, ',')) {
      Prop one = p;
      one.value.assign(v);
      Time t;
      if (parseTime(one, zones, t)) skip.insert(t.date && !s.date ? t.wall : toUtc(t));
    }
  const auto skipped = [&](int64_t wall) {
    const int64_t utc = wallToUtc(wall, s.date ? Kind::Local : s.kind, s.zone);
    if (skip.count(utc) || skip.count(wall - wall % kDay)) return true;
    return !r.uid.empty() && overridden.count({r.uid, utc}) > 0;
  };

  RRule rule;
  const bool recurs = !r.rrule.empty() && parseRRule(r.rrule, zones, rule);
  if (!recurs) {
    if (!skipped(s.wall)) emit(s.wall);
  } else {
    int y0, m0, d0;
    const int64_t startDay = s.wall >= 0 ? s.wall / kDay : (s.wall - kDay + 1) / kDay;
    const int64_t tod = s.wall - startDay * kDay;
    civilFromDays(startDay, y0, m0, d0);
    int64_t untilUtc = INT64_MAX, untilWall = INT64_MAX;
    if (rule.hasUntil) {
      if (rule.until.date) untilWall = rule.until.wall + kDay - 1;
      else if (rule.until.kind == Kind::Utc) untilUtc = rule.until.wall;
      else untilWall = rule.until.wall;
    }
    // Without COUNT, whole periods before the window can be skipped.
    int64_t p = 0;
    const int64_t fromDay = (from - len) / kDay - 2;
    if (!rule.count && fromDay > startDay) {
      const int64_t gap = fromDay - startDay;
      switch (rule.freq) {
        case RRule::Daily: p = gap / rule.interval; break;
        case RRule::Weekly: p = gap / (7 * rule.interval); break;
        case RRule::Monthly: p = gap / 31 / rule.interval; break;
        case RRule::Yearly: p = gap / 366 / rule.interval; break;
        default: break;
      }
      p = std::max<int64_t>(0, p - 1);
    }
    int count = 0, steps = 0;
    const int64_t weekStart = startDay - (weekday(startDay) - rule.wkst + 7) % 7;
    for (bool done = false; !done && steps < 20000; ++p, ++steps) {
      std::vector<int64_t> days;
      switch (rule.freq) {
        case RRule::Daily: {
          const int64_t day = startDay + p * rule.interval;
          int y, m, d;
          civilFromDays(day, y, m, d);
          bool ok = rule.byMonth.empty() || has(rule.byMonth, m);
          if (ok && !rule.byMonthDay.empty()) ok = has(rule.byMonthDay, d) || has(rule.byMonthDay, d - monthLength(y, m) - 1);
          if (ok && !rule.byDay.empty()) {
            bool any = false;
            for (auto& b : rule.byDay) any |= b.wday == weekday(day);
            ok = any;
          }
          if (ok) days.push_back(day);
          break;
        }
        case RRule::Weekly: {
          const int64_t ws = weekStart + p * 7 * rule.interval;
          for (int i = 0; i < 7; ++i) {
            const int64_t day = ws + i;
            bool ok = rule.byDay.empty() ? weekday(day) == weekday(startDay) : false;
            for (auto& b : rule.byDay) ok |= b.wday == weekday(day);
            int y, m, d;
            civilFromDays(day, y, m, d);
            if (ok && (rule.byMonth.empty() || has(rule.byMonth, m))) days.push_back(day);
          }
          days = applySetPos(rule, days);
          break;
        }
        case RRule::Monthly: {
          const int64_t mi = int64_t(m0 - 1) + p * rule.interval;
          const int y = int(y0 + mi / 12), m = int(mi % 12) + 1;
          if (rule.byMonth.empty() || has(rule.byMonth, m)) days = applySetPos(rule, monthDays(rule, y, m, d0, false));
          break;
        }
        case RRule::Yearly: {
          const int y = int(y0 + p * rule.interval);
          std::vector<int> months = rule.byMonth;
          if (months.empty()) {
            if (!rule.byMonthDay.empty() || !rule.byDay.empty())
              for (int m = 1; m <= 12; ++m) months.push_back(m);
            else
              months.push_back(m0);
          }
          std::sort(months.begin(), months.end());
          // BYDAY with an ordinal but no BYMONTH counts through the year.
          const bool yearOrdinal = rule.byMonth.empty() && rule.byMonthDay.empty() && !rule.byDay.empty();
          if (yearOrdinal) {
            std::vector<int64_t> all;
            for (int m = 1; m <= 12; ++m) {
              auto md = monthDays(rule, y, m, d0, true);
              all.insert(all.end(), md.begin(), md.end());
            }
            for (const ByDay& b : rule.byDay) {
              std::vector<int64_t> mine;
              for (int64_t d : all)
                if (weekday(d) == b.wday) mine.push_back(d);
              if (b.n == 0) days.insert(days.end(), mine.begin(), mine.end());
              else if (b.n > 0 && size_t(b.n) <= mine.size()) days.push_back(mine[b.n - 1]);
              else if (b.n < 0 && size_t(-b.n) <= mine.size()) days.push_back(mine[mine.size() + b.n]);
            }
            std::sort(days.begin(), days.end());
            days.erase(std::unique(days.begin(), days.end()), days.end());
          } else {
            for (int m : months) {
              if (m < 1 || m > 12) continue;
              const bool dayDefault = rule.byMonthDay.empty() && rule.byDay.empty();
              if (dayDefault && m == 2 && d0 == 29 && monthLength(y, 2) == 28) continue;
              auto md = monthDays(rule, y, m, d0, false);
              days.insert(days.end(), md.begin(), md.end());
            }
          }
          days = applySetPos(rule, days);
          break;
        }
        default: done = true; break;
      }
      for (int64_t day : days) {
        if (day < startDay) continue;
        const int64_t wall = day * kDay + tod;
        if (wall < s.wall) continue;
        const int64_t utc = wallToUtc(wall, s.date ? Kind::Local : s.kind, s.zone);
        if (wall > untilWall || utc > untilUtc) {
          done = true;
          break;
        }
        if (rule.count && count >= rule.count) {
          done = true;
          break;
        }
        ++count;
        if (utc >= to) {
          done = true;
          break;
        }
        if (!skipped(wall)) emit(wall);
      }
      // Stop once a whole period starts past the window.
      int64_t periodDay = 0;
      switch (rule.freq) {
        case RRule::Daily: periodDay = startDay + p * rule.interval; break;
        case RRule::Weekly: periodDay = weekStart + p * 7 * rule.interval; break;
        case RRule::Monthly: {
          const int64_t mi = int64_t(m0 - 1) + p * rule.interval;
          periodDay = daysFromCivil(int(y0 + mi / 12), int(mi % 12) + 1, 1);
          break;
        }
        case RRule::Yearly: periodDay = daysFromCivil(int(y0 + p * rule.interval), 1, 1); break;
        default: break;
      }
      if (periodDay * kDay > to + 2 * kDay) done = true;
    }
  }
  for (const Prop& p : r.rdates) {
    const std::string* v = p.param("VALUE");
    if (v && ieq(*v, "PERIOD")) continue;
    for (auto x : split(p.value, ',')) {
      Prop one = p;
      one.value.assign(x);
      Time t;
      if (parseTime(one, zones, t) && !skipped(t.wall)) {
        Raw single = r;
        single.start = t;
        single.rrule.clear();
        single.rdates.clear();
        single.hasEnd = false;
        single.hasDuration = true;
        single.duration = len;
        finishEvent(single, zones, from, to, overridden, out);
      }
    }
  }
}

void sortAndCap(Events& out, size_t max) {
  std::stable_sort(out.begin(), out.end(), [](const Event& a, const Event& b) {
    if (a.start != b.start) return a.start < b.start;
    return a.allDay && !b.allDay;
  });
  if (out.size() > max) out.resize(max);
}

// ---- XML (just enough for CalDAV multistatus) -----------------------------------

std::string xmlText(std::string_view s) {
  std::string out;
  for (size_t i = 0; i < s.size(); ++i) {
    if (s.compare(i, 9, "<![CDATA[") == 0) {
      const size_t e = s.find("]]>", i + 9);
      out.append(s.substr(i + 9, e == std::string_view::npos ? std::string_view::npos : e - i - 9));
      if (e == std::string_view::npos) break;
      i = e + 2;
      continue;
    }
    if (s[i] != '&') {
      out += s[i];
      continue;
    }
    const size_t semi = s.find(';', i);
    if (semi == std::string_view::npos || semi - i > 10) {
      out += '&';
      continue;
    }
    const auto ent = s.substr(i + 1, semi - i - 1);
    uint32_t cp = 0;
    if (ent == "lt") cp = '<';
    else if (ent == "gt") cp = '>';
    else if (ent == "amp") cp = '&';
    else if (ent == "quot") cp = '"';
    else if (ent == "apos") cp = '\'';
    else if (!ent.empty() && ent[0] == '#')
      cp = uint32_t(ent.size() > 1 && (ent[1] == 'x' || ent[1] == 'X') ? strtoul(std::string(ent.substr(2)).c_str(), nullptr, 16)
                                                                       : strtoul(std::string(ent.substr(1)).c_str(), nullptr, 10));
    if (!cp) {
      out += '&';
      continue;
    }
    if (cp < 0x80) out += char(cp);
    else if (cp < 0x800) {
      out += char(0xC0 | cp >> 6);
      out += char(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
      out += char(0xE0 | cp >> 12);
      out += char(0x80 | (cp >> 6 & 0x3F));
      out += char(0x80 | (cp & 0x3F));
    }
    i = semi;
  }
  return out;
}

// The next element named `local` (any namespace prefix) at or after pos:
// its inner text, with pos moved past it. Self-closing ones give "".
bool xmlElement(std::string_view xml, std::string_view local, size_t& pos, std::string_view& inner) {
  while ((pos = xml.find('<', pos)) != std::string_view::npos) {
    size_t i = pos + 1;
    if (i < xml.size() && (xml[i] == '/' || xml[i] == '?' || xml[i] == '!')) {
      pos = i;
      continue;
    }
    size_t nameEnd = i;
    while (nameEnd < xml.size() && !std::isspace(static_cast<unsigned char>(xml[nameEnd])) && xml[nameEnd] != '>' &&
           xml[nameEnd] != '/')
      ++nameEnd;
    const std::string_view qname = xml.substr(i, nameEnd - i);
    const size_t colon = qname.find(':');
    const std::string_view name = colon == std::string_view::npos ? qname : qname.substr(colon + 1);
    const size_t tagEnd = xml.find('>', nameEnd);
    if (tagEnd == std::string_view::npos) return false;
    if (name != local) {
      pos = tagEnd;
      continue;
    }
    if (xml[tagEnd - 1] == '/') {
      inner = {};
      pos = tagEnd + 1;
      return true;
    }
    const std::string close = "</" + std::string(qname) + ">";
    // Nested elements of the same name don't occur in what we read.
    size_t end = xml.find(close, tagEnd + 1);
    if (end == std::string_view::npos) {
      // Some servers close with a different prefix; settle for any </...name>.
      end = tagEnd + 1;
      for (;;) {
        end = xml.find("</", end);
        if (end == std::string_view::npos) return false;
        const size_t gt = xml.find('>', end);
        if (gt == std::string_view::npos) return false;
        std::string_view cq = xml.substr(end + 2, gt - end - 2);
        const size_t cc = cq.find(':');
        if ((cc == std::string_view::npos ? cq : cq.substr(cc + 1)) == local) break;
        end = gt;
      }
      inner = xml.substr(tagEnd + 1, end - tagEnd - 1);
      pos = xml.find('>', end) + 1;
      return true;
    }
    inner = xml.substr(tagEnd + 1, end - tagEnd - 1);
    pos = end + close.size();
    return true;
  }
  return false;
}

bool xmlFind(std::string_view xml, std::string_view local, std::string_view& inner) {
  size_t pos = 0;
  return xmlElement(xml, local, pos, inner);
}

std::string trim(std::string_view s) {
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
  return std::string(s);
}

std::string isoUtc(int64_t t) {
  int y, m, d;
  const int64_t days = t >= 0 ? t / kDay : (t - kDay + 1) / kDay;
  civilFromDays(days, y, m, d);
  const int64_t rest = t - days * kDay;
  char b[32];
  snprintf(b, sizeof b, "%04d-%02d-%02dT%02d:%02d:%02dZ", y, m, d, int(rest / 3600), int(rest / 60 % 60), int(rest % 60));
  return b;
}

std::string davUtc(int64_t t) {
  std::string s = isoUtc(t);
  s.erase(std::remove(s.begin(), s.end(), '-'), s.end());
  s.erase(std::remove(s.begin(), s.end(), ':'), s.end());
  return s;
}

bool jsonError(const JsonDocument& d, std::string& err) {
  JsonVariantConst e = d["error"];
  if (e.isNull()) return false;
  if (e.is<const char*>()) {
    err = d["error_description"] | e.as<const char*>();
  } else {
    err = e["message"] | "The service said no";
  }
  err = ascii(err);
  return true;
}

}  // namespace

// ---- public ------------------------------------------------------------------------

int64_t daysFromCivil(int y, int m, int d) {
  y -= m <= 2;
  const int64_t era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = unsigned(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + int64_t(doe) - 719468;
}

void civilFromDays(int64_t z, int& y, int& m, int& d) {
  z += 719468;
  const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
  const unsigned doe = unsigned(z - era * 146097);
  const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const unsigned mp = (5 * doy + 2) / 153;
  d = int(doy - (153 * mp + 2) / 5 + 1);
  m = int(mp < 10 ? mp + 3 : mp - 9);
  y = int(int64_t(yoe) + era * 400 + (m <= 2));
}

int64_t localToUtc(int y, int mo, int d, int h, int mi, int s) {
  struct tm t = {};
  t.tm_year = y - 1900;
  t.tm_mon = mo - 1;
  t.tm_mday = d;
  t.tm_hour = h;
  t.tm_min = mi;
  t.tm_sec = s;
  t.tm_isdst = -1;
  return int64_t(mktime(&t));
}

bool parseIsoTime(std::string_view s, int64_t& out) {
  const int y = digits(s, 0, 4), mo = digits(s, 5, 2), d = digits(s, 8, 2);
  if (y < 1600 || mo < 1 || mo > 12 || d < 1 || d > 31 || s.size() < 10 || s[4] != '-' || s[7] != '-') return false;
  if (s.size() == 10) {
    out = localToUtc(y, mo, d, 0, 0, 0);
    return true;
  }
  if (s.size() < 19 || (s[10] != 'T' && s[10] != ' ')) return false;
  const int h = digits(s, 11, 2), mi = digits(s, 14, 2), sec = digits(s, 17, 2);
  if (h < 0 || mi < 0 || sec < 0) return false;
  size_t i = 19;
  if (i < s.size() && s[i] == '.')
    for (++i; i < s.size() && s[i] >= '0' && s[i] <= '9';) ++i;
  const int64_t wall = daysFromCivil(y, mo, d) * kDay + h * 3600 + mi * 60 + sec;
  if (i >= s.size() || s[i] == 'Z' || s[i] == 'z') {
    out = wall;  // no zone: UTC (what Graph sends when asked for UTC)
    return true;
  }
  if (s[i] != '+' && s[i] != '-') return false;
  const int oh = digits(s, i + 1, 2), om = digits(s, i + 4, 2);
  if (oh < 0 || om < 0) return false;
  out = wall - (s[i] == '-' ? -1 : 1) * (oh * 3600 + om * 60);
  return true;
}

const char* posixZone(std::string_view name) {
  const ZoneRow* b = std::begin(kZones);
  const ZoneRow* e = std::end(kZones);
  const ZoneRow* it = std::lower_bound(b, e, name, [](const ZoneRow& r, std::string_view n) { return n.compare(r.name) > 0; });
  return it != e && name == it->name ? it->posix : "";
}

std::string icsUrl(std::string_view link) {
  std::string s = trim(link);
  if (s.compare(0, 9, "webcal://") == 0 || s.compare(0, 9, "WEBCAL://") == 0) s = "https://" + s.substr(9);
  if (s.compare(0, 10, "webcals://") == 0) s = "https://" + s.substr(10);
  return s;
}

bool parseIcs(std::string_view ics, int64_t from, int64_t to, size_t max, Events& out, std::string& err) {
  out.clear();
  if (ics.find("BEGIN:VCALENDAR") == std::string_view::npos) {
    err = ics.find("<html") != std::string_view::npos || ics.find("<HTML") != std::string_view::npos
              ? "That link gives a web page, not a calendar"
              : "Not an iCal calendar";
    return false;
  }
  Zones zones;
  // Pass 1: time zones, and which instances are overridden.
  {
    size_t pos = 0;
    std::string line, tzid;
    Prop p;
    std::vector<TzPart> parts;
    TzPart part;
    bool inTz = false, inPart = false;
    while (nextLine(ics, pos, line)) {
      if (!parseProp(line, p)) continue;
      if (p.name == "BEGIN") {
        if (p.value == "VTIMEZONE") {
          inTz = true;
          tzid.clear();
          parts.clear();
        } else if (inTz && (p.value == "STANDARD" || p.value == "DAYLIGHT")) {
          inPart = true;
          part = {};
          part.daylight = p.value == "DAYLIGHT";
        }
      } else if (p.name == "END") {
        if (inPart && (p.value == "STANDARD" || p.value == "DAYLIGHT")) {
          inPart = false;
          if (!part.rrule.empty()) tzRule(part.rrule, part);
          parts.push_back(part);
        } else if (inTz && p.value == "VTIMEZONE") {
          inTz = false;
          if (!tzid.empty()) zones.byId[tzid] = zoneFrom(parts, tzid);
        }
      } else if (inTz && !inPart && p.name == "TZID") {
        tzid = p.value;
      } else if (inPart) {
        if (p.name == "DTSTART") {
          Time t;
          if (parseTimeValue(p.value, false, t)) part.since = t.wall;
        } else if (p.name == "TZOFFSETTO") {
          parseUtcOffset(p.value, part.to);
        } else if (p.name == "RRULE") {
          part.rrule = p.value;
        }
      }
    }
  }

  std::set<std::pair<std::string, int64_t>> overridden;
  {
    size_t pos = 0;
    std::string line, uid;
    Prop p;
    bool inEvent = false;
    Time rid;
    bool hasRid = false;
    while (nextLine(ics, pos, line)) {
      if (!parseProp(line, p)) continue;
      if (p.name == "BEGIN") {
        if (p.value == "VEVENT") {
          inEvent = true;
          uid.clear();
          hasRid = false;
        }
      } else if (p.name == "END") {
        if (inEvent && p.value == "VEVENT") {
          inEvent = false;
          if (hasRid && !uid.empty()) overridden.insert({uid, toUtc(rid)});
        }
      } else if (inEvent && p.name == "UID") {
        uid = p.value;
      } else if (inEvent && p.name == "RECURRENCE-ID") {
        hasRid = parseTime(p, zones, rid);
      }
    }
  }

  size_t pos = 0;
  std::string line;
  Prop p;
  Raw r;
  int nested = 0;
  bool inEvent = false;
  while (nextLine(ics, pos, line)) {
    if (!parseProp(line, p)) continue;
    if (p.name == "BEGIN") {
      if (p.value == "VEVENT" && !inEvent) {
        inEvent = true;
        nested = 0;
        r = {};
      } else if (inEvent) {
        ++nested;  // VALARM and the like
      }
      continue;
    }
    if (p.name == "END") {
      if (inEvent && nested > 0) --nested;
      else if (inEvent && p.value == "VEVENT") {
        inEvent = false;
        finishEvent(r, zones, from, to, overridden, out);
        // Keep memory bounded on huge calendars: drop the latest past the cap.
        if (out.size() > max * 4 + 64) {
          sortAndCap(out, max);
        }
      }
      continue;
    }
    if (!inEvent || nested > 0) continue;
    if (p.name == "UID") r.uid = p.value;
    else if (p.name == "SUMMARY") r.title = unescape(p.value);
    else if (p.name == "LOCATION") r.location = unescape(p.value);
    else if (p.name == "DTSTART") r.hasStart = parseTime(p, zones, r.start);
    else if (p.name == "DTEND") r.hasEnd = parseTime(p, zones, r.end);
    else if (p.name == "DURATION") r.hasDuration = parseDuration(p.value, r.duration);
    else if (p.name == "RRULE") r.rrule = p.value;
    else if (p.name == "EXDATE") r.exdates.push_back(p);
    else if (p.name == "RDATE") r.rdates.push_back(p);
    else if (p.name == "STATUS") r.cancelled = ieq(p.value, "CANCELLED");
    else if (p.name == "RECURRENCE-ID") {
      r.hasRecurrenceId = true;
      r.recurrenceId = p;
    }
  }
  sortAndCap(out, max);
  return true;
}

// ---- CalDAV ------------------------------------------------------------------------

std::string basicAuth(std::string_view user, std::string_view pass) {
  static const char* const b64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  const std::string in = std::string(user) + ":" + std::string(pass);
  std::string out = "Basic ";
  for (size_t i = 0; i < in.size(); i += 3) {
    const uint32_t n = uint32_t(uint8_t(in[i])) << 16 | (i + 1 < in.size() ? uint32_t(uint8_t(in[i + 1])) << 8 : 0) |
                       (i + 2 < in.size() ? uint8_t(in[i + 2]) : 0);
    out += b64[n >> 18 & 63];
    out += b64[n >> 12 & 63];
    out += i + 1 < in.size() ? b64[n >> 6 & 63] : '=';
    out += i + 2 < in.size() ? b64[n & 63] : '=';
  }
  return out;
}

std::string davPrincipalBody() {
  return R"(<?xml version="1.0" encoding="utf-8"?><d:propfind xmlns:d="DAV:"><d:prop><d:current-user-principal/></d:prop></d:propfind>)";
}

std::string davHomeBody() {
  return R"(<?xml version="1.0" encoding="utf-8"?><d:propfind xmlns:d="DAV:" xmlns:c="urn:ietf:params:xml:ns:caldav"><d:prop><c:calendar-home-set/></d:prop></d:propfind>)";
}

std::string davCalendarsBody() {
  return R"(<?xml version="1.0" encoding="utf-8"?><d:propfind xmlns:d="DAV:" xmlns:c="urn:ietf:params:xml:ns:caldav"><d:prop><d:resourcetype/><d:displayname/><c:supported-calendar-component-set/></d:prop></d:propfind>)";
}

std::string davReportBody(int64_t from, int64_t to) {
  return R"(<?xml version="1.0" encoding="utf-8"?><c:calendar-query xmlns:d="DAV:" xmlns:c="urn:ietf:params:xml:ns:caldav"><d:prop><c:calendar-data/></d:prop><c:filter><c:comp-filter name="VCALENDAR"><c:comp-filter name="VEVENT"><c:time-range start=")" +
         davUtc(from) + R"(" end=")" + davUtc(to) + R"("/></c:comp-filter></c:comp-filter></c:filter></c:calendar-query>)";
}

bool parseDavHref(std::string_view xml, std::string_view prop, std::string& out, std::string& err) {
  std::string_view inner, href;
  if (!xmlFind(xml, prop, inner) || !xmlFind(inner, "href", href) || trim(href).empty()) {
    err = xml.find("multistatus") == std::string_view::npos ? "Not a CalDAV server" : "The server didn't say where the calendars are";
    return false;
  }
  out = xmlText(trim(href));
  return true;
}

bool parseDavCalendars(std::string_view xml, std::vector<CalendarInfo>& out, std::string& err) {
  out.clear();
  if (xml.find("multistatus") == std::string_view::npos) {
    err = "Not a CalDAV server";
    return false;
  }
  size_t pos = 0;
  std::string_view resp;
  while (xmlElement(xml, "response", pos, resp)) {
    std::string_view href, type, name, comps;
    if (!xmlFind(resp, "href", href) || !xmlFind(resp, "resourcetype", type)) continue;
    std::string_view cal;
    if (!xmlFind(type, "calendar", cal)) continue;
    if (xmlFind(resp, "supported-calendar-component-set", comps) && !comps.empty() &&
        comps.find("VEVENT") == std::string_view::npos)
      continue;
    CalendarInfo c;
    c.id = xmlText(trim(href));
    if (xmlFind(resp, "displayname", name)) c.name = ascii(xmlText(trim(name)));
    if (c.name.empty()) {
      std::string h = c.id;
      while (!h.empty() && h.back() == '/') h.pop_back();
      c.name = h.substr(h.rfind('/') + 1);
    }
    out.push_back(std::move(c));
  }
  if (out.empty()) err = "No calendars with events on this account";
  return !out.empty();
}

bool parseDavReport(std::string_view xml, int64_t from, int64_t to, size_t max, Events& out, std::string& err) {
  out.clear();
  if (xml.find("multistatus") == std::string_view::npos) {
    err = "Not a CalDAV reply";
    return false;
  }
  size_t pos = 0;
  std::string_view data;
  while (xmlElement(xml, "calendar-data", pos, data)) {
    Events some;
    std::string e;
    if (parseIcs(xmlText(data), from, to, max, some, e)) out.insert(out.end(), some.begin(), some.end());
  }
  sortAndCap(out, max);
  return true;
}

std::string resolveUrl(std::string_view base, std::string_view href) {
  if (href.compare(0, 7, "http://") == 0 || href.compare(0, 8, "https://") == 0) return std::string(href);
  const size_t scheme = base.find("://");
  const size_t hostEnd = scheme == std::string_view::npos ? std::string_view::npos : base.find('/', scheme + 3);
  const std::string origin(base.substr(0, hostEnd));
  if (!href.empty() && href[0] == '/') return origin + std::string(href);
  std::string dir(base);
  const size_t q = dir.find('?');
  if (q != std::string::npos) dir.resize(q);
  if (dir.size() <= origin.size()) dir = origin + "/";
  dir.resize(dir.rfind('/') + 1);
  return dir + std::string(href);
}

// ---- Google ----------------------------------------------------------------------------

std::string googleEventsUrl(std::string_view calendarId, int64_t from, int64_t to) {
  return "https://www.googleapis.com/calendar/v3/calendars/" + urlEncode(calendarId.empty() ? "primary" : calendarId) +
         "/events?singleEvents=true&orderBy=startTime&maxResults=100&timeMin=" + urlEncode(isoUtc(from)) +
         "&timeMax=" + urlEncode(isoUtc(to)) +
         "&fields=" + urlEncode("items(summary,location,status,start,end)");
}

bool parseGoogleEvents(std::string_view json, size_t max, Events& out, std::string& err) {
  out.clear();
  JsonDocument d;
  if (deserializeJson(d, json.data(), json.size())) {
    err = "Bad reply from the service";
    return false;
  }
  if (jsonError(d, err)) return false;
  for (JsonObjectConst it : d["items"].as<JsonArrayConst>()) {
    if (std::strcmp(it["status"] | "", "cancelled") == 0) continue;
    Event e;
    const char* sd = it["start"]["date"] | "";
    const char* ed = it["end"]["date"] | "";
    if (*sd) {
      e.allDay = true;
      if (!parseIsoTime(sd, e.start)) continue;
      if (!*ed || !parseIsoTime(ed, e.end)) e.end = e.start + kDay;
    } else {
      if (!parseIsoTime(it["start"]["dateTime"] | "", e.start)) continue;
      if (!parseIsoTime(it["end"]["dateTime"] | "", e.end)) e.end = e.start;
    }
    e.title = ascii(it["summary"] | "");
    if (e.title.empty()) e.title = "(No title)";
    e.location = ascii(it["location"] | "");
    out.push_back(std::move(e));
  }
  sortAndCap(out, max);
  return true;
}

bool parseGoogleCalendars(std::string_view json, std::vector<CalendarInfo>& out, std::string& err) {
  out.clear();
  JsonDocument d;
  if (deserializeJson(d, json.data(), json.size())) {
    err = "Bad reply from the service";
    return false;
  }
  if (jsonError(d, err)) return false;
  for (JsonObjectConst it : d["items"].as<JsonArrayConst>()) {
    CalendarInfo c{it["id"] | "", ascii(it["summary"] | "")};
    if (c.id.empty()) continue;
    if (it["primary"] | false) out.insert(out.begin(), c);
    else out.push_back(c);
  }
  return true;
}

// ---- Microsoft Graph -----------------------------------------------------------------

std::string graphEventsUrl(std::string_view calendarId, int64_t from, int64_t to) {
  std::string u = "https://graph.microsoft.com/v1.0/me/";
  if (!calendarId.empty()) u += "calendars/" + urlEncode(calendarId) + "/";
  std::string f = isoUtc(from), t = isoUtc(to);
  return u + "calendarView?startDateTime=" + urlEncode(f) + "&endDateTime=" + urlEncode(t) +
         "&$top=100&$orderby=start/dateTime&$select=subject,start,end,isAllDay,isCancelled,location";
}

bool parseGraphEvents(std::string_view json, size_t max, Events& out, std::string& err) {
  out.clear();
  JsonDocument d;
  if (deserializeJson(d, json.data(), json.size())) {
    err = "Bad reply from the service";
    return false;
  }
  if (jsonError(d, err)) return false;
  for (JsonObjectConst it : d["value"].as<JsonArrayConst>()) {
    if (it["isCancelled"] | false) continue;
    Event e;
    e.allDay = it["isAllDay"] | false;
    std::string s = it["start"]["dateTime"] | "", en = it["end"]["dateTime"] | "";
    if (e.allDay) {
      // All-day events come as midnight to midnight; the date is what counts.
      if (!parseIsoTime(s.substr(0, 10), e.start)) continue;
      if (!parseIsoTime(en.substr(0, 10), e.end)) e.end = e.start + kDay;
    } else {
      if (!parseIsoTime(s, e.start)) continue;
      if (!parseIsoTime(en, e.end)) e.end = e.start;
    }
    e.title = ascii(it["subject"] | "");
    if (e.title.empty()) e.title = "(No title)";
    e.location = ascii(it["location"]["displayName"] | "");
    out.push_back(std::move(e));
  }
  sortAndCap(out, max);
  return true;
}

bool parseGraphCalendars(std::string_view json, std::vector<CalendarInfo>& out, std::string& err) {
  out.clear();
  JsonDocument d;
  if (deserializeJson(d, json.data(), json.size())) {
    err = "Bad reply from the service";
    return false;
  }
  if (jsonError(d, err)) return false;
  for (JsonObjectConst it : d["value"].as<JsonArrayConst>()) {
    CalendarInfo c{it["id"] | "", ascii(it["name"] | "")};
    if (c.id.empty()) continue;
    if (it["isDefaultCalendar"] | false) out.insert(out.begin(), c);
    else out.push_back(c);
  }
  return true;
}

// ---- OAuth ---------------------------------------------------------------------------

namespace {
std::string msBase(std::string_view tenant) {
  return "https://login.microsoftonline.com/" + std::string(tenant.empty() ? "common" : tenant) + "/oauth2/v2.0/";
}
constexpr const char* kGoogleScope = "https://www.googleapis.com/auth/calendar.readonly";
constexpr const char* kMsScope = "offline_access Calendars.Read";
}  // namespace

std::string deviceCodeUrl(Provider p, std::string_view tenant) {
  return p == Provider::Google ? "https://oauth2.googleapis.com/device/code" : msBase(tenant) + "devicecode";
}

std::string deviceCodeBody(Provider p, std::string_view clientId) {
  return "client_id=" + urlEncode(clientId) + "&scope=" + urlEncode(p == Provider::Google ? kGoogleScope : kMsScope);
}

std::string tokenUrl(Provider p, std::string_view tenant) {
  return p == Provider::Google ? "https://oauth2.googleapis.com/token" : msBase(tenant) + "token";
}

std::string deviceTokenBody(Provider p, std::string_view clientId, std::string_view secret, std::string_view deviceCode) {
  std::string b = "grant_type=" + urlEncode("urn:ietf:params:oauth:grant-type:device_code") + "&client_id=" +
                  urlEncode(clientId) + "&device_code=" + urlEncode(deviceCode);
  if (!secret.empty()) b += "&client_secret=" + urlEncode(secret);
  (void)p;
  return b;
}

namespace {

void sha256(const uint8_t* data, size_t len, uint8_t out[32]) {
  static const uint32_t k[64] = {
      0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01,
      0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc,
      0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147,
      0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
      0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08,
      0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
      0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
  uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
  std::string m(reinterpret_cast<const char*>(data), len);
  m += char(0x80);
  while (m.size() % 64 != 56) m += char(0);
  const uint64_t bits = uint64_t(len) * 8;
  for (int i = 7; i >= 0; --i) m += char(bits >> (i * 8));
  auto rotr = [](uint32_t x, int n) { return (x >> n) | (x << (32 - n)); };
  for (size_t off = 0; off < m.size(); off += 64) {
    uint32_t w[64];
    for (int i = 0; i < 16; ++i)
      w[i] = uint32_t(uint8_t(m[off + i * 4])) << 24 | uint32_t(uint8_t(m[off + i * 4 + 1])) << 16 |
             uint32_t(uint8_t(m[off + i * 4 + 2])) << 8 | uint8_t(m[off + i * 4 + 3]);
    for (int i = 16; i < 64; ++i) {
      const uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
      const uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
      w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
    for (int i = 0; i < 64; ++i) {
      const uint32_t t1 = hh + (rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25)) + ((e & f) ^ (~e & g)) + k[i] + w[i];
      const uint32_t t2 = (rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
      hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
  }
  for (int i = 0; i < 8; ++i)
    for (int j = 0; j < 4; ++j) out[i * 4 + j] = uint8_t(h[i] >> (24 - j * 8));
}

std::string urlDecode(std::string_view s) {
  std::string out;
  for (size_t i = 0; i < s.size(); ++i) {
    if (s[i] == '+') {
      out += ' ';
    } else if (s[i] == '%' && i + 2 < s.size() && std::isxdigit(uint8_t(s[i + 1])) && std::isxdigit(uint8_t(s[i + 2]))) {
      out += char(std::stoi(std::string(s.substr(i + 1, 2)), nullptr, 16));
      i += 2;
    } else {
      out += s[i];
    }
  }
  return out;
}

}  // namespace

std::string pkceChallenge(std::string_view verifier) {
  uint8_t d[32];
  sha256(reinterpret_cast<const uint8_t*>(verifier.data()), verifier.size(), d);
  static const char* const b64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
  std::string out;
  for (int i = 0; i < 32; i += 3) {
    const uint32_t n = uint32_t(d[i]) << 16 | (i + 1 < 32 ? uint32_t(d[i + 1]) << 8 : 0) | (i + 2 < 32 ? d[i + 2] : 0);
    out += b64[n >> 18 & 63];
    out += b64[n >> 12 & 63];
    if (i + 1 < 32) out += b64[n >> 6 & 63];
    if (i + 2 < 32) out += b64[n & 63];
  }
  return out;
}

std::string googleAuthUrl(std::string_view clientId, std::string_view challenge, std::string_view state) {
  return "https://accounts.google.com/o/oauth2/v2/auth?response_type=code&access_type=offline&prompt=consent&client_id=" +
         urlEncode(clientId) + "&redirect_uri=" + urlEncode(kGoogleRedirect) + "&scope=" + urlEncode(kGoogleScope) +
         "&code_challenge_method=S256&code_challenge=" + urlEncode(challenge) + "&state=" + urlEncode(state);
}

std::string googleCodeBody(std::string_view clientId, std::string_view secret, std::string_view code,
                           std::string_view verifier) {
  std::string b = "grant_type=authorization_code&client_id=" + urlEncode(clientId) + "&code=" + urlEncode(code) +
                  "&code_verifier=" + urlEncode(verifier) + "&redirect_uri=" + urlEncode(kGoogleRedirect);
  if (!secret.empty()) b += "&client_secret=" + urlEncode(secret);
  return b;
}

bool parseRedirect(std::string_view pasted, std::string& code, std::string& state, std::string& err) {
  while (!pasted.empty() && std::isspace(uint8_t(pasted.front()))) pasted.remove_prefix(1);
  while (!pasted.empty() && std::isspace(uint8_t(pasted.back()))) pasted.remove_suffix(1);
  code.clear();
  state.clear();
  const size_t q = pasted.find('?');
  if (q == std::string_view::npos) {
    if (pasted.empty() || pasted.find_first_of(" /:&=") != std::string_view::npos) {
      err = "Paste the whole address from the browser";
      return false;
    }
    code = std::string(pasted);
    return true;
  }
  std::string_view qs = pasted.substr(q + 1);
  if (const size_t h = qs.find('#'); h != std::string_view::npos) qs = qs.substr(0, h);
  std::string error;
  while (!qs.empty()) {
    const size_t amp = qs.find('&');
    const std::string_view kv = qs.substr(0, amp);
    const size_t eq = kv.find('=');
    if (eq != std::string_view::npos) {
      const std::string_view k = kv.substr(0, eq);
      const std::string v = urlDecode(kv.substr(eq + 1));
      if (k == "code") code = v;
      else if (k == "state") state = v;
      else if (k == "error") error = v;
    }
    if (amp == std::string_view::npos) break;
    qs.remove_prefix(amp + 1);
  }
  if (!error.empty()) {
    err = error == "access_denied" ? "Sign-in was cancelled" : "Google said: " + error;
    return false;
  }
  if (code.empty()) {
    err = "That address has no sign-in code";
    return false;
  }
  return true;
}

std::string refreshBody(Provider p, std::string_view clientId, std::string_view secret, std::string_view refresh) {
  std::string b = "grant_type=refresh_token&client_id=" + urlEncode(clientId) + "&refresh_token=" + urlEncode(refresh);
  if (!secret.empty()) b += "&client_secret=" + urlEncode(secret);
  if (p == Provider::Microsoft) b += "&scope=" + urlEncode(kMsScope);
  return b;
}

bool parseDeviceCode(std::string_view json, DeviceCode& out, std::string& err) {
  JsonDocument d;
  if (deserializeJson(d, json.data(), json.size())) {
    err = "Bad reply from the service";
    return false;
  }
  if (jsonError(d, err)) return false;
  out.deviceCode = d["device_code"] | "";
  out.userCode = d["user_code"] | "";
  out.verifyUrl = d["verification_uri"] | (d["verification_url"] | "");
  out.interval = d["interval"] | 5;
  out.expiresIn = d["expires_in"] | 900;
  if (out.deviceCode.empty() || out.userCode.empty() || out.verifyUrl.empty()) {
    err = "Bad reply from the service";
    return false;
  }
  return true;
}

bool parseToken(std::string_view json, Token& out, bool& pending, bool& slowDown, std::string& err) {
  pending = slowDown = false;
  JsonDocument d;
  if (deserializeJson(d, json.data(), json.size())) {
    err = "Bad reply from the service";
    return false;
  }
  const char* e = d["error"] | "";
  if (!std::strcmp(e, "authorization_pending")) {
    pending = true;
    return false;
  }
  if (!std::strcmp(e, "slow_down")) {
    pending = slowDown = true;
    return false;
  }
  if (*e) {
    err = !std::strcmp(e, "invalid_grant") ? "Signed out: sign in again"
          : !std::strcmp(e, "expired_token") ? "The sign-in code expired"
          : !std::strcmp(e, "access_denied") ? "Sign-in was declined"
                                              : ascii(d["error_description"] | e);
    if (err.size() > 160) err.resize(160);
    return false;
  }
  out.access = d["access_token"] | "";
  out.refresh = d["refresh_token"] | "";
  out.expiresIn = d["expires_in"] | 3600;
  if (out.access.empty()) {
    err = "Bad reply from the service";
    return false;
  }
  return true;
}

// ---- compact form --------------------------------------------------------------

std::string eventsToJson(const Events& events) {
  JsonDocument d;
  JsonArray a = d.to<JsonArray>();
  for (const Event& e : events) {
    JsonArray x = a.add<JsonArray>();
    x.add(e.start);
    x.add(e.end);
    x.add(e.allDay ? 1 : 0);
    x.add(e.title);
    x.add(e.location);
  }
  std::string out;
  serializeJson(d, out);
  return out;
}

bool eventsFromJson(std::string_view json, Events& out, std::string& err) {
  out.clear();
  JsonDocument d;
  if (deserializeJson(d, json.data(), json.size()) || !d.is<JsonArray>()) {
    err = "Bad calendar data";
    return false;
  }
  for (JsonArrayConst x : d.as<JsonArrayConst>()) {
    Event e;
    e.start = x[0] | int64_t(0);
    e.end = x[1] | int64_t(0);
    e.allDay = (x[2] | 0) != 0;
    e.title = x[3] | "";
    e.location = x[4] | "";
    out.push_back(std::move(e));
  }
  return true;
}

// ---- several calendars ---------------------------------------------------------

bool parseSources(std::string_view json, std::vector<Source>& out, std::string& err) {
  out.clear();
  if (json.find_first_not_of(" \t\r\n") == std::string_view::npos) return true;
  JsonDocument d;
  if (deserializeJson(d, json.data(), json.size()) || !d.is<JsonArray>()) {
    err = "Bad calendar list";
    return false;
  }
  for (JsonObjectConst o : d.as<JsonArrayConst>()) {
    Source s;
    s.account = o["a"] | "";
    s.calendar = o["c"] | "";
    s.url = o["u"] | "";
    s.color = std::clamp(o["k"] | 0, 0, kSourceColors - 1);
    if (s.account.empty() && s.url.empty()) continue;
    if (out.size() == kMaxSources) {
      err = "At most " + std::to_string(kMaxSources) + " calendars";
      return false;
    }
    out.push_back(std::move(s));
  }
  return true;
}

Events mergeEvents(const std::vector<Events>& lists, size_t max) {
  Events out;
  for (size_t i = 0; i < lists.size(); ++i)
    for (const Event& e : lists[i]) {
      out.push_back(e);
      out.back().source = uint8_t(i);
    }
  sortAndCap(out, max);
  return out;
}

bool deviceOrigin(std::string_view origin) {
  constexpr std::string_view kScheme = "http://";
  if (origin.size() > 100 || origin.substr(0, kScheme.size()) != kScheme) return false;
  std::string_view host = origin.substr(kScheme.size()), port;
  if (const size_t c = host.find(':'); c != std::string_view::npos) {
    port = host.substr(c + 1);
    host = host.substr(0, c);
    if (port.empty() || port.size() > 5 ||
        !std::all_of(port.begin(), port.end(), [](char ch) { return std::isdigit(uint8_t(ch)); }))
      return false;
  }
  return !host.empty() && host.front() != '.' && host.front() != '-' &&
         std::all_of(host.begin(), host.end(), [](char ch) { return std::isalnum(uint8_t(ch)) || ch == '.' || ch == '-'; });
}

std::string googleState(std::string_view nonce, std::string_view origin) {
  return std::string(nonce) + "|" + std::string(origin);
}

}  // namespace philo::cal
