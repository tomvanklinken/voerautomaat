// Host unit tests for feeder_core (no ESPHome). Build and run with ./run_tests.sh.
// Minimal test harness: plain asserts with a counter, no external framework.
#include "../components/feeder/feeder_core.h"

#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

using namespace feeder_core;

namespace {

int g_checks = 0;
int g_failures = 0;
const char *g_current = "";

#define CHECK(cond)                                                                    \
  do {                                                                                 \
    g_checks++;                                                                        \
    if (!(cond)) {                                                                     \
      g_failures++;                                                                    \
      std::printf("  FAIL %s:%d [%s] %s\n", __FILE__, __LINE__, g_current, #cond);     \
    }                                                                                  \
  } while (0)

#define CHECK_EQ(a, b)                                                                 \
  do {                                                                                 \
    g_checks++;                                                                        \
    auto _va = (a);                                                                    \
    auto _vb = (b);                                                                    \
    if (!(_va == _vb)) {                                                               \
      g_failures++;                                                                    \
      std::printf("  FAIL %s:%d [%s] %s == %s (%lld vs %lld)\n", __FILE__, __LINE__,   \
                  g_current, #a, #b, (long long) _va, (long long) _vb);                \
    }                                                                                  \
  } while (0)

#define CHECK_STR(a, b)                                                                \
  do {                                                                                 \
    g_checks++;                                                                        \
    std::string _va = (a);                                                             \
    std::string _vb = (b);                                                             \
    if (_va != _vb) {                                                                  \
      g_failures++;                                                                    \
      std::printf("  FAIL %s:%d [%s] \"%s\" != \"%s\"\n", __FILE__, __LINE__,          \
                  g_current, _va.c_str(), _vb.c_str());                                \
    }                                                                                  \
  } while (0)

struct TestCase {
  const char *name;
  std::function<void()> fn;
};
std::vector<TestCase> &registry() {
  static std::vector<TestCase> r;
  return r;
}
struct Register {
  Register(const char *n, std::function<void()> f) { registry().push_back({n, std::move(f)}); }
};
#define TEST(name)                                     \
  static void name();                                  \
  static Register reg_##name(#name, name);             \
  static void name()

const TimeZone AMS = *parse_posix_tz("CET-1CEST,M3.5.0,M10.5.0/3");

int64_t utc(int y, unsigned mo, unsigned d, int h, int mi, int s = 0) {
  return days_from_civil(y, mo, d) * 86400 + h * 3600 + mi * 60 + s;
}

// Local wall time in Amsterdam -> UTC.
int64_t ams(int y, unsigned mo, unsigned d, int h, int mi) {
  return local_to_utc(days_from_civil(y, mo, d), h * 3600 + mi * 60, AMS);
}

Schedule sched(const std::string &text) {
  ParseResult r = parse_schedule(text);
  if (!r.ok)
    std::printf("  schedule '%s' did not parse: %s\n", text.c_str(), r.error.c_str());
  return r.schedule;
}

}  // namespace

// ------------------------------------------------------------------ schedule parsing

TEST(schedule_happy_path_cat) {
  ParseResult r = parse_schedule("07:00,2;12:30,1;18:00,2;22:30,1");
  CHECK(r.ok);
  CHECK_EQ(r.schedule.entries.size(), 4u);
  CHECK_EQ(r.schedule.entries[1].hour, 12);
  CHECK_EQ(r.schedule.entries[1].minute, 30);
  CHECK_EQ(r.schedule.entries[0].portions, 2);
  CHECK(r.schedule.entries[0].rule == DayRule::DAILY);
}

TEST(schedule_fish_every_n_and_weekdays) {
  ParseResult a = parse_schedule("09:00,1,/2");
  CHECK(a.ok);
  CHECK(a.schedule.entries[0].rule == DayRule::EVERY_N);
  CHECK_EQ(a.schedule.entries[0].every_n, 2);
  ParseResult b = parse_schedule("09:00,1,1356");
  CHECK(b.ok);
  CHECK(b.schedule.entries[0].rule == DayRule::WEEKDAYS);
  CHECK_EQ(b.schedule.entries[0].weekday_mask, (1 << 1) | (1 << 3) | (1 << 5) | (1 << 6));
  ParseResult c = parse_schedule("09:00,1,/3+2");
  CHECK(c.ok);
  CHECK_EQ(c.schedule.entries[0].offset, 2);
  ParseResult d = parse_schedule("09:00,1,/1");
  CHECK(d.ok);
  CHECK(d.schedule.entries[0].rule == DayRule::DAILY);
}

TEST(schedule_whitespace_sorting_and_format) {
  ParseResult r = parse_schedule(" 18:00 , 2 ; 7:05,1 ; 09:00,1,/2+1 ; 10:00,1,61;");
  CHECK(r.ok);
  CHECK_STR(format_schedule(r.schedule), "07:05,1;09:00,1,/2+1;10:00,1,16;18:00,2");
}

TEST(schedule_empty_is_valid) {
  ParseResult r = parse_schedule("");
  CHECK(r.ok);
  CHECK(r.schedule.entries.empty());
  CHECK(parse_schedule("   ").ok);
}

TEST(schedule_invalid_input) {
  const char *bad[] = {"25:00,1",     "07:60,1",       "7:5,1",          "07:00",         "07:00,0",
                       "07:00,21",    "07:00,1,8",     "07:00,1,113",    "07:00,1,/0",    "07:00,1,/2+2",
                       "07:00,1,/61", "07:00,1,x",     "abc",            "07:00,1,2,3",   ";",
                       "07:00,-1",    "07:00,1,/2+",   "0700,1",         "07:00,1,12345678"};
  for (const char *b : bad) {
    ParseResult r = parse_schedule(b);
    if (r.ok)
      std::printf("  unexpectedly valid: %s\n", b);
    CHECK(!r.ok);
    CHECK(!r.error.empty());
  }
  ParseResult nine = parse_schedule("01:00,1;02:00,1;03:00,1;04:00,1;05:00,1;06:00,1;07:00,1;08:00,1;09:00,1");
  CHECK(!nine.ok);
  CHECK(parse_schedule("01:00,1;02:00,1;03:00,1;04:00,1;05:00,1;06:00,1;07:00,1;08:00,1").ok);
}

// ------------------------------------------------------------------ calendar / time zone

TEST(calendar_roundtrip) {
  CHECK_EQ(days_from_civil(1970, 1, 1), 0);
  CHECK_EQ(days_from_civil(2000, 3, 1), 11017);
  for (int64_t d = -1000; d < 30000; d += 37) {
    int y;
    unsigned m, dd;
    civil_from_days(d, y, m, dd);
    CHECK_EQ(days_from_civil(y, m, dd), d);
  }
  CHECK_EQ(iso_weekday_from_days(days_from_civil(2026, 11, 28)), 6);  // Saturday
  CHECK_EQ(iso_weekday_from_days(days_from_civil(2026, 11, 30)), 1);  // Monday
}

TEST(tz_parse) {
  auto tz = parse_posix_tz("CET-1CEST,M3.5.0,M10.5.0/3");
  CHECK(tz.has_value());
  CHECK_EQ(tz->std_offset_s, 3600);
  CHECK_EQ(tz->dst_offset_s, 7200);
  CHECK_EQ(tz->end.time_s, 3 * 3600);
  auto u = parse_posix_tz("UTC0");
  CHECK(u.has_value());
  CHECK(!u->has_dst);
  auto ny = parse_posix_tz("EST5EDT,M3.2.0,M11.1.0");
  CHECK(ny.has_value());
  CHECK_EQ(ny->std_offset_s, -5 * 3600);
  CHECK(!parse_posix_tz("").has_value());
  CHECK(!parse_posix_tz("CET").has_value());
  CHECK(!parse_posix_tz("CET-1CEST").has_value());
  CHECK(!parse_posix_tz("CET-1CEST,J60,M10.5.0").has_value());
  CHECK(!parse_posix_tz("CET-1CEST,M13.5.0,M10.5.0").has_value());
}

TEST(tz_transitions_amsterdam_2026) {
  // DST starts 2026-03-29 01:00Z, ends 2026-10-25 01:00Z.
  CHECK_EQ(utc_offset_at(utc(2026, 3, 29, 0, 59, 59), AMS), 3600);
  CHECK_EQ(utc_offset_at(utc(2026, 3, 29, 1, 0, 0), AMS), 7200);
  CHECK_EQ(utc_offset_at(utc(2026, 10, 25, 0, 59, 59), AMS), 7200);
  CHECK_EQ(utc_offset_at(utc(2026, 10, 25, 1, 0, 0), AMS), 3600);
  LocalTime lt = to_local(utc(2026, 7, 1, 10, 0), AMS);
  CHECK_EQ(lt.hour, 12);
  CHECK(lt.dst);
  LocalTime nye = to_local(utc(2026, 12, 31, 23, 30), AMS);
  CHECK_EQ(nye.year, 2027);
  CHECK_EQ(nye.month, 1);
  CHECK_EQ(nye.day, 1);
  CHECK_EQ(nye.hour, 0);
}

TEST(tz_southern_hemisphere) {
  auto syd = parse_posix_tz("AEST-10AEDT,M10.1.0,M4.1.0/3");
  CHECK(syd.has_value());
  CHECK_EQ(utc_offset_at(utc(2026, 1, 15, 0, 0), *syd), 11 * 3600);
  CHECK_EQ(utc_offset_at(utc(2026, 7, 15, 0, 0), *syd), 10 * 3600);
}

// ------------------------------------------------------------------ next feed

TEST(next_feed_happy_path) {
  Schedule s = sched("07:00,2;12:30,1;18:00,2;22:30,1");
  auto n = next_feed_after(s, AMS, ams(2026, 11, 28, 8, 0), 0);
  CHECK(n.has_value());
  CHECK_EQ(n->utc, ams(2026, 11, 28, 12, 30));
  CHECK_EQ(n->portions, 1);
  // Exactly at a feed time: the next one, not the same one.
  auto m = next_feed_after(s, AMS, ams(2026, 11, 28, 12, 30), 0);
  CHECK_EQ(m->utc, ams(2026, 11, 28, 18, 0));
  CHECK(!next_feed_after(Schedule{}, AMS, ams(2026, 11, 28, 8, 0), 0).has_value());
}

TEST(next_feed_midnight) {
  Schedule s = sched("00:00,1;23:59,1");
  auto a = next_feed_after(s, AMS, ams(2026, 11, 28, 23, 58), 0);
  CHECK_EQ(a->utc, ams(2026, 11, 28, 23, 59));
  auto b = next_feed_after(s, AMS, ams(2026, 11, 28, 23, 59), 0);
  CHECK_EQ(b->utc, ams(2026, 11, 29, 0, 0));
  // Local midnight is 23:00 UTC in winter: the day must be the local day.
  CHECK_EQ(b->utc, utc(2026, 11, 28, 23, 0));
  // Year boundary.
  auto c = next_feed_after(sched("00:00,1"), AMS, ams(2026, 12, 31, 12, 0), 0);
  CHECK_EQ(c->utc, ams(2027, 1, 1, 0, 0));
}

TEST(next_feed_dst_spring_gap) {
  // 2026-03-29 02:30 does not exist in Amsterdam; the feed moves to 03:30 CEST (01:30Z).
  Schedule s = sched("02:30,1");
  auto n = next_feed_after(s, AMS, ams(2026, 3, 28, 12, 0), 0);
  CHECK_EQ(n->utc, utc(2026, 3, 29, 1, 30));
  CHECK_EQ(to_local(n->utc, AMS).hour, 3);
  // Daily 07:00 keeps local time across the change: 06:00Z before, 05:00Z after.
  Schedule d = sched("07:00,1");
  CHECK_EQ(next_feed_after(d, AMS, utc(2026, 3, 28, 0, 0), 0)->utc, utc(2026, 3, 28, 6, 0));
  CHECK_EQ(next_feed_after(d, AMS, utc(2026, 3, 29, 0, 0), 0)->utc, utc(2026, 3, 29, 5, 0));
}

TEST(next_feed_dst_autumn_overlap_feeds_once) {
  // 2026-10-25 02:30 happens twice (00:30Z CEST and 01:30Z CET): feed only at the first one.
  Schedule s = sched("02:30,1");
  auto n = next_feed_after(s, AMS, ams(2026, 10, 24, 12, 0), 0);
  CHECK_EQ(n->utc, utc(2026, 10, 25, 0, 30));
  auto after = next_feed_after(s, AMS, n->utc, 0);
  CHECK_EQ(after->utc, ams(2026, 10, 26, 2, 30));
  auto due = due_feeds(s, AMS, utc(2026, 10, 24, 12, 0), utc(2026, 10, 25, 6, 0), 24 * 3600, 0);
  CHECK_EQ(due.size(), 1u);
}

TEST(next_feed_two_entries_in_gap_merge) {
  Schedule s = sched("02:00,1;02:30,2");
  auto due = due_feeds(s, AMS, utc(2026, 3, 28, 12, 0), utc(2026, 3, 29, 6, 0), 24 * 3600, 0);
  // 02:00 -> 03:00 CEST and 02:30 -> 03:30 CEST are different instants; both stay.
  CHECK_EQ(due.size(), 2u);
}

TEST(next_feed_every_n_days) {
  Schedule s = sched("09:00,1,/2");
  auto a = next_feed_after(s, AMS, ams(2026, 11, 28, 10, 0), 0);
  auto b = next_feed_after(s, AMS, a->utc, 0);
  auto c = next_feed_after(s, AMS, b->utc, 0);
  CHECK_EQ(b->utc - a->utc, 2 * 86400);
  CHECK_EQ(c->utc - b->utc, 2 * 86400);
  // Phase: local day number even.
  CHECK_EQ(to_local(a->utc, AMS).day_number % 2, 0);
  // Offset +1 moves to the odd days.
  auto o = next_feed_after(sched("09:00,1,/2+1"), AMS, ams(2026, 11, 28, 10, 0), 0);
  CHECK_EQ(to_local(o->utc, AMS).day_number % 2, 1);
  // Across a DST change every-N stays on local 09:00.
  Schedule t = sched("09:00,1,/3");
  int64_t at = utc(2026, 3, 20, 0, 0);
  for (int i = 0; i < 6; i++) {
    auto ev = next_feed_after(t, AMS, at, 0);
    CHECK_EQ(to_local(ev->utc, AMS).hour, 9);
    at = ev->utc;
  }
}

TEST(next_feed_weekdays) {
  Schedule s = sched("09:00,1,1356");  // Mon, Wed, Fri, Sat
  // 2026-11-28 is a Saturday; after its feed the next is Monday 30th.
  auto a = next_feed_after(s, AMS, ams(2026, 11, 28, 9, 0), 0);
  CHECK_EQ(a->utc, ams(2026, 11, 30, 9, 0));
  auto b = next_feed_after(s, AMS, a->utc, 0);
  CHECK_EQ(b->utc, ams(2026, 12, 2, 9, 0));
  auto sunday = next_feed_after(sched("09:00,1,7"), AMS, ams(2026, 11, 28, 9, 0), 0);
  CHECK_EQ(sunday->utc, ams(2026, 11, 29, 9, 0));
}

TEST(pause) {
  Schedule s = sched("07:00,1;18:00,1");
  const int64_t pause = ams(2026, 12, 24, 18, 0);
  auto n = next_feed_after(s, AMS, ams(2026, 12, 20, 8, 0), pause);
  // A feed exactly at the end of the pause is allowed.
  CHECK_EQ(n->utc, pause);
  auto m = next_feed_after(s, AMS, ams(2026, 12, 20, 8, 0), pause + 60);
  CHECK_EQ(m->utc, ams(2026, 12, 25, 7, 0));
  // A pause in the past has no effect.
  auto p = next_feed_after(s, AMS, ams(2026, 12, 26, 8, 0), pause);
  CHECK_EQ(p->utc, ams(2026, 12, 26, 18, 0));
  // due_feeds skips paused feeds.
  auto due = due_feeds(s, AMS, ams(2026, 12, 21, 0, 0), ams(2026, 12, 21, 19, 0), 86400, pause);
  CHECK(due.empty());
}

// ------------------------------------------------------------------ due feeds / wake planning

TEST(due_feeds_window) {
  Schedule s = sched("07:00,2;12:30,1");
  // Woke at 07:00:01, last done yesterday: one feed due.
  auto a = due_feeds(s, AMS, ams(2026, 11, 27, 12, 30), ams(2026, 11, 28, 7, 0) + 1, 3600, 0);
  CHECK_EQ(a.size(), 1u);
  CHECK_EQ(a[0].portions, 2);
  // Too late (clock restored hours later): nothing, overfeeding is worse than missing.
  auto b = due_feeds(s, AMS, ams(2026, 11, 27, 12, 30), ams(2026, 11, 28, 14, 0), 3600, 0);
  CHECK_EQ(b.size(), 0u);
  // Larger window catches both, oldest first.
  auto c = due_feeds(s, AMS, ams(2026, 11, 27, 12, 30), ams(2026, 11, 28, 14, 0), 8 * 3600, 0);
  CHECK_EQ(c.size(), 2u);
  CHECK(c[0].utc < c[1].utc);
}

TEST(due_feeds_not_repeated_after_reset) {
  // The firmware stores last_done = event time before starting the motor. After a brownout reset
  // halfway through, the same event must not come back.
  Schedule s = sched("07:00,2");
  const int64_t ev = ams(2026, 11, 28, 7, 0);
  auto again = due_feeds(s, AMS, ev, ev + 20, 3600, 0);
  CHECK(again.empty());
  CHECK(due_feeds(s, AMS, ev, ev, 3600, 0).empty());
}

TEST(cap_portions_daily_max) {
  CHECK_EQ(cap_portions(2, 0, 10), 2);
  CHECK_EQ(cap_portions(5, 8, 10), 2);
  CHECK_EQ(cap_portions(1, 10, 10), 0);
  CHECK_EQ(cap_portions(1, 12, 10), 0);
}

TEST(plan_wake_rules) {
  const int64_t now = ams(2026, 11, 28, 8, 0);
  FeedEvent soon{ams(2026, 11, 28, 12, 30), 1, 0};
  WakePlan a = plan_wake(now, soon, now - 3600, 24 * 3600);
  CHECK(a.reason == WakeReason::FEED);
  CHECK_EQ(a.wake_utc, soon.utc);
  // Sync due before the next feed (fish, every 2 days).
  FeedEvent later{now + 40 * 3600, 1, 0};
  WakePlan b = plan_wake(now, later, now - 20 * 3600, 24 * 3600);
  CHECK(b.reason == WakeReason::SYNC);
  CHECK_EQ(b.wake_utc, now + 4 * 3600);
  // No schedule: only the daily sync.
  WakePlan c = plan_wake(now, std::nullopt, now, 24 * 3600);
  CHECK_EQ(c.wake_utc, now + 24 * 3600);
  // Overdue sync: never sleep less than the minimum.
  WakePlan d = plan_wake(now, std::nullopt, now - 48 * 3600, 24 * 3600, 5);
  CHECK_EQ(d.wake_utc, now + 5);
}

TEST(clock_retry_backoff) {
  CHECK_EQ(clock_retry_delay_s(0), 60u);
  CHECK_EQ(clock_retry_delay_s(1), 300u);
  CHECK_EQ(clock_retry_delay_s(2), 1800u);
  CHECK_EQ(clock_retry_delay_s(3), 3600u);
  CHECK_EQ(clock_retry_delay_s(50), 3600u);
  CHECK(!clock_valid(0));
  CHECK(!clock_valid(utc(2024, 12, 31, 23, 59)));
  CHECK(clock_valid(utc(2026, 11, 28, 0, 0)));
}

// ------------------------------------------------------------------ retained messages

TEST(topics) {
  const std::string p = "voerautomaat/kat/set/";
  CHECK(classify_topic(p, p + "schedule") == Topic::SCHEDULE);
  CHECK(classify_topic(p, p + "feed_now") == Topic::FEED_NOW);
  CHECK(classify_topic(p, p + "ota_mode") == Topic::OTA_MODE);
  CHECK(classify_topic(p, p + "ota") == Topic::OTA);
  CHECK(classify_topic(p, p + "nonsense") == Topic::UNKNOWN);
  CHECK(classify_topic(p, "voerautomaat/vis/set/schedule") == Topic::UNKNOWN);
  CHECK(classify_topic(p, p) == Topic::UNKNOWN);
  CHECK(is_one_shot(Topic::FEED_NOW));
  CHECK(is_one_shot(Topic::CALIBRATE));
  CHECK(is_one_shot(Topic::OTA));
  CHECK(!is_one_shot(Topic::SCHEDULE));
  CHECK(!is_one_shot(Topic::OTA_MODE));
  CHECK(!is_one_shot(Topic::PAUSE_UNTIL));
}

TEST(retained_persistent_rules) {
  const std::string v = "07:00,2;18:00,2";
  // New valid value: store.
  CHECK(classify_message(Topic::SCHEDULE, v, 0, "").kind == InboxKind::STORE);
  // Same value as stored (checksum match): no NVS write.
  CHECK(classify_message(Topic::SCHEDULE, v, crc32(v), "").kind == InboxKind::IGNORE);
  // Invalid value: keep the old one, report.
  InboxAction r = classify_message(Topic::SCHEDULE, "25:00,1", 0, validate_payload(Topic::SCHEDULE, "25:00,1", AMS));
  CHECK(r.kind == InboxKind::REJECT);
  CHECK(!r.error.empty());
  // Empty retained message (deleted on the broker): keep the stored value.
  CHECK(classify_message(Topic::SCHEDULE, "", crc32(v), "").kind == InboxKind::IGNORE);
  CHECK(classify_message(Topic::CONFIG, "  ", 0, "").kind == InboxKind::IGNORE);
}

TEST(retained_one_shot_rules) {
  // Valid one-shot: clear the retained message first, then execute.
  CHECK(classify_message(Topic::FEED_NOW, "2", 0, validate_payload(Topic::FEED_NOW, "2", AMS)).kind ==
        InboxKind::CLEAR_THEN_EXECUTE);
  // Already cleared: nothing to do (this is what comes back after our own clear).
  CHECK(classify_message(Topic::FEED_NOW, "", 0, "").kind == InboxKind::IGNORE);
  // Invalid one-shot: clear it anyway so it is not retried forever.
  InboxAction r = classify_message(Topic::FEED_NOW, "99", 0, validate_payload(Topic::FEED_NOW, "99", AMS));
  CHECK(r.kind == InboxKind::CLEAR_ONLY);
  // The checksum is irrelevant for one-shots: the same command twice runs twice.
  CHECK(classify_message(Topic::FEED_NOW, "1", crc32("1"), "").kind == InboxKind::CLEAR_THEN_EXECUTE);
  CHECK(classify_message(Topic::UNKNOWN, "1", 0, "").kind == InboxKind::IGNORE);
}

TEST(validate_payloads) {
  CHECK_STR(validate_payload(Topic::SCHEDULE, "07:00,1", AMS), "");
  CHECK_STR(validate_payload(Topic::CONFIG, "{\"pwm\":70}", AMS), "");
  CHECK(!validate_payload(Topic::CONFIG, "{\"pwm\":7}", AMS).empty());
  CHECK_STR(validate_payload(Topic::PAUSE_UNTIL, "2026-12-24 18:00:00", AMS), "");
  CHECK(!validate_payload(Topic::PAUSE_UNTIL, "morgen", AMS).empty());
  CHECK_STR(validate_payload(Topic::OTA_MODE, "on", AMS), "");
  CHECK(!validate_payload(Topic::OTA_MODE, "maybe", AMS).empty());
  CHECK_STR(validate_payload(Topic::CALIBRATE, "5", AMS), "");
  CHECK_STR(validate_payload(Topic::OTA, "{\"url\":\"http://h/f.bin\",\"md5\":\"0123456789abcdef0123456789abcdef\"}", AMS), "");
  CHECK(!validate_payload(Topic::OTA, "{\"url\":\"ftp://h\"}", AMS).empty());
}

TEST(sync_marker) {
  SyncTracker t;
  CHECK(!t.on_marker("abc"));  // not started
  t.start("n-123");
  CHECK(!t.done());
  CHECK(!t.on_marker("n-122"));  // stale marker of an earlier session
  CHECK(t.on_marker("n-123"));
  CHECK(t.done());
  t.start("n-124");
  CHECK(!t.done());
}

TEST(crc32_known_vector) {
  CHECK_EQ(crc32("123456789"), 0xCBF43926u);
  CHECK_STR(checksum_hex(0xCBF43926u), "cbf43926");
  CHECK_EQ(crc32(""), 0u);
}

// ------------------------------------------------------------------ payload parsers

TEST(json_parser) {
  auto j = parse_flat_json(" { \"a\" : 1.5 , \"b\":true, \"c\":\"x\\\"y\", \"d\":null } ");
  CHECK(j.has_value());
  CHECK(j->at("a").number == 1.5);
  CHECK(j->at("b").boolean);
  CHECK_STR(j->at("c").string, "x\"y");
  CHECK(j->at("d").type == JsonValue::Type::NUL);
  CHECK(parse_flat_json("{}").has_value());
  const char *bad[] = {"", "[]", "{", "{\"a\":}", "{\"a\":1,}", "{\"a\":{\"b\":1}}", "{\"a\":1} x",
                       "{\"a\":1,\"a\":2}", "{a:1}"};
  for (const char *b : bad)
    CHECK(!parse_flat_json(b).has_value());
}

TEST(config_apply) {
  FeederConfig c;
  CHECK_STR(apply_config_json("{\"pwm\":60,\"edges_per_portion\":2,\"gain\":\"mid\",\"reverse_on_stall\":false}", c),
            "");
  CHECK_EQ(c.pwm_permille, 600);
  CHECK_EQ(c.edges_per_portion, 2);
  CHECK(c.gain == Gain::MID_GAIN);
  CHECK(!c.reverse_on_stall);
  // Errors leave the config untouched.
  FeederConfig before = c;
  CHECK(!apply_config_json("{\"pwm\":50,\"bogus\":1}", c).empty());
  CHECK_EQ(c.pwm_permille, before.pwm_permille);
  CHECK(!apply_config_json("{\"stall_ma\":5000}", c).empty());
  CHECK(!apply_config_json("{\"pwm\":55.5}", c).empty());
  CHECK(!apply_config_json("{\"gain\":\"huge\"}", c).empty());
  CHECK(!apply_config_json("{\"reverse_on_stall\":1}", c).empty());
  CHECK(!apply_config_json("not json", c).empty());
  // Round trip.
  FeederConfig d;
  CHECK_STR(apply_config_json(config_to_json(c), d), "");
  CHECK_STR(config_to_json(d), config_to_json(c));
}

TEST(feed_now_and_on_off) {
  CHECK_EQ(*parse_feed_now("1"), 1);
  CHECK_EQ(*parse_feed_now(" 20 "), 20);
  CHECK(!parse_feed_now("0").has_value());
  CHECK(!parse_feed_now("21").has_value());
  CHECK(!parse_feed_now("-1").has_value());
  CHECK(!parse_feed_now("1.5").has_value());
  CHECK(*parse_on_off("ON"));
  CHECK(!*parse_on_off("off"));
  CHECK(!parse_on_off("1").has_value());
}

TEST(pause_until_parse) {
  CHECK_EQ(*parse_pause_until("", AMS), 0);
  CHECK_EQ(*parse_pause_until("none", AMS), 0);
  CHECK_EQ(*parse_pause_until("unknown", AMS), 0);
  CHECK_EQ(*parse_pause_until("2026-12-24 18:00:00", AMS), utc(2026, 12, 24, 17, 0));
  CHECK_EQ(*parse_pause_until("2026-07-01T12:00", AMS), utc(2026, 7, 1, 10, 0));
  CHECK(!parse_pause_until("2026-02-30 12:00", AMS).has_value());
  CHECK(!parse_pause_until("2026-12-24", AMS).has_value());
  CHECK(!parse_pause_until("24-12-2026 18:00", AMS).has_value());
}

TEST(calibrate_parse) {
  CHECK_EQ(parse_calibrate("5")->run_ms, 5000u);
  auto j = parse_calibrate("{\"seconds\":3,\"gain\":\"high\",\"reverse\":true}");
  CHECK(j.has_value());
  CHECK_EQ(j->run_ms, 3000u);
  CHECK(j->gain == Gain::HIGH_GAIN);
  CHECK(j->reverse);
  CHECK(!parse_calibrate("0").has_value());
  CHECK(!parse_calibrate("61").has_value());
  CHECK(!parse_calibrate("{\"seconds\":3,\"x\":1}").has_value());
}

TEST(ota_decision) {
  const std::string md5 = "0123456789ABCDEF0123456789abcdef";
  const std::string p = "{\"url\":\"http://10.0.0.5/kat.bin\",\"md5\":\"" + md5 + "\"}";
  CHECK(decide_ota(p, "0123456789abcdef0123456789abcdef", 1400, 1200).action == OtaAction::SKIP_SAME);
  CHECK(decide_ota(p, "ffffffffffffffffffffffffffffffff", 1100, 1200).action == OtaAction::SKIP_BATTERY);
  OtaDecision f = decide_ota(p, "ffffffffffffffffffffffffffffffff", 1300, 1200);
  CHECK(f.action == OtaAction::FLASH);
  CHECK_STR(f.md5, "0123456789abcdef0123456789abcdef");
  CHECK_STR(f.url, "http://10.0.0.5/kat.bin");
  CHECK(decide_ota("{\"url\":\"file:///x\",\"md5\":\"" + md5 + "\"}", "", 2000, 0).action == OtaAction::INVALID);
  CHECK(decide_ota("{\"url\":\"http://x\",\"md5\":\"123\"}", "", 2000, 0).action == OtaAction::INVALID);
  CHECK(decide_ota("{\"url\":\"http://x\",\"md5\":\"" + md5 + "\",\"x\":1}", "", 2000, 0).action ==
        OtaAction::INVALID);
}

TEST(battery_per_cell) {
  CHECK_EQ(per_cell_mv(4500, 3), 1500u);
  CHECK_EQ(per_cell_mv(6000, 4), 1500u);
  CHECK(battery_percent(4650, 3, 1050, 1550) == 100.0f);
  CHECK(battery_percent(3150, 3, 1050, 1550) == 0.0f);
  CHECK(battery_percent(1000, 3, 1050, 1550) == 0.0f);
  float half3 = battery_percent(3 * 1300, 3, 1050, 1550);
  float half4 = battery_percent(4 * 1300, 4, 1050, 1550);
  CHECK(half3 > 49.9f && half3 < 50.1f);
  CHECK(half3 == half4);  // same per-cell voltage, same percentage
}

// ------------------------------------------------------------------ portion runner

namespace {

struct Sim {
  PortionRunner r;
  uint32_t t{0};
  MotorCommand last;
  void start(const FeederConfig &c, const PortionLimits &l = PortionLimits{}) {
    t = 0;
    r.start(c, l, t);
  }
  // Runs in 5 ms steps until done or `max_ms`; the callbacks give current, voltage and edges.
  void run(uint32_t max_ms, const std::function<uint32_t(uint32_t)> &current,
           const std::function<uint32_t(uint32_t)> &vbat, const std::function<uint32_t(uint32_t)> &edges) {
    for (uint32_t end = t + max_ms; t <= end && r.result() == PortionResult::RUNNING; t += 5)
      last = r.update(t, current(t), vbat(t), edges(t));
  }
};

}  // namespace

TEST(runner_ok_by_edges_with_soft_start) {
  FeederConfig c;
  c.pwm_permille = 800;
  c.ramp_ms = 200;
  c.edges_per_portion = 2;
  Sim s;
  s.start(c);
  MotorCommand first = s.r.update(5, 100, 4500, 0);
  CHECK(first.drive == Drive::FORWARD);
  CHECK(first.duty_permille < 100);  // ramping
  s.t = 10;
  s.run(5000, [](uint32_t) { return 250u; }, [](uint32_t) { return 4500u; },
        [](uint32_t t) { return t / 1000; });
  CHECK(s.r.result() == PortionResult::OK);
  CHECK(s.last.drive == Drive::BRAKE);
  CHECK(s.r.run_ms() >= 2000 && s.r.run_ms() < 2100);
  CHECK_EQ(s.r.peak_ma(), 250u);
}

TEST(runner_full_duty_after_ramp) {
  FeederConfig c;
  c.pwm_permille = 700;
  c.ramp_ms = 100;
  Sim s;
  s.start(c);
  MotorCommand m;
  for (uint32_t t = 5; t <= 300; t += 5)
    m = s.r.update(t, 100, 4500, 0);
  CHECK_EQ(m.duty_permille, 700);
}

TEST(runner_no_rotation) {
  FeederConfig c;
  c.portion_timeout_ms = 3000;
  Sim s;
  s.start(c);
  s.run(10000, [](uint32_t) { return 200u; }, [](uint32_t) { return 4500u; }, [](uint32_t) { return 0u; });
  CHECK(s.r.result() == PortionResult::NO_ROTATION);
  CHECK(s.r.run_ms() >= 3000 && s.r.run_ms() < 3100);
}

TEST(runner_stall_reverse_then_stalled) {
  FeederConfig c;
  c.stall_ma = 600;
  c.stall_ms = 300;
  c.max_retries = 2;
  c.reverse_ms = 400;
  c.portion_timeout_ms = 20000;
  Sim s;
  s.start(c);
  bool saw_reverse = false;
  for (s.t = 5; s.t < 20000 && s.r.result() == PortionResult::RUNNING; s.t += 5) {
    MotorCommand m = s.r.update(s.t, 1200, 4500, 0);
    saw_reverse |= m.drive == Drive::REVERSE;
  }
  CHECK(saw_reverse);
  CHECK(s.r.result() == PortionResult::STALLED);
  CHECK_EQ(s.r.retries(), 2);
}

TEST(runner_stall_recovers_after_reverse) {
  FeederConfig c;
  c.stall_ma = 600;
  c.stall_ms = 300;
  c.edges_per_portion = 1;
  Sim s;
  s.start(c);
  // Jammed for the first second, then it turns and the switch flips at 3 s.
  s.run(10000, [](uint32_t t) { return t < 1000 ? 1200u : 300u; }, [](uint32_t) { return 4500u; },
        [](uint32_t t) { return t >= 3000 ? 1u : 0u; });
  CHECK(s.r.result() == PortionResult::OK);
  CHECK_EQ(s.r.retries(), 1);
}

TEST(runner_edges_while_reversing_do_not_count) {
  FeederConfig c;
  c.stall_ma = 600;
  c.stall_ms = 100;
  c.ramp_ms = 50;
  c.edges_per_portion = 1;
  c.reverse_ms = 400;
  c.portion_timeout_ms = 3000;
  Sim s;
  s.start(c);
  // Stall at once; while reversing (t ~ 150..550 ms) the switch flips; afterwards nothing.
  s.run(10000, [](uint32_t t) { return t < 160 ? 1200u : 200u; }, [](uint32_t) { return 4500u; },
        [](uint32_t t) { return t >= 300 ? 1u : 0u; });
  CHECK(s.r.result() == PortionResult::NO_ROTATION);
}

TEST(runner_no_stall_during_inrush) {
  FeederConfig c;
  c.ramp_ms = 300;
  c.stall_ma = 600;
  c.stall_ms = 100;
  c.edges_per_portion = 1;
  Sim s;
  s.start(c);
  // 1.2 A inrush for 250 ms (inside the ramp) must not count as a stall.
  s.run(5000, [](uint32_t t) { return t < 250 ? 1200u : 300u; }, [](uint32_t) { return 4500u; },
        [](uint32_t t) { return t >= 1500 ? 1u : 0u; });
  CHECK(s.r.result() == PortionResult::OK);
  CHECK_EQ(s.r.retries(), 0);
}

TEST(runner_timed_portion) {
  FeederConfig c;
  c.timed_portion_ms = 1500;
  Sim s;
  s.start(c);
  s.run(5000, [](uint32_t) { return 200u; }, [](uint32_t) { return 4500u; }, [](uint32_t) { return 0u; });
  CHECK(s.r.result() == PortionResult::OK);
  CHECK(s.r.run_ms() >= 1500 && s.r.run_ms() < 1600);
}

TEST(runner_battery_guard_reduces_duty_then_recovers) {
  FeederConfig c;
  c.ramp_ms = 0;
  c.pwm_permille = 1000;
  PortionLimits l;
  l.battery_guard_mv = 3100;
  Sim s;
  s.start(c, l);
  // Short dip between 100 and 200 ms: duty drops, then comes back.
  uint32_t min_duty = 1000;
  MotorCommand m;
  for (s.t = 5; s.t <= 1500; s.t += 5) {
    m = s.r.update(s.t, 300, (s.t > 100 && s.t < 200) ? 2900 : 3600, 0);
    min_duty = std::min<uint32_t>(min_duty, m.duty_permille);
  }
  CHECK(min_duty < 900);
  CHECK(s.r.result() == PortionResult::RUNNING);
  CHECK_EQ(m.duty_permille, 1000);
  CHECK_EQ(s.r.min_vbat_mv(), 2900u);
}

TEST(runner_battery_low_gives_up) {
  FeederConfig c;
  c.ramp_ms = 100;
  PortionLimits l;
  l.battery_guard_mv = 3100;
  Sim s;
  s.start(c, l);
  s.run(10000, [](uint32_t) { return 500u; }, [](uint32_t) { return 2800u; }, [](uint32_t) { return 0u; });
  CHECK(s.r.result() == PortionResult::BATTERY_LOW);
  CHECK(s.last.drive == Drive::BRAKE);
  CHECK(s.r.run_ms() < 2000);
}

TEST(runner_start_blanking_ignores_home_slot) {
  // The drum starts in the slot: the sensor flips within the first 100 ms when it leaves.
  // That edge must not count; the real revolution edge comes at 2 s.
  FeederConfig c;
  c.sensor_blank_ms = 300;
  c.edges_per_portion = 1;
  Sim s;
  s.start(c);
  s.run(10000, [](uint32_t) { return 200u; }, [](uint32_t) { return 4500u; },
        [](uint32_t t) { return (t >= 80 ? 1u : 0u) + (t >= 2000 ? 1u : 0u); });
  CHECK(s.r.result() == PortionResult::OK);
  CHECK(s.r.run_ms() >= 2000 && s.r.run_ms() < 2100);
}

TEST(runner_run_on_after_edge) {
  FeederConfig c;
  c.edges_per_portion = 1;
  c.run_on_ms = 250;
  Sim s;
  s.start(c);
  bool forward_after_edge = false;
  for (s.t = 5; s.t < 5000 && s.r.result() == PortionResult::RUNNING; s.t += 5) {
    MotorCommand m = s.r.update(s.t, 200, 4500, s.t >= 1000 ? 1 : 0);
    if (s.t > 1000 && s.t < 1240)
      forward_after_edge |= m.drive == Drive::FORWARD;
  }
  CHECK(forward_after_edge);
  CHECK(s.r.result() == PortionResult::OK);
  CHECK(s.r.run_ms() >= 1250 && s.r.run_ms() < 1300);
}

TEST(runner_edge_stall_for_encoders) {
  FeederConfig c;
  c.edges_per_portion = 200;
  c.edge_stall_ms = 300;
  c.max_retries = 1;
  c.sensor_blank_ms = 0;
  c.portion_timeout_ms = 20000;
  Sim s;
  s.start(c);
  // Edges every 10 ms until 1 s, then the gear stops (current stays normal).
  s.run(20000, [](uint32_t) { return 200u; }, [](uint32_t) { return 4500u; },
        [](uint32_t t) { return std::min<uint32_t>(t, 1000) / 10; });
  CHECK(s.r.result() == PortionResult::STALLED);
  CHECK_EQ(s.r.retries(), 1);
}

TEST(sensor_bias_table) {
  SensorBias sw = sensor_bias(SensorType::SWITCH, false);
  CHECK(sw.drive == PinLevel::FLOAT);
  CHECK(sw.bias == PinLevel::HIGH);
  CHECK(sensor_bias(SensorType::SWITCH, true).bias == PinLevel::LOW);
  SensorBias ir = sensor_bias(SensorType::IR_PAIR, false);
  CHECK(ir.drive == PinLevel::HIGH);
  CHECK(ir.bias == PinLevel::HIGH);
  SensorBias ira = sensor_bias(SensorType::IR_PAIR, true);
  CHECK(ira.drive == PinLevel::LOW);
  CHECK(ira.bias == PinLevel::LOW);
  CHECK(sensor_bias(SensorType::HALL, false).bias == PinLevel::HIGH);
  CHECK(*parse_sensor_type("ir_pair") == SensorType::IR_PAIR);
  CHECK(!parse_sensor_type("laser").has_value());
}

TEST(config_sensor_keys) {
  FeederConfig c;
  CHECK_STR(apply_config_json("{\"sensor_type\":\"ir_pair\",\"com_to_vcc\":true,\"edges_per_portion\":300,"
                              "\"stop_on_leave\":true,\"run_on_ms\":120,\"sensor_blank_ms\":500,"
                              "\"edge_stall_ms\":800,\"debounce_us\":300}", c), "");
  CHECK(c.sensor_type == SensorType::IR_PAIR);
  CHECK(c.com_to_vcc);
  CHECK_EQ(c.edges_per_portion, 300);
  CHECK(c.stop_on_leave);
  CHECK_EQ(c.run_on_ms, 120);
  CHECK_EQ(c.sensor_blank_ms, 500);
  CHECK(!apply_config_json("{\"edges_per_portion\":1001}", c).empty());
  CHECK(!apply_config_json("{\"sensor_type\":\"laser\"}", c).empty());
}

TEST(config_current_limit) {
  FeederConfig c;
  CHECK(c.current_limit);  // default: driver current regulation on
  CHECK_STR(apply_config_json("{\"current_limit\":false}", c), "");
  CHECK(!c.current_limit);
  CHECK(config_to_json(c).find("\"current_limit\":false") != std::string::npos);
  FeederConfig d;
  CHECK_STR(apply_config_json(config_to_json(c), d), "");
  CHECK(!d.current_limit);
  CHECK(!apply_config_json("{\"current_limit\":\"off\"}", d).empty());
  CHECK(!apply_config_json("{\"current_limit\":0}", d).empty());
  CHECK(!d.current_limit);  // unchanged after an error
  CHECK_STR(validate_payload(Topic::CONFIG, "{\"current_limit\":true}", AMS), "");
}

TEST(result_names) {
  CHECK_STR(result_name(PortionResult::NO_ROTATION), "geen_rotatie");
  CHECK_STR(result_name(PortionResult::STALLED), "vastgelopen");
  CHECK_STR(result_name(PortionResult::BATTERY_LOW), "batterij_zwak");
}

int main() {
  for (const auto &tc : registry()) {
    g_current = tc.name;
    int before = g_failures;
    tc.fn();
    std::printf("%s %s\n", g_failures == before ? "ok  " : "FAIL", tc.name);
  }
  std::printf("\n%zu tests, %d checks, %d failures\n", registry().size(), g_checks, g_failures);
  return g_failures == 0 ? 0 : 1;
}
