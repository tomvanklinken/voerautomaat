// Pure C++ core of the feeder: schedule parsing, time zone handling, next-wake calculation,
// retained-message rules, config parsing and the per-portion motor state machine.
//
// This file must not include anything from ESPHome or ESP-IDF: it is compiled on the host by
// firmware/tests/run_tests.sh and unit-tested there.
#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace feeder_core {

// ---------------------------------------------------------------------------------------------
// Schedule
// ---------------------------------------------------------------------------------------------

constexpr size_t MAX_ENTRIES = 8;
constexpr uint8_t MAX_PORTIONS_PER_ENTRY = 20;
constexpr uint8_t MAX_EVERY_N_DAYS = 60;

enum class DayRule : uint8_t { DAILY, WEEKDAYS, EVERY_N };

struct ScheduleEntry {
  uint8_t hour{0};
  uint8_t minute{0};
  uint8_t portions{1};
  DayRule rule{DayRule::DAILY};
  uint8_t weekday_mask{0};  // bit 1 = Monday ... bit 7 = Sunday (ISO weekdays)
  uint8_t every_n{1};       // EVERY_N: feed when (day_number - offset) % every_n == 0
  uint8_t offset{0};
};

struct Schedule {
  std::vector<ScheduleEntry> entries;
};

struct ParseResult {
  bool ok{false};
  Schedule schedule;
  std::string error;
};

// Format, separated by ';' (max. 8 entries, whitespace ignored, empty string = no schedule):
//   HH:MM,portions             every day
//   HH:MM,portions,/N          every N days, phase = local day number since 1970-01-01
//   HH:MM,portions,/N+K        every N days, shifted by K days (0 <= K < N)
//   HH:MM,portions,1356        ISO weekdays (1 = Monday ... 7 = Sunday)
ParseResult parse_schedule(const std::string &text);

// Canonical text form (sorted by time); used to show the active schedule in Home Assistant.
std::string format_schedule(const Schedule &schedule);

// ---------------------------------------------------------------------------------------------
// Time zone (subset of POSIX TZ: "CET-1CEST,M3.5.0,M10.5.0/3", "UTC0")
// ---------------------------------------------------------------------------------------------

struct DstRule {
  uint8_t month{3};    // 1..12
  uint8_t week{5};     // 1..5, 5 = last
  uint8_t weekday{0};  // 0 = Sunday ... 6 = Saturday
  int32_t time_s{7200};
};

struct TimeZone {
  int32_t std_offset_s{0};  // seconds east of UTC (local = utc + offset)
  int32_t dst_offset_s{0};
  bool has_dst{false};
  DstRule start;
  DstRule end;
};

std::optional<TimeZone> parse_posix_tz(const std::string &tz);

struct LocalTime {
  int year{1970};
  int month{1};
  int day{1};
  int hour{0};
  int minute{0};
  int second{0};
  int iso_weekday{4};      // 1 = Monday ... 7 = Sunday
  int64_t day_number{0};   // local days since 1970-01-01
  int seconds_of_day{0};
  bool dst{false};
};

int64_t days_from_civil(int year, unsigned month, unsigned day);
void civil_from_days(int64_t days, int &year, unsigned &month, unsigned &day);
int iso_weekday_from_days(int64_t days);
int32_t utc_offset_at(int64_t utc, const TimeZone &tz);
LocalTime to_local(int64_t utc, const TimeZone &tz);

// Converts a local wall-clock time to UTC.
// - In the spring-forward gap the time is shifted forward by the gap (02:30 -> 03:30 CEST).
// - In the autumn overlap the first (earlier) occurrence is used, so a feed happens only once.
int64_t local_to_utc(int64_t day_number, int seconds_of_day, const TimeZone &tz);

// ---------------------------------------------------------------------------------------------
// Feed planning
// ---------------------------------------------------------------------------------------------

struct FeedEvent {
  int64_t utc{0};
  uint8_t portions{0};
  uint8_t entry{0};
};

bool entry_applies(const ScheduleEntry &entry, int64_t day_number, int iso_weekday);

// First scheduled feed strictly after `after_utc` that is not paused (pause_until_utc <= 0 means
// no pause; a feed exactly at pause_until_utc is allowed).
std::optional<FeedEvent> next_feed_after(const Schedule &schedule, const TimeZone &tz, int64_t after_utc,
                                         int64_t pause_until_utc);

// Feeds with last_done_utc < t <= now_utc, not older than max_late_s and not paused, oldest first.
// last_done_utc is written to NVS *before* the motor starts, so a reset halfway through a feed
// never repeats it.
std::vector<FeedEvent> due_feeds(const Schedule &schedule, const TimeZone &tz, int64_t last_done_utc,
                                 int64_t now_utc, int64_t max_late_s, int64_t pause_until_utc);

// Portions that may still be given today without exceeding the daily maximum.
uint8_t cap_portions(uint32_t requested, uint32_t fed_today, uint32_t max_per_day);

enum class WakeReason : uint8_t { FEED, SYNC, RETRY };

struct WakePlan {
  int64_t wake_utc{0};
  WakeReason reason{WakeReason::SYNC};
};

// Next wake time = first of (next feed, last sync + sync interval). Never earlier than
// now + min_sleep_s, so a missed wake does not turn into a busy loop.
WakePlan plan_wake(int64_t now_utc, const std::optional<FeedEvent> &next_feed, int64_t last_sync_utc,
                   int64_t sync_interval_s, int64_t min_sleep_s = 5);

// Back-off when there is no valid clock and no Wi-Fi: 1, 5, 30 minutes, then every hour.
uint32_t clock_retry_delay_s(uint32_t attempt);

// A clock is considered valid if it is after 2025-01-01 (the RTC starts at 1970 after power-on).
bool clock_valid(int64_t utc);

// ---------------------------------------------------------------------------------------------
// Retained MQTT messages (PLAN.md §3.2)
// ---------------------------------------------------------------------------------------------

enum class Topic : uint8_t { SCHEDULE, CONFIG, PAUSE_UNTIL, FEED_NOW, CALIBRATE, OTA, OTA_MODE, UNKNOWN };

// `prefix` is "voerautomaat/<name>/set/".
Topic classify_topic(const std::string &prefix, const std::string &topic);
bool is_one_shot(Topic topic);
const char *topic_suffix(Topic topic);

enum class InboxKind : uint8_t {
  IGNORE,              // empty payload or unchanged persistent value: nothing to do
  STORE,               // new valid persistent value: store in NVS, report checksum
  REJECT,              // invalid persistent value: keep the old value, report the error
  CLEAR_THEN_EXECUTE,  // one-shot command: publish an empty retained message first, then run it
  CLEAR_ONLY,          // invalid one-shot command: clear it so it does not come back, report error
};

struct InboxAction {
  InboxKind kind{InboxKind::IGNORE};
  std::string error;
};

// `stored_checksum` is the checksum of the persistent value currently in NVS (ignored for
// one-shot topics). `validator` errors decide between STORE/REJECT and CLEAR_THEN_EXECUTE/CLEAR_ONLY.
InboxAction classify_message(Topic topic, const std::string &payload, uint32_t stored_checksum,
                             const std::string &validation_error);

// Validates a payload for its topic; returns an empty string when valid.
std::string validate_payload(Topic topic, const std::string &payload, const TimeZone &tz);

uint32_t crc32(const std::string &data);
std::string checksum_hex(uint32_t crc);

// Sync marker: the board publishes a nonce to its own marker topic after subscribing and only
// considers the retained messages complete when the same nonce comes back.
class SyncTracker {
 public:
  void start(const std::string &nonce) {
    nonce_ = nonce;
    done_ = false;
  }
  bool on_marker(const std::string &payload) {
    if (!nonce_.empty() && payload == nonce_)
      done_ = true;
    return done_;
  }
  bool done() const { return done_; }

 private:
  std::string nonce_;
  bool done_{false};
};

// ---------------------------------------------------------------------------------------------
// Payload parsers
// ---------------------------------------------------------------------------------------------

struct JsonValue {
  enum class Type : uint8_t { NUMBER, BOOL, STRING, NUL } type{Type::NUL};
  double number{0};
  bool boolean{false};
  std::string string;
};

// Flat JSON object only (no nesting, no arrays). Returns nullopt on syntax errors.
std::optional<std::map<std::string, JsonValue>> parse_flat_json(const std::string &text);

enum class Gain : uint8_t { LOW_GAIN, MID_GAIN, HIGH_GAIN };  // DRV8213 GAINSEL low / Hi-Z / high
const char *gain_name(Gain gain);
std::optional<Gain> parse_gain(const std::string &text);

// Rotation sensor on the 3-pin DRIVE / SIGNAL / COM connector.
enum class SensorType : uint8_t { SWITCH, IR_PAIR, HALL };
const char *sensor_type_name(SensorType type);
std::optional<SensorType> parse_sensor_type(const std::string &text);

// How the board drives the sensor pins while the motor runs (all pins float otherwise, so the
// sensor draws nothing in deep sleep).
enum class PinLevel : uint8_t { FLOAT, LOW, HIGH };
struct SensorBias {
  PinLevel drive{PinLevel::FLOAT};  // DRIVE pin: IR LED / hall supply
  PinLevel bias{PinLevel::HIGH};    // 47 kΩ on SIGNAL: pull-up (HIGH) or pull-down (LOW)
};
// com_to_vcc: COM solder jumper set to the switched 3V3 instead of GND (common-anode IR pair).
SensorBias sensor_bias(SensorType type, bool com_to_vcc);

struct FeederConfig {
  uint16_t pwm_permille{800};          // motor duty cycle
  uint16_t ramp_ms{300};               // soft start
  uint16_t edges_per_portion{1};       // sensor edges (actuations) per portion, up to 1000
  uint32_t portion_timeout_ms{8000};   // no edge within this time -> geen_rotatie
  uint16_t edge_stall_ms{0};           // > 0: edges stop for this long while running -> stall
  bool stop_on_leave{false};           // false: the edge entering the active state ends a revolution
                                       // (switch pressed / slot reached); true: the edge leaving it
  uint16_t run_on_ms{0};               // keep driving this long after the final edge, then brake
  uint16_t sensor_blank_ms{300};       // ignore the sensor this long after start (leave the home slot)
  uint32_t timed_portion_ms{0};        // > 0: run for this time, ignore the switch
  uint16_t stall_ma{800};              // current above this ...
  uint16_t stall_ms{300};              // ... for this long -> stall
  bool reverse_on_stall{true};
  uint16_t reverse_ms{400};
  uint8_t max_retries{2};
  bool switch_active_low{true};
  uint32_t debounce_us{20000};         // switch: ~20 ms; IR pair / hall: a few hundred µs
  SensorType sensor_type{SensorType::SWITCH};
  bool com_to_vcc{false};
  uint8_t max_portions_per_day{10};
  Gain gain{Gain::LOW_GAIN};
  // DRV8213 current regulation (IMODE): on = the driver chops at ITRIP, which equals the top of the
  // selected GAINSEL range (1.60 A / 312 mA / 67 mA); off = only the OCP limit (4 A / 0.8 A / 0.16 A).
  bool current_limit{true};
  uint16_t motor_vbat_min_cell_mv{1000};  // battery guard while the motor runs (per cell)
};

// Applies the keys present in `json` on top of `config`. Unknown keys and out-of-range values are
// errors; on error `config` is left unchanged.
std::string apply_config_json(const std::string &json, FeederConfig &config);
std::string config_to_json(const FeederConfig &config);

// feed_now payload: "1".."20".
std::optional<uint8_t> parse_feed_now(const std::string &payload);

// pause_until payload: "YYYY-MM-DD HH:MM[:SS]" or "YYYY-MM-DDTHH:MM[:SS]" in local time,
// or "", "0", "none", "off" for no pause (returns 0). Returns nullopt when invalid.
std::optional<int64_t> parse_pause_until(const std::string &payload, const TimeZone &tz);

// ota_mode payload: ON/OFF.
std::optional<bool> parse_on_off(const std::string &payload);

struct CalibrateRequest {
  uint32_t run_ms{5000};
  Gain gain{Gain::LOW_GAIN};
  bool reverse{false};
};
// calibrate payload: a number of seconds ("5") or {"seconds":5,"gain":"low","reverse":false}.
std::optional<CalibrateRequest> parse_calibrate(const std::string &payload);

enum class OtaAction : uint8_t { INVALID, SKIP_SAME, SKIP_BATTERY, FLASH };
struct OtaDecision {
  OtaAction action{OtaAction::INVALID};
  std::string url;
  std::string md5;
  std::string error;
};
// ota payload: {"url":"http(s)://...","md5":"<32 hex>"}.
OtaDecision decide_ota(const std::string &payload, const std::string &running_md5, uint32_t vbat_load_cell_mv,
                       uint32_t min_cell_mv);

// ---------------------------------------------------------------------------------------------
// Battery
// ---------------------------------------------------------------------------------------------

// Linear between empty and full per-cell voltage, clamped to 0..100.
float battery_percent(uint32_t pack_mv, uint8_t cells, uint32_t empty_cell_mv, uint32_t full_cell_mv);
uint32_t per_cell_mv(uint32_t pack_mv, uint8_t cells);

// ---------------------------------------------------------------------------------------------
// Motor state machine for one portion (PLAN.md §3.4)
// ---------------------------------------------------------------------------------------------

enum class Drive : uint8_t { COAST, FORWARD, REVERSE, BRAKE };
enum class PortionResult : uint8_t { RUNNING, OK, NO_ROTATION, STALLED, BATTERY_LOW };
const char *result_name(PortionResult result);

struct MotorCommand {
  Drive drive{Drive::COAST};
  uint16_t duty_permille{0};
};

struct PortionLimits {
  uint32_t battery_guard_mv{3000};      // pack voltage below which the duty is reduced
  uint32_t battery_hysteresis_mv{100};
  uint32_t battery_giveup_ms{500};      // guard could not hold the voltage this long -> BATTERY_LOW
  uint16_t min_duty_permille{250};      // below this the motor will not turn anyway
};

class PortionRunner {
 public:
  void start(const FeederConfig &config, const PortionLimits &limits, uint32_t now_ms);
  // Call often (every few ms). `edges` is the number of debounced switch edges since start().
  MotorCommand update(uint32_t now_ms, uint32_t current_ma, uint32_t vbat_mv, uint32_t edges);
  PortionResult result() const { return result_; }
  uint32_t run_ms() const { return run_ms_; }
  uint8_t retries() const { return retries_; }
  uint32_t peak_ma() const { return peak_ma_; }
  uint32_t average_ma() const { return samples_ ? static_cast<uint32_t>(sum_ma_ / samples_) : 0; }
  uint32_t min_vbat_mv() const { return min_vbat_mv_; }

 private:
  enum class State : uint8_t { RUN, REVERSE, RUN_ON, DONE };
  void finish_(PortionResult result, uint32_t now_ms);

  FeederConfig cfg_;
  PortionLimits lim_;
  State state_{State::DONE};
  PortionResult result_{PortionResult::OK};
  uint32_t start_ms_{0};
  uint32_t phase_start_ms_{0};
  uint32_t last_progress_ms_{0};
  uint32_t last_edges_{0};
  uint32_t edge_offset_{0};       // edges seen while reversing do not count for the portion
  uint32_t edges_at_reverse_{0};
  uint32_t over_current_since_{0};
  bool over_current_{false};
  uint32_t guard_low_since_{0};
  bool guard_low_{false};
  uint16_t guard_permille_{1000};
  uint32_t last_update_ms_{0};
  uint8_t retries_{0};
  uint32_t run_ms_{0};
  uint32_t peak_ma_{0};
  uint64_t sum_ma_{0};
  uint32_t samples_{0};
  uint32_t min_vbat_mv_{UINT32_MAX};
};

}  // namespace feeder_core
