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
  CHECK_STR(validate_setting(Setting::CONFIG, "{\"current_limit\":true}", AMS), "");
}

TEST(result_names) {
  CHECK_STR(result_name(PortionResult::NO_ROTATION), "geen_rotatie");
  CHECK_STR(result_name(PortionResult::STALLED), "vastgelopen");
  CHECK_STR(result_name(PortionResult::BATTERY_LOW), "batterij_zwak");
}

// ------------------------------------------------------------------ sun-relative schedules

namespace {
const GeoLocation LONDON{51.5074, -0.1278};
const GeoLocation AMSTERDAM{52.3676, 4.9041};
const GeoLocation TROMSO{69.6492, 18.9553};

// Published times (rounded to the minute) allow for the ~1 minute error of the equation.
bool near(std::optional<int64_t> t, int64_t expected, int64_t tolerance_s = 120) {
  return t.has_value() && *t >= expected - tolerance_s && *t <= expected + tolerance_s;
}
}  // namespace

TEST(sun_events_known_dates) {
  // Reference: published sunrise/sunset tables (UTC).
  CHECK(near(sun_event_utc(days_from_civil(2026, 6, 21), LONDON, true), utc(2026, 6, 21, 3, 43)));
  CHECK(near(sun_event_utc(days_from_civil(2026, 6, 21), LONDON, false), utc(2026, 6, 21, 20, 21)));
  CHECK(near(sun_event_utc(days_from_civil(2026, 12, 21), LONDON, true), utc(2026, 12, 21, 8, 4)));
  CHECK(near(sun_event_utc(days_from_civil(2026, 12, 21), LONDON, false), utc(2026, 12, 21, 15, 53)));
  CHECK(near(sun_event_utc(days_from_civil(2026, 12, 21), AMSTERDAM, true), utc(2026, 12, 21, 7, 48)));
  CHECK(near(sun_event_utc(days_from_civil(2026, 12, 21), AMSTERDAM, false), utc(2026, 12, 21, 15, 29)));
  CHECK(near(sun_event_utc(days_from_civil(2026, 6, 21), AMSTERDAM, true), utc(2026, 6, 21, 3, 18)));
  CHECK(near(sun_event_utc(days_from_civil(2026, 6, 21), AMSTERDAM, false), utc(2026, 6, 21, 20, 6)));
}

TEST(sun_events_polar) {
  CHECK(!sun_event_utc(days_from_civil(2026, 12, 21), TROMSO, true).has_value());  // polar night
  CHECK(!sun_event_utc(days_from_civil(2026, 6, 21), TROMSO, false).has_value());  // midnight sun
  // A sun-relative schedule simply has no feed on such days; the clock entry still works.
  Schedule s = sched("sunrise,1;12:00,1");
  auto next = next_feed_after(s, AMS, utc(2026, 12, 20, 12, 0), 0, TROMSO);
  CHECK(next.has_value());
  CHECK_EQ(next->utc, ams(2026, 12, 21, 12, 0));
}

TEST(schedule_sun_parse_and_format) {
  ParseResult r = parse_schedule("sunrise+15,1,/3");
  CHECK(r.ok);
  CHECK_EQ(r.schedule.entries.size(), 1u);
  CHECK(r.schedule.entries[0].anchor == Anchor::SUNRISE);
  CHECK_EQ(r.schedule.entries[0].offset_min, 15);
  CHECK(r.schedule.entries[0].rule == DayRule::EVERY_N);
  CHECK_EQ(r.schedule.entries[0].every_n, 3);
  CHECK(schedule_uses_sun(r.schedule));
  CHECK(!schedule_uses_sun(sched("07:00,1")));
  CHECK_STR(format_schedule(r.schedule), "sunrise+15,1,/3");
  CHECK_STR(format_schedule(sched("sunset-30,2,67; 07:00,1 ; sunrise,1")), "07:00,1;sunrise,1;sunset-30,2,67");
  CHECK_STR(format_schedule(sched("sunrise+0,1")), "sunrise,1");
  CHECK(parse_schedule("sunrise-180,1").ok);
  const char *bad[] = {"sunrise+181,1", "sunrise15,1", "sunrise+,1", "sunrise+1.5,1", "sunup,1", "sunset--5,1",
                       "sunrise+15", "sunrise+15,0"};
  for (const char *b : bad) {
    ParseResult x = parse_schedule(b);
    CHECK(!x.ok);
    CHECK(!x.error.empty());
  }
}

TEST(next_feed_sunrise_every_3_days) {
  // Fish winter default: every 3 days at sunrise + 15 min. /3 phase: local day number % 3 == 0.
  Schedule s = sched("sunrise+15,1,/3");
  const int64_t after = utc(2026, 12, 13, 12, 0);
  auto next = next_feed_after(s, AMS, after, 0, AMSTERDAM);
  CHECK(next.has_value());
  const int64_t day = to_local(next->utc, AMS).day_number;
  CHECK_EQ(day % 3, 0);
  CHECK(day > days_from_civil(2026, 12, 13) && day <= days_from_civil(2026, 12, 13) + 3);
  CHECK_EQ(next->utc, *sun_event_utc(day, AMSTERDAM, true) + 15 * 60);
  CHECK_EQ(next->portions, 1);
  // The feed after that is exactly three local days later, again at its own sunrise + 15.
  auto after_that = next_feed_after(s, AMS, next->utc, 0, AMSTERDAM);
  CHECK(after_that.has_value());
  CHECK_EQ(to_local(after_that->utc, AMS).day_number, day + 3);
  CHECK_EQ(after_that->utc, *sun_event_utc(day + 3, AMSTERDAM, true) + 15 * 60);
  // 2026-12-15 is day 20802 (divisible by 3): sunrise in Amsterdam is ~08:45 CET (07:45 UTC), so
  // the feed lands at ~09:00 CET.
  CHECK_EQ(days_from_civil(2026, 12, 15) % 3, 0);
  CHECK_EQ(day, days_from_civil(2026, 12, 15));
  CHECK(near(next->utc, utc(2026, 12, 15, 8, 0), 180));
}

TEST(sun_schedule_without_location_never_feeds) {
  Schedule s = sched("sunrise+15,1,/3");
  CHECK(!next_feed_after(s, AMS, utc(2026, 12, 13, 12, 0), 0).has_value());
  CHECK(due_feeds(s, AMS, 0, utc(2026, 12, 15, 9, 0), 3600, 0).empty());
}

TEST(due_feeds_sunrise_once) {
  Schedule s = sched("sunrise+15,1,/3");
  const int64_t feed = *sun_event_utc(days_from_civil(2026, 12, 15), AMSTERDAM, true) + 15 * 60;
  auto due = due_feeds(s, AMS, utc(2026, 12, 14, 12, 0), feed + 30, 3600, 0, AMSTERDAM);
  CHECK_EQ(due.size(), 1u);
  CHECK_EQ(due[0].utc, feed);
  // Stored as last_done before the motor: a reset right after does not repeat it.
  CHECK(due_feeds(s, AMS, feed, feed + 60, 3600, 0, AMSTERDAM).empty());
  // DST does not matter for the sun: summer feed is at its own sunrise.
  const int64_t day = days_from_civil(2026, 6, 21);
  Schedule daily = sched("sunrise-10,1");
  auto summer = next_feed_after(daily, AMS, utc(2026, 6, 20, 12, 0), 0, AMSTERDAM);
  CHECK(summer.has_value());
  CHECK_EQ(summer->utc, *sun_event_utc(day, AMSTERDAM, true) - 600);
}

// ------------------------------------------------------------------ daily maximum

TEST(daily_count_holds_across_resets) {
  DailyCount c;  // what NVS held at boot
  const int64_t today = days_from_civil(2026, 12, 13);
  CHECK_EQ(reserve_portions(c, today, 2, 3), 2u);
  CHECK_EQ(c.fed, 2u);
  // Reset while the motor ran: the reservation was committed, so after the reset (same struct
  // loaded from NVS) only one portion is left today.
  DailyCount after_reset = c;
  CHECK_EQ(reserve_portions(after_reset, today, 2, 3), 1u);
  CHECK_EQ(reserve_portions(after_reset, today, 1, 3), 0u);
  // A failed portion gives its reservation back.
  release_portions(after_reset, 1);
  CHECK_EQ(after_reset.fed, 2u);
  release_portions(after_reset, 9);
  CHECK_EQ(after_reset.fed, 0u);
  // New day: fresh budget.
  CHECK_EQ(reserve_portions(c, today + 1, 5, 3), 3u);
  CHECK_EQ(c.day, today + 1);
}

// ------------------------------------------------------------------ values from Home Assistant

TEST(ha_missing_values) {
  for (const char *m : {"", " ", "unknown", "unavailable", "Unavailable", "none"})
    CHECK(ha_value_missing(m));
  CHECK(!ha_value_missing("0"));
  CHECK(!ha_value_missing("07:00,1"));
}

TEST(settings_applied_rules) {
  const std::string applied = "sunrise+15,1,/3";
  // Same text as applied: nothing to do, settings_applied stays yes.
  CHECK(decide_setting(Setting::SCHEDULE, applied, applied, AMS).action == SettingAction::IGNORE);
  // HA restarting / helper missing: never wipe the applied schedule.
  CHECK(decide_setting(Setting::SCHEDULE, "unavailable", applied, AMS).action == SettingAction::IGNORE);
  CHECK(decide_setting(Setting::SCHEDULE, "", applied, AMS).action == SettingAction::IGNORE);
  // New valid value: store, after which the applied text equals the helper (settings_applied yes).
  SettingDecision d = decide_setting(Setting::SCHEDULE, "sunrise+30,1,/3", applied, AMS);
  CHECK(d.action == SettingAction::STORE);
  CHECK(d.error.empty());
  // Invalid value: keep the old one; applied != helper, so settings_applied stays no and the error
  // is reported.
  d = decide_setting(Setting::SCHEDULE, "25:00,1", applied, AMS);
  CHECK(d.action == SettingAction::REJECT);
  CHECK(!d.error.empty());
  // Whitespace counts as a different text (HA compares texts, so the board stores it verbatim).
  CHECK(decide_setting(Setting::SCHEDULE, "sunrise+15, 1, /3", applied, AMS).action == SettingAction::STORE);
  CHECK(decide_setting(Setting::CONFIG, "{\"pwm\":70}", "", AMS).action == SettingAction::STORE);
  CHECK(decide_setting(Setting::CONFIG, "{\"pwm\":7}", "", AMS).action == SettingAction::REJECT);
  CHECK(decide_setting(Setting::PAUSE_UNTIL, "2026-12-24 18:00:00", "", AMS).action == SettingAction::STORE);
  CHECK(decide_setting(Setting::PAUSE_UNTIL, "morgen", "", AMS).action == SettingAction::REJECT);
  CHECK_STR(setting_name(Setting::SCHEDULE), "schema");
}

TEST(feed_request_parse) {
  auto r = parse_feed_request("2@1765612800");
  CHECK(r.has_value());
  CHECK_EQ(r->portions, 2);
  CHECK_STR(r->id, "1765612800");
  CHECK(parse_feed_request(" 4@2026-12-13T09:00:00 ").has_value());
  const char *bad[] = {"2", "@1", "2@", "x@1", "21@1", "-1@1", "2@a b", "2@0123456789012345678901234567890123"};
  for (const char *b : bad)
    CHECK(!parse_feed_request(b).has_value());
}

TEST(feed_request_at_most_once) {
  // Nothing requested.
  for (const char *none : {"", "unknown", "unavailable", "0", "0@123"})
    CHECK(decide_feed_request(none, "", true).action == FeedRequestAction::NONE);
  // New request with a valid clock: feed (the board stores the id first).
  FeedRequestDecision d = decide_feed_request("2@100", "", true);
  CHECK(d.action == FeedRequestAction::FEED);
  CHECK_EQ(d.request.portions, 2);
  // Board reset or lost Wi-Fi after storing the id, HA still shows the request: not again.
  CHECK(decide_feed_request("2@100", "100", true).action == FeedRequestAction::ALREADY_DONE);
  // HA restart keeps the input_text value, so the id is unchanged: still not again.
  CHECK(decide_feed_request("2@100", "100", true).action == FeedRequestAction::ALREADY_DONE);
  // A new request (other id) feeds once.
  CHECK(decide_feed_request("3@101", "100", true).action == FeedRequestAction::FEED);
  // No valid clock (after a battery swap): keep the request, do not consume it yet (V13).
  CHECK(decide_feed_request("2@102", "101", false).action == FeedRequestAction::WAIT_CLOCK);
  // Malformed: report.
  CHECK(decide_feed_request("2", "", true).action == FeedRequestAction::INVALID);
  CHECK(decide_feed_request("99@1", "", true).action == FeedRequestAction::INVALID);
}

TEST(frost_rules) {
  CHECK(decide_frost("7.3", 0.0f).action == FrostAction::FEED);
  CHECK(decide_frost("0.0", 0.0f).action == FrostAction::FEED);  // below, not at, the threshold
  FrostDecision d = decide_frost("-0.4", 0.0f);
  CHECK(d.action == FrostAction::SKIP);
  CHECK(d.celsius < -0.39f && d.celsius > -0.41f);
  CHECK(decide_frost("-3", 0.0f).action == FrostAction::SKIP);
  // No usable value: feed (Tom, 2026-12-13).
  for (const char *m : {"", "unknown", "unavailable", "abc", "1.5x"})
    CHECK(decide_frost(m, 0.0f).action == FrostAction::FEED_NO_VALUE);
  CHECK(decide_frost("1.5", 2.0f).action == FrostAction::SKIP);
}

TEST(version_compare) {
  CHECK_EQ(compare_versions("1.0.0", "1.0.0"), 0);
  CHECK_EQ(compare_versions("1.0", "1.0.0"), 0);
  CHECK_EQ(compare_versions("1.0.10", "1.0.9"), 1);
  CHECK_EQ(compare_versions("1.2.0", "1.10.0"), -1);
  CHECK_EQ(compare_versions("2", "1.99.99"), 1);
}

TEST(update_wait_rules) {
  // Nothing announced or not newer: sleep normally, reset the attempt counter.
  CHECK(!decide_update_wait("", "1.1.0", "", 0, 2).stay);
  CHECK(!decide_update_wait("unknown", "1.1.0", "1.2.0", 1, 2).stay);
  CHECK(!decide_update_wait("1.1.0", "1.1.0", "1.1.0", 1, 2).stay);
  CHECK(!decide_update_wait("1.0.0", "1.1.0", "", 0, 2).stay);  // older than running (USB flash)
  UpdateWaitDecision d = decide_update_wait("1.2.0", "1.1.0", "", 0, 2);
  CHECK(d.stay);
  CHECK_STR(d.target, "1.2.0");
  CHECK_EQ(d.attempts, 1);
  d = decide_update_wait("1.2.0", "1.1.0", d.target, d.attempts, 2);
  CHECK(d.stay);
  CHECK_EQ(d.attempts, 2);
  // Two waits without success: give up for this version, sleep normally.
  d = decide_update_wait("1.2.0", "1.1.0", d.target, d.attempts, 2);
  CHECK(!d.stay);
  CHECK(d.gave_up);
  // A newer announced version starts again.
  d = decide_update_wait("1.2.1", "1.1.0", "1.2.0", 2, 2);
  CHECK(d.stay);
  CHECK_EQ(d.attempts, 1);
}

TEST(feed_record_motor_feed) {
  FeedRecord r;
  CHECK_EQ(r.utc, 0);
  FeedOutcome o;
  o.utc = 1797321276;
  o.portions = 1;
  o.result = "ok";
  o.motor_ran = true;
  o.avg_ma = 57;
  o.peak_ma = 107;
  o.run_ms = 17224;
  o.vbat_load_mv = 5132;
  o.driver_fault = "geen";
  record_feed(r, o);
  CHECK_EQ(r.utc, 1797321276);
  CHECK_EQ(r.portions, 1);
  CHECK_EQ(r.has_motor, 1);
  CHECK_EQ(r.avg_ma, 57);
  CHECK_EQ(r.peak_ma, 107);
  CHECK_EQ(r.run_ms, 17224u);
  CHECK_EQ(r.vbat_load_mv, 5132);
  CHECK_STR(std::string(r.result), "ok");
  CHECK_STR(std::string(r.driver_fault), "geen");
}

TEST(feed_record_skip_keeps_motor_values) {
  FeedRecord r;
  FeedOutcome fed;
  fed.utc = 1000;
  fed.portions = 2;
  fed.result = "ok";
  fed.motor_ran = true;
  fed.avg_ma = 45;
  fed.peak_ma = 90;
  fed.run_ms = 16000;
  fed.vbat_load_mv = UINT32_MAX;  // not measured
  fed.driver_fault = "portie 1, 0 ms, opstart, 3 ms laag; 1 keer, 2 metingen";
  record_feed(r, fed);
  CHECK_EQ(r.vbat_load_mv, 0);
  FeedOutcome skip;
  skip.utc = 2000;
  skip.portions = 0;
  skip.result = "overgeslagen_vorst (-1.0 C)";
  record_feed(r, skip);
  CHECK_EQ(r.utc, 2000);
  CHECK_EQ(r.portions, 0);
  CHECK_STR(std::string(r.result), "overgeslagen_vorst (-1.0 C)");
  CHECK_EQ(r.has_motor, 1);
  CHECK_EQ(r.avg_ma, 45);
  CHECK_EQ(r.run_ms, 16000u);
  CHECK_STR(std::string(r.driver_fault), "portie 1, 0 ms, opstart, 3 ms laag; 1 keer, 2 metingen");
}

TEST(feed_record_truncates_long_text) {
  FeedRecord r;
  FeedOutcome o;
  o.utc = 1;
  o.result = std::string(100, 'x');
  o.motor_ran = true;
  o.driver_fault = std::string(300, 'y');
  record_feed(r, o);
  CHECK_EQ(std::strlen(r.result), sizeof(r.result) - 1);
  CHECK_EQ(std::strlen(r.driver_fault), sizeof(r.driver_fault) - 1);
}

TEST(fault_log_none) {
  FaultLog log;
  fault_log_sample(log, false, 1, 0, FaultPhase::POWER_UP);
  fault_log_sample(log, false, 1, 10, FaultPhase::RUN);
  CHECK(!log.any);
  CHECK_STR(format_fault_log(log), "geen");
}

TEST(fault_log_power_up_artefact) {
  // Low right after the driver supply comes up, high from the next sample on.
  FaultLog log;
  fault_log_sample(log, true, 1, 0, FaultPhase::POWER_UP);
  fault_log_sample(log, true, 1, 1, FaultPhase::SOFT_START);
  fault_log_sample(log, false, 1, 3, FaultPhase::SOFT_START);
  fault_log_sample(log, false, 1, 500, FaultPhase::RUN);
  CHECK(log.any);
  CHECK_EQ(log.events, 1);
  CHECK_EQ(log.samples_low, 2u);
  CHECK_EQ(log.first_portion, 1);
  CHECK_EQ(log.first_ms, 0u);
  CHECK(log.first_phase == FaultPhase::POWER_UP);
  CHECK_EQ(log.first_low_ms, 3u);
  CHECK_STR(format_fault_log(log), "portie 1, 0 ms, opstart, 3 ms laag; 1 keer, 2 metingen");
}

TEST(fault_log_counts_events_and_keeps_the_first) {
  FaultLog log;
  fault_log_sample(log, false, 1, 0, FaultPhase::POWER_UP);
  fault_log_sample(log, true, 1, 15900, FaultPhase::BRAKE);
  fault_log_sample(log, false, 1, 15902, FaultPhase::BRAKE);
  fault_log_sample(log, true, 2, 40, FaultPhase::SOFT_START);  // second event, other portion
  fault_log_sample(log, true, 2, 41, FaultPhase::SOFT_START);
  fault_log_sample(log, false, 2, 45, FaultPhase::SOFT_START);
  CHECK_EQ(log.events, 2);
  CHECK_EQ(log.samples_low, 3u);
  CHECK_EQ(log.first_portion, 1);
  CHECK_EQ(log.first_ms, 15900u);
  CHECK(log.first_phase == FaultPhase::BRAKE);
  CHECK_EQ(log.first_low_ms, 2u);
  CHECK_STR(format_fault_log(log), "portie 1, 15900 ms, remmen, 2 ms laag; 2 keer, 3 metingen");
}

TEST(fault_log_still_low_at_the_end) {
  FaultLog log;
  fault_log_sample(log, true, 3, 120, FaultPhase::RUN);
  fault_log_sample(log, true, 3, 130, FaultPhase::RUN);
  CHECK(log.first_open);
  CHECK_EQ(log.first_low_ms, 10u);
  CHECK_STR(format_fault_log(log), "portie 3, 120 ms, draaien, >= 10 ms laag; 1 keer, 2 metingen");
  CHECK(format_fault_log(log).size() <= 100);
}

TEST(fault_phase_names) {
  CHECK_STR(fault_phase_name(FaultPhase::REVERSE), "achteruit");
  CHECK_STR(fault_phase_name(FaultPhase::RUN), "draaien");
}

TEST(battery_low_warning) {
  CHECK(battery_low(4390, 4, 1150));   // 1097 mV/cell (V12: was not reported)
  CHECK(!battery_low(6000, 4, 1150));
  CHECK(!battery_low(0, 4, 1150));     // not measured
}

// ------------------------------------------------------------------ calibration summary

TEST(calibration_summary_cat_run) {
  // Values of the cat feeder's run on 2026-12-19 (17:09), which Home Assistant dropped as too long.
  CalibrationSummary s;
  s.run_ms = 20000;
  s.gain = Gain::LOW_GAIN;
  s.inrush_ma = 371;
  s.avg_ma = 46;
  s.peak_ma = 371;
  s.vbat_rest_mv = 4385;
  s.vbat_min_mv = 4866;
  s.current_limit = true;
  s.sensor = SensorType::SWITCH;
  s.signal_min_mv = 0;
  s.signal_max_mv = 3290;
  s.edges = 12;
  s.edges_ms = {449, 2249, 4009, 5603, 7171, 8787, 10476, 12253, 14001, 15588, 17151, 18762};
  const std::string json = format_calibration(s);
  CHECK_STR(json,
            "{\"run_ms\":20000,\"gain\":\"low\",\"inrush_ma\":371,\"avg_ma\":46,\"peak_ma\":371,"
            "\"vbat_rest_mv\":4385,\"vbat_min_mv\":4866,\"aborted\":false,\"ilimit\":true,\"sensor\":\"switch\","
            "\"sig_mv\":[0,3290],\"edges\":12,\"gap_ms\":[1563,1664,1800],\"first_ms\":449}");
  CHECK(json.size() <= 255);
}

TEST(calibration_summary_worst_case_fits_home_assistant) {
  CalibrationSummary s;
  s.run_ms = s.inrush_ma = s.avg_ma = s.peak_ma = s.vbat_rest_mv = s.vbat_min_mv = UINT32_MAX;
  s.signal_min_mv = s.signal_max_mv = s.edges = UINT32_MAX;
  s.aborted = false;  // "false" is longer than "true"
  s.current_limit = false;
  s.gain = Gain::HIGH_GAIN;
  s.sensor = SensorType::IR_PAIR;
  s.edges_ms = {0, 99999, 400000};
  const std::string json = format_calibration(s);
  CHECK(json.size() <= 255);
  CHECK(json.find("\"edges\":99999") != std::string::npos);
  CHECK(json.find("\"gap_ms\":[99999,99999,99999]") != std::string::npos);
}

TEST(calibration_summary_without_edges) {
  CalibrationSummary s;
  s.run_ms = 20000;
  const std::string json = format_calibration(s);
  CHECK(json.find("\"edges\":0,\"gap_ms\":[0,0,0],\"first_ms\":0}") != std::string::npos);
  s.edges_ms = {700};  // one edge: no gap yet
  CHECK(format_calibration(s).find("\"gap_ms\":[0,0,0],\"first_ms\":700}") != std::string::npos);
}

TEST(median_ignores_one_outlier) {
  CHECK_EQ(median_u32({}), 0u);
  CHECK_EQ(median_u32({4385}), 4385u);
  CHECK_EQ(median_u32({4385, 5057, 5060, 5055, 5058}), 5057u);
  CHECK_EQ(median_u32({5060, 5050}), 5060u);  // even count: upper middle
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
