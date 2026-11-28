#include "feeder_core.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace feeder_core {

namespace {

std::string trim(const std::string &s) {
  size_t b = 0;
  size_t e = s.size();
  while (b < e && std::isspace(static_cast<unsigned char>(s[b])))
    b++;
  while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1])))
    e--;
  return s.substr(b, e - b);
}

std::string strip_spaces(const std::string &s) {
  std::string out;
  for (char c : s)
    if (!std::isspace(static_cast<unsigned char>(c)))
      out += c;
  return out;
}

std::vector<std::string> split(const std::string &s, char sep) {
  std::vector<std::string> out;
  std::string cur;
  for (char c : s) {
    if (c == sep) {
      out.push_back(cur);
      cur.clear();
    } else {
      cur += c;
    }
  }
  out.push_back(cur);
  return out;
}

bool all_digits(const std::string &s) {
  if (s.empty())
    return false;
  return std::all_of(s.begin(), s.end(), [](char c) { return c >= '0' && c <= '9'; });
}

// Parses an unsigned decimal number without sign or spaces; false on anything else.
bool parse_uint(const std::string &s, uint32_t &out, uint32_t max_value) {
  if (!all_digits(s) || s.size() > 9)
    return false;
  out = static_cast<uint32_t>(std::strtoul(s.c_str(), nullptr, 10));
  return out <= max_value;
}

int64_t floor_div(int64_t a, int64_t b) {
  int64_t q = a / b;
  if ((a % b != 0) && ((a < 0) != (b < 0)))
    q--;
  return q;
}

int64_t floor_mod(int64_t a, int64_t b) { return a - floor_div(a, b) * b; }

}  // namespace

// ---------------------------------------------------------------------------------------------
// Schedule
// ---------------------------------------------------------------------------------------------

ParseResult parse_schedule(const std::string &text) {
  ParseResult result;
  const std::string compact = strip_spaces(text);
  if (compact.empty()) {
    result.ok = true;  // empty schedule: only button feeds
    return result;
  }
  std::vector<std::string> items = split(compact, ';');
  // Allow one trailing ';'.
  if (!items.empty() && items.back().empty())
    items.pop_back();
  if (items.size() > MAX_ENTRIES) {
    result.error = "too many entries (max 8)";
    return result;
  }
  for (size_t i = 0; i < items.size(); i++) {
    const std::string where = "entry " + std::to_string(i + 1) + ": ";
    std::vector<std::string> fields = split(items[i], ',');
    if (fields.size() < 2 || fields.size() > 3) {
      result.error = where + "expected HH:MM,portions[,days]";
      return result;
    }
    ScheduleEntry e;
    std::vector<std::string> hm = split(fields[0], ':');
    uint32_t h = 0;
    uint32_t m = 0;
    if (hm.size() != 2 || hm[0].size() > 2 || hm[1].size() != 2 || !parse_uint(hm[0], h, 23) ||
        !parse_uint(hm[1], m, 59)) {
      result.error = where + "invalid time '" + fields[0] + "'";
      return result;
    }
    e.hour = static_cast<uint8_t>(h);
    e.minute = static_cast<uint8_t>(m);
    uint32_t portions = 0;
    if (!parse_uint(fields[1], portions, MAX_PORTIONS_PER_ENTRY) || portions == 0) {
      result.error = where + "portions must be 1..20";
      return result;
    }
    e.portions = static_cast<uint8_t>(portions);
    if (fields.size() == 3) {
      const std::string &d = fields[2];
      if (!d.empty() && d[0] == '/') {
        std::string n_part = d.substr(1);
        std::string k_part;
        size_t plus = n_part.find('+');
        if (plus != std::string::npos) {
          k_part = n_part.substr(plus + 1);
          n_part = n_part.substr(0, plus);
        }
        uint32_t n = 0;
        uint32_t k = 0;
        if (!parse_uint(n_part, n, MAX_EVERY_N_DAYS) || n == 0) {
          result.error = where + "every-N-days must be /1../60";
          return result;
        }
        if (plus != std::string::npos && (!parse_uint(k_part, k, 255) || k >= n)) {
          result.error = where + "offset must be 0..N-1";
          return result;
        }
        e.rule = n == 1 ? DayRule::DAILY : DayRule::EVERY_N;
        e.every_n = static_cast<uint8_t>(n);
        e.offset = static_cast<uint8_t>(k);
      } else if (all_digits(d) && d.size() <= 7) {
        uint8_t mask = 0;
        for (char c : d) {
          int wd = c - '0';
          if (wd < 1 || wd > 7 || (mask & (1u << wd))) {
            result.error = where + "weekdays must be unique digits 1..7";
            return result;
          }
          mask |= static_cast<uint8_t>(1u << wd);
        }
        e.rule = DayRule::WEEKDAYS;
        e.weekday_mask = mask;
      } else {
        result.error = where + "invalid days '" + d + "'";
        return result;
      }
    }
    result.schedule.entries.push_back(e);
  }
  std::stable_sort(result.schedule.entries.begin(), result.schedule.entries.end(),
                   [](const ScheduleEntry &a, const ScheduleEntry &b) {
                     return a.hour * 60 + a.minute < b.hour * 60 + b.minute;
                   });
  result.ok = true;
  return result;
}

std::string format_schedule(const Schedule &schedule) {
  std::string out;
  for (const auto &e : schedule.entries) {
    if (!out.empty())
      out += ';';
    char buf[24];
    std::snprintf(buf, sizeof(buf), "%02u:%02u,%u", e.hour, e.minute, e.portions);
    out += buf;
    if (e.rule == DayRule::EVERY_N) {
      out += ",/" + std::to_string(e.every_n);
      if (e.offset)
        out += "+" + std::to_string(e.offset);
    } else if (e.rule == DayRule::WEEKDAYS) {
      out += ',';
      for (int wd = 1; wd <= 7; wd++)
        if (e.weekday_mask & (1u << wd))
          out += static_cast<char>('0' + wd);
    }
  }
  return out;
}

// ---------------------------------------------------------------------------------------------
// Calendar and time zone
// ---------------------------------------------------------------------------------------------

// Howard Hinnant's days_from_civil / civil_from_days.
int64_t days_from_civil(int year, unsigned month, unsigned day) {
  year -= month <= 2;
  const int64_t era = floor_div(year, 400);
  const unsigned yoe = static_cast<unsigned>(year - era * 400);
  const unsigned doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + static_cast<int64_t>(doe) - 719468;
}

void civil_from_days(int64_t z, int &year, unsigned &month, unsigned &day) {
  z += 719468;
  const int64_t era = floor_div(z, 146097);
  const unsigned doe = static_cast<unsigned>(z - era * 146097);
  const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const int64_t y = static_cast<int64_t>(yoe) + era * 400;
  const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const unsigned mp = (5 * doy + 2) / 153;
  day = doy - (153 * mp + 2) / 5 + 1;
  month = mp < 10 ? mp + 3 : mp - 9;
  year = static_cast<int>(y + (month <= 2));
}

int iso_weekday_from_days(int64_t days) {
  // 1970-01-01 was a Thursday (ISO 4).
  return static_cast<int>(floor_mod(days + 3, 7)) + 1;
}

namespace {

bool parse_tz_name(const std::string &s, size_t &pos) {
  if (pos < s.size() && s[pos] == '<') {
    size_t close = s.find('>', pos);
    if (close == std::string::npos)
      return false;
    pos = close + 1;
    return true;
  }
  size_t start = pos;
  while (pos < s.size() && std::isalpha(static_cast<unsigned char>(s[pos])))
    pos++;
  return pos - start >= 3;
}

// Parses [+-]hh[:mm[:ss]] and returns seconds.
bool parse_tz_time(const std::string &s, size_t &pos, int32_t &seconds) {
  int sign = 1;
  if (pos < s.size() && (s[pos] == '+' || s[pos] == '-')) {
    if (s[pos] == '-')
      sign = -1;
    pos++;
  }
  int32_t parts[3] = {0, 0, 0};
  for (int i = 0; i < 3; i++) {
    size_t start = pos;
    while (pos < s.size() && std::isdigit(static_cast<unsigned char>(s[pos])))
      pos++;
    if (pos == start)
      return false;
    parts[i] = std::atoi(s.substr(start, pos - start).c_str());
    if (pos < s.size() && s[pos] == ':' && i < 2) {
      pos++;
    } else {
      break;
    }
  }
  if (parts[0] > 167 || parts[1] > 59 || parts[2] > 59)
    return false;
  seconds = sign * (parts[0] * 3600 + parts[1] * 60 + parts[2]);
  return true;
}

bool parse_tz_rule(const std::string &s, size_t &pos, DstRule &rule) {
  if (pos >= s.size() || s[pos] != 'M')
    return false;  // only the Mm.w.d form is supported
  pos++;
  int values[3];
  for (int i = 0; i < 3; i++) {
    size_t start = pos;
    while (pos < s.size() && std::isdigit(static_cast<unsigned char>(s[pos])))
      pos++;
    if (pos == start)
      return false;
    values[i] = std::atoi(s.substr(start, pos - start).c_str());
    if (i < 2) {
      if (pos >= s.size() || s[pos] != '.')
        return false;
      pos++;
    }
  }
  if (values[0] < 1 || values[0] > 12 || values[1] < 1 || values[1] > 5 || values[2] < 0 || values[2] > 6)
    return false;
  rule.month = static_cast<uint8_t>(values[0]);
  rule.week = static_cast<uint8_t>(values[1]);
  rule.weekday = static_cast<uint8_t>(values[2]);
  rule.time_s = 7200;
  if (pos < s.size() && s[pos] == '/') {
    pos++;
    if (!parse_tz_time(s, pos, rule.time_s))
      return false;
  }
  return true;
}

// Local (wall-clock, in the offset that is active before the transition) day of a rule.
int64_t rule_day(const DstRule &rule, int year) {
  const int64_t first = days_from_civil(year, rule.month, 1);
  const int wd_first = static_cast<int>(floor_mod(first + 4, 7));  // 0 = Sunday
  int64_t day = first + floor_mod(rule.weekday - wd_first, 7) + 7 * (rule.week - 1);
  if (rule.week == 5) {
    unsigned next_month = rule.month == 12 ? 1 : rule.month + 1u;
    int next_year = rule.month == 12 ? year + 1 : year;
    const int64_t month_end = days_from_civil(next_year, next_month, 1);
    while (day >= month_end)
      day -= 7;
  }
  return day;
}

}  // namespace

std::optional<TimeZone> parse_posix_tz(const std::string &text) {
  const std::string s = trim(text);
  TimeZone tz;
  size_t pos = 0;
  if (!parse_tz_name(s, pos))
    return std::nullopt;
  int32_t posix_offset = 0;
  if (!parse_tz_time(s, pos, posix_offset))
    return std::nullopt;
  tz.std_offset_s = -posix_offset;  // POSIX offsets are west of UTC
  tz.dst_offset_s = tz.std_offset_s;
  if (pos == s.size())
    return tz;
  if (!parse_tz_name(s, pos))
    return std::nullopt;
  tz.has_dst = true;
  tz.dst_offset_s = tz.std_offset_s + 3600;
  if (pos < s.size() && s[pos] != ',') {
    int32_t dst_posix = 0;
    if (!parse_tz_time(s, pos, dst_posix))
      return std::nullopt;
    tz.dst_offset_s = -dst_posix;
  }
  if (pos >= s.size() || s[pos] != ',')
    return std::nullopt;
  pos++;
  if (!parse_tz_rule(s, pos, tz.start))
    return std::nullopt;
  if (pos >= s.size() || s[pos] != ',')
    return std::nullopt;
  pos++;
  if (!parse_tz_rule(s, pos, tz.end))
    return std::nullopt;
  if (pos != s.size())
    return std::nullopt;
  return tz;
}

int32_t utc_offset_at(int64_t utc, const TimeZone &tz) {
  if (!tz.has_dst)
    return tz.std_offset_s;
  int year;
  unsigned month, day;
  civil_from_days(floor_div(utc + tz.std_offset_s, 86400), year, month, day);
  // Transition instants in UTC: start is given in standard time, end in daylight time.
  const int64_t start = rule_day(tz.start, year) * 86400 + tz.start.time_s - tz.std_offset_s;
  const int64_t end = rule_day(tz.end, year) * 86400 + tz.end.time_s - tz.dst_offset_s;
  bool dst;
  if (start < end) {
    dst = utc >= start && utc < end;  // northern hemisphere
  } else {
    dst = !(utc >= end && utc < start);  // southern hemisphere
  }
  return dst ? tz.dst_offset_s : tz.std_offset_s;
}

LocalTime to_local(int64_t utc, const TimeZone &tz) {
  LocalTime lt;
  const int32_t offset = utc_offset_at(utc, tz);
  lt.dst = tz.has_dst && offset == tz.dst_offset_s && tz.dst_offset_s != tz.std_offset_s;
  const int64_t local = utc + offset;
  lt.day_number = floor_div(local, 86400);
  lt.seconds_of_day = static_cast<int>(local - lt.day_number * 86400);
  unsigned m, d;
  civil_from_days(lt.day_number, lt.year, m, d);
  lt.month = static_cast<int>(m);
  lt.day = static_cast<int>(d);
  lt.hour = lt.seconds_of_day / 3600;
  lt.minute = (lt.seconds_of_day / 60) % 60;
  lt.second = lt.seconds_of_day % 60;
  lt.iso_weekday = iso_weekday_from_days(lt.day_number);
  return lt;
}

int64_t local_to_utc(int64_t day_number, int seconds_of_day, const TimeZone &tz) {
  const int64_t local = day_number * 86400 + seconds_of_day;
  const int64_t with_dst = local - tz.dst_offset_s;
  const int64_t with_std = local - tz.std_offset_s;
  const bool dst_ok = utc_offset_at(with_dst, tz) == tz.dst_offset_s;
  const bool std_ok = utc_offset_at(with_std, tz) == tz.std_offset_s;
  if (dst_ok && std_ok)
    return std::min(with_dst, with_std);  // overlap: first occurrence
  if (dst_ok)
    return with_dst;
  if (std_ok)
    return with_std;
  // Gap: interpret with the offset that was valid before the jump, which lands after it.
  return tz.dst_offset_s > tz.std_offset_s ? with_std : with_dst;
}

// ---------------------------------------------------------------------------------------------
// Feed planning
// ---------------------------------------------------------------------------------------------

bool entry_applies(const ScheduleEntry &entry, int64_t day_number, int iso_weekday) {
  switch (entry.rule) {
    case DayRule::DAILY:
      return true;
    case DayRule::WEEKDAYS:
      return (entry.weekday_mask & (1u << iso_weekday)) != 0;
    case DayRule::EVERY_N:
      return floor_mod(day_number - entry.offset, entry.every_n) == 0;
  }
  return false;
}

namespace {

// All events whose local date lies in [first_day, last_day], in time order.
std::vector<FeedEvent> events_in_days(const Schedule &schedule, const TimeZone &tz, int64_t first_day,
                                      int64_t last_day) {
  std::vector<FeedEvent> out;
  for (int64_t day = first_day; day <= last_day; day++) {
    const int wd = iso_weekday_from_days(day);
    for (size_t i = 0; i < schedule.entries.size(); i++) {
      const auto &e = schedule.entries[i];
      if (!entry_applies(e, day, wd))
        continue;
      FeedEvent ev;
      ev.utc = local_to_utc(day, e.hour * 3600 + e.minute * 60, tz);
      ev.portions = e.portions;
      ev.entry = static_cast<uint8_t>(i);
      out.push_back(ev);
    }
  }
  std::stable_sort(out.begin(), out.end(), [](const FeedEvent &a, const FeedEvent &b) { return a.utc < b.utc; });
  // Two entries can map to the same instant (e.g. 02:00 and 02:30 both in a DST gap): merge them.
  std::vector<FeedEvent> merged;
  for (const auto &ev : out) {
    if (!merged.empty() && merged.back().utc == ev.utc) {
      merged.back().portions = static_cast<uint8_t>(std::min<uint32_t>(255, merged.back().portions + ev.portions));
    } else {
      merged.push_back(ev);
    }
  }
  return merged;
}

}  // namespace

std::optional<FeedEvent> next_feed_after(const Schedule &schedule, const TimeZone &tz, int64_t after_utc,
                                         int64_t pause_until_utc) {
  if (schedule.entries.empty())
    return std::nullopt;
  const int64_t from = std::max(after_utc, pause_until_utc > 0 ? pause_until_utc - 1 : after_utc);
  const int64_t first_day = to_local(from, tz).day_number - 1;
  // Look ahead in chunks; the longest gap is MAX_EVERY_N_DAYS (or 7 for weekdays).
  for (int64_t chunk = first_day; chunk < first_day + 2 * MAX_EVERY_N_DAYS + 7; chunk += 8) {
    for (const auto &ev : events_in_days(schedule, tz, chunk, chunk + 8)) {
      if (ev.utc > after_utc && (pause_until_utc <= 0 || ev.utc >= pause_until_utc))
        return ev;
    }
  }
  return std::nullopt;
}

std::vector<FeedEvent> due_feeds(const Schedule &schedule, const TimeZone &tz, int64_t last_done_utc,
                                 int64_t now_utc, int64_t max_late_s, int64_t pause_until_utc) {
  std::vector<FeedEvent> out;
  if (schedule.entries.empty() || now_utc <= last_done_utc)
    return out;
  const int64_t window_start = std::max(last_done_utc, now_utc - max_late_s - 1);
  const int64_t first_day = to_local(window_start, tz).day_number - 1;
  const int64_t last_day = to_local(now_utc, tz).day_number + 1;
  for (const auto &ev : events_in_days(schedule, tz, first_day, last_day)) {
    if (ev.utc <= last_done_utc || ev.utc > now_utc)
      continue;
    if (ev.utc < now_utc - max_late_s)
      continue;
    if (pause_until_utc > 0 && ev.utc < pause_until_utc)
      continue;
    out.push_back(ev);
  }
  return out;
}

uint8_t cap_portions(uint32_t requested, uint32_t fed_today, uint32_t max_per_day) {
  if (fed_today >= max_per_day)
    return 0;
  return static_cast<uint8_t>(std::min<uint32_t>({requested, max_per_day - fed_today, 255}));
}

WakePlan plan_wake(int64_t now_utc, const std::optional<FeedEvent> &next_feed, int64_t last_sync_utc,
                   int64_t sync_interval_s, int64_t min_sleep_s) {
  WakePlan plan;
  plan.wake_utc = last_sync_utc + sync_interval_s;
  plan.reason = WakeReason::SYNC;
  if (next_feed.has_value() && next_feed->utc <= plan.wake_utc) {
    plan.wake_utc = next_feed->utc;
    plan.reason = WakeReason::FEED;
  }
  if (plan.wake_utc < now_utc + min_sleep_s)
    plan.wake_utc = now_utc + min_sleep_s;
  return plan;
}

uint32_t clock_retry_delay_s(uint32_t attempt) {
  switch (attempt) {
    case 0:
      return 60;
    case 1:
      return 300;
    case 2:
      return 1800;
    default:
      return 3600;
  }
}

bool clock_valid(int64_t utc) { return utc >= 1735689600;  /* 2025-01-01T00:00:00Z */ }

// ---------------------------------------------------------------------------------------------
// Retained messages
// ---------------------------------------------------------------------------------------------

const char *topic_suffix(Topic topic) {
  switch (topic) {
    case Topic::SCHEDULE:
      return "schedule";
    case Topic::CONFIG:
      return "config";
    case Topic::PAUSE_UNTIL:
      return "pause_until";
    case Topic::FEED_NOW:
      return "feed_now";
    case Topic::CALIBRATE:
      return "calibrate";
    case Topic::OTA:
      return "ota";
    case Topic::OTA_MODE:
      return "ota_mode";
    default:
      return "";
  }
}

Topic classify_topic(const std::string &prefix, const std::string &topic) {
  if (topic.size() <= prefix.size() || topic.compare(0, prefix.size(), prefix) != 0)
    return Topic::UNKNOWN;
  const std::string suffix = topic.substr(prefix.size());
  for (Topic t : {Topic::SCHEDULE, Topic::CONFIG, Topic::PAUSE_UNTIL, Topic::FEED_NOW, Topic::CALIBRATE, Topic::OTA,
                  Topic::OTA_MODE}) {
    if (suffix == topic_suffix(t))
      return t;
  }
  return Topic::UNKNOWN;
}

bool is_one_shot(Topic topic) {
  return topic == Topic::FEED_NOW || topic == Topic::CALIBRATE || topic == Topic::OTA;
}

InboxAction classify_message(Topic topic, const std::string &payload, uint32_t stored_checksum,
                             const std::string &validation_error) {
  InboxAction action;
  if (topic == Topic::UNKNOWN)
    return action;
  // An empty retained message is how a value is deleted on the broker. For one-shot commands it
  // means "already handled"; for persistent values it means "keep what is stored".
  if (trim(payload).empty())
    return action;
  if (is_one_shot(topic)) {
    action.kind = validation_error.empty() ? InboxKind::CLEAR_THEN_EXECUTE : InboxKind::CLEAR_ONLY;
    action.error = validation_error;
    return action;
  }
  if (crc32(payload) == stored_checksum)
    return action;  // unchanged: no NVS write
  action.kind = validation_error.empty() ? InboxKind::STORE : InboxKind::REJECT;
  action.error = validation_error;
  return action;
}

std::string validate_payload(Topic topic, const std::string &payload, const TimeZone &tz) {
  switch (topic) {
    case Topic::SCHEDULE: {
      ParseResult r = parse_schedule(payload);
      return r.ok ? "" : r.error;
    }
    case Topic::CONFIG: {
      FeederConfig scratch;
      return apply_config_json(payload, scratch);
    }
    case Topic::PAUSE_UNTIL:
      return parse_pause_until(payload, tz).has_value() ? "" : "invalid date/time";
    case Topic::FEED_NOW:
      return parse_feed_now(payload).has_value() ? "" : "portions must be 1..20";
    case Topic::CALIBRATE:
      return parse_calibrate(payload).has_value() ? "" : "invalid calibrate request";
    case Topic::OTA: {
      OtaDecision d = decide_ota(payload, "", 0, 0);
      return d.action == OtaAction::INVALID ? d.error : "";
    }
    case Topic::OTA_MODE:
      return parse_on_off(payload).has_value() ? "" : "expected ON or OFF";
    default:
      return "unknown topic";
  }
}

uint32_t crc32(const std::string &data) {
  uint32_t crc = 0xFFFFFFFFu;
  for (unsigned char c : data) {
    crc ^= c;
    for (int k = 0; k < 8; k++)
      crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
  }
  return ~crc;
}

std::string checksum_hex(uint32_t crc) {
  char buf[9];
  std::snprintf(buf, sizeof(buf), "%08x", static_cast<unsigned>(crc));
  return buf;
}

// ---------------------------------------------------------------------------------------------
// Payload parsers
// ---------------------------------------------------------------------------------------------

namespace {

void skip_ws(const std::string &s, size_t &p) {
  while (p < s.size() && std::isspace(static_cast<unsigned char>(s[p])))
    p++;
}

bool parse_json_string(const std::string &s, size_t &p, std::string &out) {
  if (p >= s.size() || s[p] != '"')
    return false;
  p++;
  out.clear();
  while (p < s.size() && s[p] != '"') {
    if (s[p] == '\\') {
      p++;
      if (p >= s.size())
        return false;
      switch (s[p]) {
        case '"':
        case '\\':
        case '/':
          out += s[p];
          break;
        case 'n':
          out += '\n';
          break;
        case 't':
          out += '\t';
          break;
        default:
          return false;  // \uXXXX etc. are not needed for config values
      }
    } else {
      out += s[p];
    }
    p++;
  }
  if (p >= s.size())
    return false;
  p++;
  return true;
}

}  // namespace

std::optional<std::map<std::string, JsonValue>> parse_flat_json(const std::string &text) {
  std::map<std::string, JsonValue> out;
  size_t p = 0;
  skip_ws(text, p);
  if (p >= text.size() || text[p] != '{')
    return std::nullopt;
  p++;
  skip_ws(text, p);
  if (p < text.size() && text[p] == '}') {
    p++;
    skip_ws(text, p);
    return p == text.size() ? std::optional(out) : std::nullopt;
  }
  while (true) {
    skip_ws(text, p);
    std::string key;
    if (!parse_json_string(text, p, key))
      return std::nullopt;
    skip_ws(text, p);
    if (p >= text.size() || text[p] != ':')
      return std::nullopt;
    p++;
    skip_ws(text, p);
    JsonValue v;
    if (p < text.size() && text[p] == '"') {
      v.type = JsonValue::Type::STRING;
      if (!parse_json_string(text, p, v.string))
        return std::nullopt;
    } else if (text.compare(p, 4, "true") == 0) {
      v.type = JsonValue::Type::BOOL;
      v.boolean = true;
      p += 4;
    } else if (text.compare(p, 5, "false") == 0) {
      v.type = JsonValue::Type::BOOL;
      p += 5;
    } else if (text.compare(p, 4, "null") == 0) {
      v.type = JsonValue::Type::NUL;
      p += 4;
    } else {
      const char *begin = text.c_str() + p;
      char *end = nullptr;
      v.number = std::strtod(begin, &end);
      if (end == begin || !std::isfinite(v.number))
        return std::nullopt;
      v.type = JsonValue::Type::NUMBER;
      p += static_cast<size_t>(end - begin);
    }
    if (out.count(key))
      return std::nullopt;  // duplicate keys are ambiguous
    out[key] = v;
    skip_ws(text, p);
    if (p < text.size() && text[p] == ',') {
      p++;
      continue;
    }
    if (p < text.size() && text[p] == '}') {
      p++;
      break;
    }
    return std::nullopt;
  }
  skip_ws(text, p);
  if (p != text.size())
    return std::nullopt;
  return out;
}

const char *gain_name(Gain gain) {
  switch (gain) {
    case Gain::LOW_GAIN:
      return "low";
    case Gain::MID_GAIN:
      return "mid";
    case Gain::HIGH_GAIN:
      return "high";
  }
  return "low";
}

std::optional<Gain> parse_gain(const std::string &text) {
  if (text == "low")
    return Gain::LOW_GAIN;
  if (text == "mid")
    return Gain::MID_GAIN;
  if (text == "high")
    return Gain::HIGH_GAIN;
  return std::nullopt;
}

const char *sensor_type_name(SensorType type) {
  switch (type) {
    case SensorType::SWITCH:
      return "switch";
    case SensorType::IR_PAIR:
      return "ir_pair";
    case SensorType::HALL:
      return "hall";
  }
  return "switch";
}

std::optional<SensorType> parse_sensor_type(const std::string &text) {
  if (text == "switch")
    return SensorType::SWITCH;
  if (text == "ir_pair")
    return SensorType::IR_PAIR;
  if (text == "hall")
    return SensorType::HALL;
  return std::nullopt;
}

SensorBias sensor_bias(SensorType type, bool com_to_vcc) {
  SensorBias b;
  switch (type) {
    case SensorType::SWITCH:
      // Switch between SIGNAL and COM: pull SIGNAL to the opposite side. DRIVE unused.
      b.drive = PinLevel::FLOAT;
      b.bias = com_to_vcc ? PinLevel::LOW : PinLevel::HIGH;
      break;
    case SensorType::IR_PAIR:
      // Common cathode (COM = GND): DRIVE high lights the LED through 180 Ω, the
      // phototransistor pulls SIGNAL down against the pull-up.
      // Common anode (COM = 3V3): DRIVE low lights the LED, the phototransistor pulls SIGNAL up
      // against the pull-down.
      b.drive = com_to_vcc ? PinLevel::LOW : PinLevel::HIGH;
      b.bias = com_to_vcc ? PinLevel::LOW : PinLevel::HIGH;
      break;
    case SensorType::HALL:
      // DRIVE (resistor bypassed with JP1) supplies the sensor, open-drain output needs a pull-up.
      b.drive = com_to_vcc ? PinLevel::LOW : PinLevel::HIGH;
      b.bias = PinLevel::HIGH;
      break;
  }
  return b;
}

namespace {

bool get_number(const JsonValue &v, double min, double max, double &out) {
  if (v.type != JsonValue::Type::NUMBER || v.number < min || v.number > max || std::floor(v.number) != v.number)
    return false;
  out = v.number;
  return true;
}

}  // namespace

std::string apply_config_json(const std::string &json, FeederConfig &config) {
  auto parsed = parse_flat_json(json);
  if (!parsed.has_value())
    return "invalid JSON (flat object expected)";
  FeederConfig c = config;
  for (const auto &kv : *parsed) {
    const std::string &k = kv.first;
    const JsonValue &v = kv.second;
    double n = 0;
    auto num = [&](double min, double max) -> bool { return get_number(v, min, max, n); };
    auto bad = [&]() { return "invalid value for '" + k + "'"; };
    if (k == "pwm") {  // percent
      if (!num(10, 100))
        return bad();
      c.pwm_permille = static_cast<uint16_t>(n * 10);
    } else if (k == "ramp_ms") {
      if (!num(0, 5000))
        return bad();
      c.ramp_ms = static_cast<uint16_t>(n);
    } else if (k == "edges_per_portion") {
      if (!num(1, 1000))
        return bad();
      c.edges_per_portion = static_cast<uint16_t>(n);
    } else if (k == "edge_stall_ms") {
      if (!num(0, 10000))
        return bad();
      c.edge_stall_ms = static_cast<uint16_t>(n);
    } else if (k == "stop_on_leave") {
      if (v.type != JsonValue::Type::BOOL)
        return bad();
      c.stop_on_leave = v.boolean;
    } else if (k == "run_on_ms") {
      if (!num(0, 5000))
        return bad();
      c.run_on_ms = static_cast<uint16_t>(n);
    } else if (k == "sensor_blank_ms") {
      if (!num(0, 10000))
        return bad();
      c.sensor_blank_ms = static_cast<uint16_t>(n);
    } else if (k == "sensor_type") {
      auto t = v.type == JsonValue::Type::STRING ? parse_sensor_type(v.string) : std::nullopt;
      if (!t.has_value())
        return bad();
      c.sensor_type = *t;
    } else if (k == "com_to_vcc") {
      if (v.type != JsonValue::Type::BOOL)
        return bad();
      c.com_to_vcc = v.boolean;
    } else if (k == "timeout_ms") {
      if (!num(500, 60000))
        return bad();
      c.portion_timeout_ms = static_cast<uint32_t>(n);
    } else if (k == "timed_portion_ms") {
      if (!num(0, 60000))
        return bad();
      c.timed_portion_ms = static_cast<uint32_t>(n);
    } else if (k == "stall_ma") {
      if (!num(10, 2000))
        return bad();
      c.stall_ma = static_cast<uint16_t>(n);
    } else if (k == "stall_ms") {
      if (!num(20, 5000))
        return bad();
      c.stall_ms = static_cast<uint16_t>(n);
    } else if (k == "reverse_on_stall") {
      if (v.type != JsonValue::Type::BOOL)
        return bad();
      c.reverse_on_stall = v.boolean;
    } else if (k == "reverse_ms") {
      if (!num(0, 5000))
        return bad();
      c.reverse_ms = static_cast<uint16_t>(n);
    } else if (k == "max_retries") {
      if (!num(0, 10))
        return bad();
      c.max_retries = static_cast<uint8_t>(n);
    } else if (k == "switch_active_low") {
      if (v.type != JsonValue::Type::BOOL)
        return bad();
      c.switch_active_low = v.boolean;
    } else if (k == "debounce_us") {
      if (!num(0, 500000))
        return bad();
      c.debounce_us = static_cast<uint32_t>(n);
    } else if (k == "max_portions_per_day") {
      if (!num(1, 100))
        return bad();
      c.max_portions_per_day = static_cast<uint8_t>(n);
    } else if (k == "gain") {
      auto g = v.type == JsonValue::Type::STRING ? parse_gain(v.string) : std::nullopt;
      if (!g.has_value())
        return bad();
      c.gain = *g;
    } else if (k == "current_limit") {
      if (v.type != JsonValue::Type::BOOL)
        return bad();
      c.current_limit = v.boolean;
    } else if (k == "motor_vbat_min_cell_mv") {
      if (!num(800, 1400))
        return bad();
      c.motor_vbat_min_cell_mv = static_cast<uint16_t>(n);
    } else {
      return "unknown key '" + k + "'";
    }
  }
  config = c;
  return "";
}

std::string config_to_json(const FeederConfig &c) {
  char buf[640];
  std::snprintf(buf, sizeof(buf),
                "{\"pwm\":%u,\"ramp_ms\":%u,\"edges_per_portion\":%u,\"timeout_ms\":%u,\"edge_stall_ms\":%u,"
                "\"timed_portion_ms\":%u,\"stall_ma\":%u,\"stall_ms\":%u,\"reverse_on_stall\":%s,\"reverse_ms\":%u,"
                "\"max_retries\":%u,\"switch_active_low\":%s,\"debounce_us\":%u,\"sensor_type\":\"%s\","
                "\"com_to_vcc\":%s,\"stop_on_leave\":%s,\"run_on_ms\":%u,\"sensor_blank_ms\":%u,\"max_portions_per_day\":%u,\"gain\":\"%s\",\"current_limit\":%s,\"motor_vbat_min_cell_mv\":%u}",
                c.pwm_permille / 10u, c.ramp_ms, c.edges_per_portion, static_cast<unsigned>(c.portion_timeout_ms),
                c.edge_stall_ms, static_cast<unsigned>(c.timed_portion_ms), c.stall_ma, c.stall_ms,
                c.reverse_on_stall ? "true" : "false", c.reverse_ms, c.max_retries,
                c.switch_active_low ? "true" : "false", static_cast<unsigned>(c.debounce_us),
                sensor_type_name(c.sensor_type), c.com_to_vcc ? "true" : "false", c.stop_on_leave ? "true" : "false",
                c.run_on_ms, c.sensor_blank_ms, c.max_portions_per_day,
                gain_name(c.gain), c.current_limit ? "true" : "false", c.motor_vbat_min_cell_mv);
  return buf;
}

std::optional<uint8_t> parse_feed_now(const std::string &payload) {
  uint32_t n = 0;
  if (!parse_uint(trim(payload), n, MAX_PORTIONS_PER_ENTRY) || n == 0)
    return std::nullopt;
  return static_cast<uint8_t>(n);
}

std::optional<int64_t> parse_pause_until(const std::string &payload, const TimeZone &tz) {
  std::string s = trim(payload);
  std::string lower;
  for (char c : s)
    lower += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  if (lower.empty() || lower == "0" || lower == "none" || lower == "off" || lower == "unknown")
    return int64_t{0};
  // YYYY-MM-DD[ T]HH:MM[:SS]
  if (s.size() != 16 && s.size() != 19)
    return std::nullopt;
  if (s[4] != '-' || s[7] != '-' || (s[10] != ' ' && s[10] != 'T') || s[13] != ':' ||
      (s.size() == 19 && s[16] != ':'))
    return std::nullopt;
  uint32_t y, mo, d, h, mi, sec = 0;
  if (!parse_uint(s.substr(0, 4), y, 9999) || !parse_uint(s.substr(5, 2), mo, 12) ||
      !parse_uint(s.substr(8, 2), d, 31) || !parse_uint(s.substr(11, 2), h, 23) ||
      !parse_uint(s.substr(14, 2), mi, 59) || (s.size() == 19 && !parse_uint(s.substr(17, 2), sec, 59)))
    return std::nullopt;
  if (y < 2020 || mo < 1 || d < 1)
    return std::nullopt;
  const int64_t day = days_from_civil(static_cast<int>(y), mo, d);
  int cy;
  unsigned cm, cd;
  civil_from_days(day, cy, cm, cd);
  if (cm != mo || cd != d)
    return std::nullopt;  // e.g. 31 February
  return local_to_utc(day, static_cast<int>(h * 3600 + mi * 60 + sec), tz);
}

std::optional<bool> parse_on_off(const std::string &payload) {
  std::string s = trim(payload);
  for (auto &c : s)
    c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  if (s == "ON")
    return true;
  if (s == "OFF")
    return false;
  return std::nullopt;
}

std::optional<CalibrateRequest> parse_calibrate(const std::string &payload) {
  CalibrateRequest req;
  const std::string s = trim(payload);
  uint32_t seconds = 0;
  if (parse_uint(s, seconds, 60)) {
    if (seconds == 0)
      return std::nullopt;
    req.run_ms = seconds * 1000;
    return req;
  }
  auto json = parse_flat_json(s);
  if (!json.has_value())
    return std::nullopt;
  for (const auto &kv : *json) {
    double n = 0;
    if (kv.first == "seconds") {
      if (!get_number(kv.second, 1, 60, n))
        return std::nullopt;
      req.run_ms = static_cast<uint32_t>(n * 1000);
    } else if (kv.first == "gain") {
      auto g = kv.second.type == JsonValue::Type::STRING ? parse_gain(kv.second.string) : std::nullopt;
      if (!g.has_value())
        return std::nullopt;
      req.gain = *g;
    } else if (kv.first == "reverse") {
      if (kv.second.type != JsonValue::Type::BOOL)
        return std::nullopt;
      req.reverse = kv.second.boolean;
    } else {
      return std::nullopt;
    }
  }
  return req;
}

OtaDecision decide_ota(const std::string &payload, const std::string &running_md5, uint32_t vbat_load_cell_mv,
                       uint32_t min_cell_mv) {
  OtaDecision d;
  auto json = parse_flat_json(payload);
  if (!json.has_value()) {
    d.error = "invalid JSON";
    return d;
  }
  auto url = json->find("url");
  auto md5 = json->find("md5");
  if (url == json->end() || url->second.type != JsonValue::Type::STRING ||
      (url->second.string.rfind("http://", 0) != 0 && url->second.string.rfind("https://", 0) != 0)) {
    d.error = "url must start with http:// or https://";
    return d;
  }
  if (md5 == json->end() || md5->second.type != JsonValue::Type::STRING || md5->second.string.size() != 32 ||
      !std::all_of(md5->second.string.begin(), md5->second.string.end(),
                   [](char c) { return std::isxdigit(static_cast<unsigned char>(c)); })) {
    d.error = "md5 must be 32 hex characters";
    return d;
  }
  if (json->size() != 2) {
    d.error = "only url and md5 are allowed";
    return d;
  }
  d.url = url->second.string;
  d.md5 = md5->second.string;
  for (auto &c : d.md5)
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  std::string running = running_md5;
  for (auto &c : running)
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  if (d.md5 == running) {
    d.action = OtaAction::SKIP_SAME;
  } else if (vbat_load_cell_mv < min_cell_mv) {
    d.action = OtaAction::SKIP_BATTERY;
  } else {
    d.action = OtaAction::FLASH;
  }
  return d;
}

// ---------------------------------------------------------------------------------------------
// Battery
// ---------------------------------------------------------------------------------------------

uint32_t per_cell_mv(uint32_t pack_mv, uint8_t cells) { return cells == 0 ? pack_mv : pack_mv / cells; }

float battery_percent(uint32_t pack_mv, uint8_t cells, uint32_t empty_cell_mv, uint32_t full_cell_mv) {
  if (full_cell_mv <= empty_cell_mv)
    return 0.0f;
  const float cell = static_cast<float>(pack_mv) / static_cast<float>(cells == 0 ? 1 : cells);
  const float pct = 100.0f * (cell - static_cast<float>(empty_cell_mv)) /
                    static_cast<float>(full_cell_mv - empty_cell_mv);
  return std::clamp(pct, 0.0f, 100.0f);
}

// ---------------------------------------------------------------------------------------------
// Portion runner
// ---------------------------------------------------------------------------------------------

const char *result_name(PortionResult result) {
  switch (result) {
    case PortionResult::RUNNING:
      return "bezig";
    case PortionResult::OK:
      return "ok";
    case PortionResult::NO_ROTATION:
      return "geen_rotatie";
    case PortionResult::STALLED:
      return "vastgelopen";
    case PortionResult::BATTERY_LOW:
      return "batterij_zwak";
  }
  return "onbekend";
}

void PortionRunner::start(const FeederConfig &config, const PortionLimits &limits, uint32_t now_ms) {
  cfg_ = config;
  lim_ = limits;
  state_ = State::RUN;
  result_ = PortionResult::RUNNING;
  start_ms_ = phase_start_ms_ = last_progress_ms_ = last_update_ms_ = now_ms;
  last_edges_ = 0;
  edge_offset_ = 0;
  edges_at_reverse_ = 0;
  over_current_ = false;
  guard_low_ = false;
  guard_permille_ = 1000;
  retries_ = 0;
  run_ms_ = 0;
  peak_ma_ = 0;
  sum_ma_ = 0;
  samples_ = 0;
  min_vbat_mv_ = UINT32_MAX;
}

void PortionRunner::finish_(PortionResult result, uint32_t now_ms) {
  state_ = State::DONE;
  result_ = result;
  run_ms_ = now_ms - start_ms_;
}

MotorCommand PortionRunner::update(uint32_t now_ms, uint32_t current_ma, uint32_t vbat_mv, uint32_t edges) {
  MotorCommand cmd;
  if (state_ == State::DONE) {
    cmd.drive = Drive::BRAKE;
    return cmd;
  }
  const uint32_t dt = now_ms - last_update_ms_;
  last_update_ms_ = now_ms;
  const uint32_t in_phase = now_ms - phase_start_ms_;

  peak_ma_ = std::max(peak_ma_, current_ma);
  sum_ma_ += current_ma;
  samples_++;
  min_vbat_mv_ = std::min(min_vbat_mv_, vbat_mv);

  if (state_ == State::REVERSE) {
    if (in_phase >= cfg_.reverse_ms) {
      state_ = State::RUN;
      phase_start_ms_ = now_ms;
      last_progress_ms_ = now_ms;
      over_current_ = false;
      edge_offset_ += edges - edges_at_reverse_;
    } else {
      cmd.drive = Drive::REVERSE;
      cmd.duty_permille = cfg_.pwm_permille;
      return cmd;
    }
  }

  if (state_ == State::RUN_ON) {
    if (now_ms - phase_start_ms_ >= cfg_.run_on_ms) {
      finish_(PortionResult::OK, now_ms);
      cmd.drive = Drive::BRAKE;
      return cmd;
    }
    cmd.drive = Drive::FORWARD;
    cmd.duty_permille = cfg_.pwm_permille;
    return cmd;
  }

  // Start blanking: the drum starts in its home position (in the slot / on the switch); edges
  // until the sensor_blank_ms after start do not count.
  if (now_ms - start_ms_ < cfg_.sensor_blank_ms)
    edge_offset_ = edges;
  edges = edges >= edge_offset_ ? edges - edge_offset_ : 0;

  // --- portion complete? ---
  if (cfg_.timed_portion_ms > 0) {
    if (now_ms - start_ms_ >= cfg_.timed_portion_ms) {
      finish_(PortionResult::OK, now_ms);
      cmd.drive = Drive::BRAKE;
      return cmd;
    }
  } else {
    if (edges >= cfg_.edges_per_portion) {
      if (cfg_.run_on_ms > 0) {
        state_ = State::RUN_ON;
        phase_start_ms_ = now_ms;
        cmd.drive = Drive::FORWARD;
        cmd.duty_permille = cfg_.pwm_permille;
        return cmd;
      }
      finish_(PortionResult::OK, now_ms);
      cmd.drive = Drive::BRAKE;
      return cmd;
    }
    if (edges != last_edges_) {
      last_edges_ = edges;
      last_progress_ms_ = now_ms;
    }
    if (now_ms - last_progress_ms_ >= cfg_.portion_timeout_ms) {
      finish_(PortionResult::NO_ROTATION, now_ms);
      cmd.drive = Drive::BRAKE;
      return cmd;
    }
  }

  // --- stall detection (ignored during the soft start, inrush is expected there) ---
  // Two sources: motor current above the threshold for stall_ms, or (for encoders with many
  // edges per portion) no edge for edge_stall_ms while the motor should be turning.
  const uint32_t blank_ms = std::max<uint32_t>(cfg_.ramp_ms, 50);
  const bool edge_stall = cfg_.timed_portion_ms == 0 && cfg_.edge_stall_ms > 0 && in_phase >= blank_ms &&
                          now_ms - std::max(last_progress_ms_, phase_start_ms_ + blank_ms) >= cfg_.edge_stall_ms;
  if (edge_stall) {
    if (cfg_.reverse_on_stall && retries_ < cfg_.max_retries) {
      retries_++;
      state_ = State::REVERSE;
      phase_start_ms_ = now_ms;
      over_current_ = false;
      edges_at_reverse_ = edges + edge_offset_;
      cmd.drive = Drive::BRAKE;
      return cmd;
    }
    finish_(PortionResult::STALLED, now_ms);
    cmd.drive = Drive::BRAKE;
    return cmd;
  }
  if (in_phase >= blank_ms && current_ma >= cfg_.stall_ma) {
    if (!over_current_) {
      over_current_ = true;
      over_current_since_ = now_ms;
    } else if (now_ms - over_current_since_ >= cfg_.stall_ms) {
      if (cfg_.reverse_on_stall && retries_ < cfg_.max_retries) {
        retries_++;
        state_ = State::REVERSE;
        edges_at_reverse_ = edges + edge_offset_;
        phase_start_ms_ = now_ms;
        over_current_ = false;
        cmd.drive = Drive::BRAKE;  // one brake step between directions
        return cmd;
      }
      finish_(PortionResult::STALLED, now_ms);
      cmd.drive = Drive::BRAKE;
      return cmd;
    }
  } else {
    over_current_ = false;
  }

  // --- battery guard: back off the duty when the pack sags, give up if that does not help ---
  if (vbat_mv < lim_.battery_guard_mv) {
    const uint32_t step = std::max<uint32_t>(1, dt) * 2;  // 2 permille per ms
    guard_permille_ = static_cast<uint16_t>(guard_permille_ > step ? guard_permille_ - step : 0);
    if (!guard_low_) {
      guard_low_ = true;
      guard_low_since_ = now_ms;
    }
  } else {
    guard_low_ = false;
    if (vbat_mv >= lim_.battery_guard_mv + lim_.battery_hysteresis_mv)
      guard_permille_ = static_cast<uint16_t>(std::min<uint32_t>(1000, guard_permille_ + std::max<uint32_t>(1, dt)));
  }

  uint32_t duty = cfg_.pwm_permille;
  if (cfg_.ramp_ms > 0 && in_phase < cfg_.ramp_ms)
    duty = duty * std::max<uint32_t>(in_phase, 1) / cfg_.ramp_ms;
  duty = duty * guard_permille_ / 1000;

  // Only give up on the battery after the soft start: during the ramp a low duty is expected.
  const bool past_ramp = in_phase >= cfg_.ramp_ms;
  if (guard_low_ && past_ramp && duty < lim_.min_duty_permille &&
      now_ms - guard_low_since_ >= lim_.battery_giveup_ms) {
    finish_(PortionResult::BATTERY_LOW, now_ms);
    cmd.drive = Drive::BRAKE;
    return cmd;
  }

  cmd.drive = Drive::FORWARD;
  cmd.duty_permille = static_cast<uint16_t>(duty);
  return cmd;
}

}  // namespace feeder_core
