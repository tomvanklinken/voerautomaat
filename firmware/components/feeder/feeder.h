#pragma once

#include <string>
#include <vector>

#include "esphome/core/component.h"
#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/preferences.h"
#include "esphome/components/button/button.h"
#include "esphome/components/deep_sleep/deep_sleep_component.h"
#include "esphome/components/ota/ota_backend.h"
#include "esphome/components/sensor/sensor.h"
#include "esphome/components/switch/switch.h"
#include "esphome/components/text_sensor/text_sensor.h"

#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"

#include "feeder_core.h"

namespace esphome {
namespace feeder {

// Everything that must survive deep sleep and battery changes. Stored in NVS via ESPHome
// preferences; written only when it changes (a handful of times per day). The `applied_*` texts are
// what Home Assistant compares with its helpers (settings_applied).
struct PersistentState {
  int64_t last_done_utc{0};      // last scheduled feed that was started or skipped (written before the motor runs)
  int64_t last_sync_utc{0};      // last check-in with Home Assistant
  int64_t pause_until_utc{0};
  feeder_core::DailyCount daily;  // portions reserved today (written before the motor runs)
  uint32_t portions_total{0};
  uint8_t has_config{0};
  uint8_t api_seen{0};           // Home Assistant has connected at least once
  uint8_t update_attempts{0};
  char applied_schedule[256]{};
  char applied_config[256]{};
  char applied_pause[24]{};
  char feed_done_id[32]{};       // id of the last consumed feed-now request (at-most-once)
  char update_target[16]{};
  feeder_core::FeederConfig config;
};

enum class Phase : uint8_t {
  START,
  FEEDING,
  CALIBRATING,
  WIFI_CONNECT,
  WAIT_API,
  WAIT_STATES,
  PROCESS,
  REPORT,
  STAY_AWAKE,
  SLEEP,
};

// Values the board reads from Home Assistant helpers at every check-in (PLAN.md §3.2).
enum HaInput : uint8_t {
  HA_SCHEDULE = 0,
  HA_CONFIG,
  HA_PAUSE,
  HA_FEED_REQUEST,
  HA_STAY_AWAKE,
  HA_FIRMWARE,
  HA_FROST,
  HA_INPUT_COUNT,
};

class FeederComponent;

class FeederButton : public button::Button {
 public:
  enum class Kind : uint8_t { SLEEP, CALIBRATE };
  void set_parent(FeederComponent *parent, Kind kind) {
    parent_ = parent;
    kind_ = kind;
  }

 protected:
  void press_action() override;
  FeederComponent *parent_{nullptr};
  Kind kind_{Kind::SLEEP};
};

// "Wakker blijven" on the device page. Mirrors input_boolean.<device>_wakker_blijven: switching it
// turns that helper on or off (the board needs "acties uitvoeren" in HA). Like the buttons, it is
// only reachable while the board is awake and connected.
class FeederSwitch : public switch_::Switch {
 public:
  void set_parent(FeederComponent *parent) { parent_ = parent; }

 protected:
  void write_state(bool state) override;
  FeederComponent *parent_{nullptr};
};

class FeederComponent : public Component, public ota::OTAGlobalStateListener {
 public:
  // --- configuration (from codegen) ---
  void set_device_name(const std::string &name) { this->device_name_ = name; }
  void set_timezone(const std::string &tz) { this->tz_text_ = tz; }
  void set_ntp_server(const std::string &server) { this->ntp_server_ = server; }
  void set_cells(uint8_t cells) { this->cells_ = cells; }
  void set_pins(InternalGPIOPin *in1, InternalGPIOPin *in2, InternalGPIOPin *enable, InternalGPIOPin *gainsel,
                InternalGPIOPin *fault, InternalGPIOPin *button, InternalGPIOPin *led) {
    in1_ = in1;
    in2_ = in2;
    enable_ = enable;
    gainsel_ = gainsel;
    fault_ = fault;
    button_ = button;
    led_ = led;
  }
  // Rotation sensor: Schmitt-trigger output (edges), DRIVE and 47 kΩ bias pins.
  void set_imode_pin(InternalGPIOPin *imode) { imode_ = imode; }
  void set_sensor_pins(InternalGPIOPin *edge, InternalGPIOPin *drive, InternalGPIOPin *bias) {
    switch_ = edge;
    drive_ = drive;
    bias_ = bias;
  }
  void set_adc_gpios(uint8_t ipropi_gpio, uint8_t vbat_gpio, uint8_t signal_gpio) {
    ipropi_gpio_ = ipropi_gpio;
    vbat_gpio_ = vbat_gpio;
    signal_gpio_ = signal_gpio;
  }
  void set_ripropi_ohm(float ohm) { this->ripropi_ohm_ = ohm; }
  void set_vbat_ratio(float ratio) { this->vbat_ratio_ = ratio; }
  void set_deep_sleep(deep_sleep::DeepSleepComponent *ds) { this->deep_sleep_ = ds; }
  void set_location(double latitude, double longitude) { this->location_ = feeder_core::GeoLocation{latitude, longitude}; }
  void set_ha_entity(uint8_t input, const std::string &entity_id) { this->ha_entity_[input] = entity_id; }
  void set_feed_counter_entity(const std::string &entity_id) { this->feed_counter_entity_ = entity_id; }
  void set_frost_below(float celsius) { this->frost_below_c_ = celsius; }
  void set_wifi_during_motor(bool on) { this->wifi_during_motor_ = on; }
  void set_project_version(const std::string &v) { this->project_version_ = v; }
  void set_default_schedule(const std::string &s) { this->default_schedule_ = s; }
  void set_default_config(const feeder_core::FeederConfig &c) { this->default_config_ = c; }
  void set_battery_thresholds(uint16_t empty_cell, uint16_t full_cell, uint16_t low_cell, uint16_t ota_min_cell) {
    battery_empty_cell_mv_ = empty_cell;
    battery_full_cell_mv_ = full_cell;
    battery_low_cell_mv_ = low_cell;
    ota_min_cell_mv_ = ota_min_cell;
  }
  void set_timing(uint32_t sync_interval_s, uint32_t max_late_s, uint32_t stay_awake_s, uint32_t ha_connect_timeout_s,
                  uint32_t ha_states_timeout_s, uint32_t update_wait_s, uint8_t update_attempts, uint32_t first_boot_s) {
    sync_interval_s_ = sync_interval_s;
    max_late_s_ = max_late_s;
    stay_awake_s_ = stay_awake_s;
    ha_connect_timeout_s_ = ha_connect_timeout_s;
    ha_states_timeout_s_ = ha_states_timeout_s;
    update_wait_s_ = update_wait_s;
    update_attempts_max_ = update_attempts;
    first_boot_s_ = first_boot_s;
  }

  // --- entities ---
  void set_battery_voltage_sensor(sensor::Sensor *s) { battery_voltage_ = s; }
  void set_battery_load_voltage_sensor(sensor::Sensor *s) { battery_load_voltage_ = s; }
  void set_battery_percent_sensor(sensor::Sensor *s) { battery_percent_ = s; }
  void set_motor_current_avg_sensor(sensor::Sensor *s) { motor_current_avg_ = s; }
  void set_motor_current_peak_sensor(sensor::Sensor *s) { motor_current_peak_ = s; }
  void set_run_time_sensor(sensor::Sensor *s) { run_time_ = s; }
  void set_portions_total_sensor(sensor::Sensor *s) { portions_total_ = s; }
  void set_last_portions_sensor(sensor::Sensor *s) { last_portions_ = s; }
  void set_heartbeat_sensor(sensor::Sensor *s) { heartbeat_ = s; }
  void set_last_feed_text(text_sensor::TextSensor *s) { last_feed_ = s; }
  void set_last_result_text(text_sensor::TextSensor *s) { last_result_ = s; }
  void set_error_text(text_sensor::TextSensor *s) { error_ = s; }
  void set_next_feed_text(text_sensor::TextSensor *s) { next_feed_ = s; }
  void set_last_sync_text(text_sensor::TextSensor *s) { last_sync_ = s; }
  void set_schedule_text(text_sensor::TextSensor *s) { schedule_text_ = s; }
  void set_applied_schedule_text(text_sensor::TextSensor *s) { applied_schedule_ = s; }
  void set_applied_config_text(text_sensor::TextSensor *s) { applied_config_ = s; }
  void set_applied_pause_text(text_sensor::TextSensor *s) { applied_pause_ = s; }
  void set_feed_done_text(text_sensor::TextSensor *s) { feed_done_ = s; }
  void set_awake_text(text_sensor::TextSensor *s) { awake_text_ = s; }
  void set_project_version_text(text_sensor::TextSensor *s) { project_version_text_ = s; }
  void set_last_awake_sensor(sensor::Sensor *s) { last_awake_ = s; }
  void set_ha_connect_sensor(sensor::Sensor *s) { ha_connect_ = s; }
  void set_wake_reason_text(text_sensor::TextSensor *s) { wake_reason_ = s; }
  void set_clock_source_text(text_sensor::TextSensor *s) { clock_source_ = s; }
  void set_calibration_text(text_sensor::TextSensor *s) { calibration_ = s; }
  void set_driver_fault_text(text_sensor::TextSensor *s) { driver_fault_text_ = s; }

  // --- component ---
  float get_setup_priority() const override { return setup_priority::LATE; }
  void setup() override;
  void loop() override;
  void dump_config() override;
  void on_ota_global_state(ota::OTAState state, float progress, uint8_t error, ota::OTAComponent *comp) override;

  // buttons (only reachable while the board is awake and connected)
  void request_sleep();
  void request_calibration();
  void request_stay_awake();
  void set_stay_awake_switch(FeederSwitch *sw) { this->stay_switch_ = sw; }

 protected:
  // hardware
  void motor_hw_init_();
  void motor_drive_(feeder_core::Drive drive, uint16_t duty_permille);
  void set_gain_(feeder_core::Gain gain);
  void set_current_limit_(bool on);
  void power_aux_(bool on);
  bool adc_init_();
  uint32_t read_mv_(adc_channel_t channel, adc_cali_handle_t cali);
  uint32_t read_vbat_mv_();
  uint32_t read_vbat_rest_mv_();
  bool poll_button_awake_();
  uint32_t read_current_ma_();
  void prepare_pins_for_sleep_();
  void sensor_power_(bool on);
  uint32_t read_signal_mv_();
  static void switch_isr_(FeederComponent *self);

  // flow
  void start_feeding_(uint32_t portions, const char *source);
  void loop_feeding_();
  void sample_fault_(bool low, feeder_core::Drive drive, uint32_t now_ms);
  void start_calibration_(const feeder_core::CalibrateRequest &req);
  void loop_calibration_();
  void after_motor_();
  void start_wifi_();
  void subscribe_ha_();
  void on_ha_state_(uint8_t input, const std::string &state);
  bool all_ha_states_received_() const;
  void process_ha_();
  void apply_settings_();
  void handle_feed_request_();
  void update_stay_reasons_();
  void ha_action_(const char *service, const std::string &entity_id, const char *key = nullptr,
                  const std::string &value = "");
  void poll_sntp_();
  void start_sntp_();
  void publish_states_();
  void go_to_sleep_();
  void record_error_(const std::string &error);
  bool connected_() const;
  bool wifi_connected_() const;
  // persistence
  void load_state_();
  void save_state_(bool commit_now);
  void store_feed_record_();
  std::string iso_time_(int64_t utc) const;
  std::optional<feeder_core::GeoLocation> location_opt_() const { return this->location_; }

  // configuration
  std::string device_name_;
  std::string tz_text_;
  std::string ntp_server_;
  uint8_t cells_{4};
  InternalGPIOPin *in1_{nullptr};
  InternalGPIOPin *in2_{nullptr};
  InternalGPIOPin *enable_{nullptr};
  InternalGPIOPin *gainsel_{nullptr};
  InternalGPIOPin *fault_{nullptr};
  InternalGPIOPin *switch_{nullptr};  // Schmitt-trigger output of the rotation sensor
  InternalGPIOPin *drive_{nullptr};
  InternalGPIOPin *imode_{nullptr};
  bool active_current_limit_{true};
  InternalGPIOPin *bias_{nullptr};
  uint8_t signal_gpio_{5};
  InternalGPIOPin *button_{nullptr};
  InternalGPIOPin *led_{nullptr};
  uint8_t ipropi_gpio_{2};
  uint8_t vbat_gpio_{3};
  float ripropi_ohm_{3600.0f};
  float vbat_ratio_{147.0f / 47.0f};
  deep_sleep::DeepSleepComponent *deep_sleep_{nullptr};
  std::optional<feeder_core::GeoLocation> location_;
  std::string ha_entity_[HA_INPUT_COUNT];
  std::string feed_counter_entity_;
  float frost_below_c_{0.0f};
  bool wifi_during_motor_{false};
  std::string project_version_;
  std::string default_schedule_;
  feeder_core::FeederConfig default_config_;
  uint16_t battery_empty_cell_mv_{1050};
  uint16_t battery_full_cell_mv_{1550};
  uint16_t battery_low_cell_mv_{1150};
  uint16_t ota_min_cell_mv_{1250};
  uint32_t sync_interval_s_{24 * 3600};
  uint32_t max_late_s_{3600};
  uint32_t stay_awake_s_{1800};
  uint32_t ha_connect_timeout_s_{60};
  uint32_t ha_states_timeout_s_{5};
  uint32_t update_wait_s_{900};
  uint8_t update_attempts_max_{2};
  uint32_t first_boot_s_{600};

  // entities
  sensor::Sensor *battery_voltage_{nullptr};
  sensor::Sensor *battery_load_voltage_{nullptr};
  sensor::Sensor *battery_percent_{nullptr};
  sensor::Sensor *motor_current_avg_{nullptr};
  sensor::Sensor *motor_current_peak_{nullptr};
  sensor::Sensor *run_time_{nullptr};
  sensor::Sensor *portions_total_{nullptr};
  sensor::Sensor *last_portions_{nullptr};
  sensor::Sensor *heartbeat_{nullptr};
  text_sensor::TextSensor *last_feed_{nullptr};
  text_sensor::TextSensor *last_result_{nullptr};
  text_sensor::TextSensor *error_{nullptr};
  text_sensor::TextSensor *next_feed_{nullptr};
  text_sensor::TextSensor *last_sync_{nullptr};
  text_sensor::TextSensor *schedule_text_{nullptr};
  text_sensor::TextSensor *applied_schedule_{nullptr};
  text_sensor::TextSensor *applied_config_{nullptr};
  text_sensor::TextSensor *applied_pause_{nullptr};
  text_sensor::TextSensor *feed_done_{nullptr};
  text_sensor::TextSensor *awake_text_{nullptr};
  text_sensor::TextSensor *project_version_text_{nullptr};
  sensor::Sensor *last_awake_{nullptr};
  sensor::Sensor *ha_connect_{nullptr};
  text_sensor::TextSensor *wake_reason_{nullptr};
  text_sensor::TextSensor *clock_source_{nullptr};
  text_sensor::TextSensor *calibration_{nullptr};
  text_sensor::TextSensor *driver_fault_text_{nullptr};

  // runtime
  PersistentState state_;
  ESPPreferenceObject pref_;
  // The last feed, in its own NVS entry so the main state keeps its layout (published every check-in).
  feeder_core::FeedRecord feed_record_;
  ESPPreferenceObject feed_pref_;
  feeder_core::TimeZone tz_;
  feeder_core::Schedule schedule_;
  feeder_core::PortionRunner runner_;
  HighFrequencyLoopRequester high_freq_;
  Phase phase_{Phase::START};
  uint32_t phase_start_ms_{0};
  bool clock_ok_{false};
  bool need_sntp_{false};
  bool sntp_running_{false};
  uint32_t sntp_start_ms_{0};
  int64_t sntp_rtc_before_{0};
  bool want_wifi_{false};
  bool subscribed_{false};
  // Latest helper states from Home Assistant; `received` is reset per connection.
  std::string ha_state_[HA_INPUT_COUNT];
  bool ha_received_[HA_INPUT_COUNT]{};
  bool ha_dirty_{false};
  bool ha_session_ok_{false};   // HA connected and its states arrived during this wake
  uint32_t wifi_connected_ms_{0};
  uint32_t api_connected_ms_{0};
  std::string wake_reason_str_{"reset"};
  std::string last_error_;
  std::string last_result_str_;
  std::string calibration_json_;
  // Scheduled portions due at this wake that wait for the frost check (connect first).
  uint32_t scheduled_pending_{0};
  uint32_t pending_portions_{0};
  uint32_t portions_done_{0};
  uint32_t portions_this_run_{0};
  bool pending_calibration_{false};
  feeder_core::CalibrateRequest calibration_req_;
  // Stay-awake reasons and the moment the board falls asleep anyway.
  bool stay_flag_{false};
  bool stay_update_{false};
  bool stay_first_boot_{false};
  bool sleep_requested_{false};
  bool ota_running_{false};
  bool report_sent_{false};
  bool stay_flag_ended_{false};
  // Switched on from the device page, the helper not yet seen "on": keep the flag until it is.
  bool stay_switch_pending_{false};
  FeederSwitch *stay_switch_{nullptr};
  void publish_stay_switch_();
  bool update_decided_{false};
  uint32_t awake_since_ms_{0};
  uint32_t stay_flag_since_ms_{0};
  uint32_t update_wait_since_ms_{0};
  bool fault_seen_{false};
  // nFAULT diagnostics of this wake's feed (V30); only published when the motor ran.
  feeder_core::FaultLog fault_log_;
  bool fault_log_valid_{false};
  uint8_t portion_index_{0};       // 1-based portion of this feed
  uint32_t portion_start_ms_{0};
  // measurements
  uint32_t vbat_rest_mv_{0};
  bool button_armed_{false};         // button seen released while awake
  uint32_t button_low_since_ms_{0};
  uint32_t vbat_load_mv_{0};
  uint32_t last_avg_ma_{0};
  uint32_t last_peak_ma_{0};
  uint32_t last_run_ms_{0};
  int64_t last_feed_utc_{0};
  // calibration accumulators
  uint32_t cal_start_ms_{0};
  uint32_t cal_inrush_ma_{0};
  uint64_t cal_sum_ma_{0};
  uint32_t cal_samples_{0};
  uint32_t cal_peak_ma_{0};
  uint32_t cal_min_vbat_mv_{0};
  std::vector<uint32_t> cal_edges_ms_;
  // switch edges (ISR)
  volatile uint32_t edges_{0};
  volatile uint32_t last_edge_us_{0};
  volatile bool last_level_active_{false};
  ISRInternalGPIOPin switch_isr_pin_;
  uint32_t debounce_us_{20000};
  bool switch_active_low_{true};
  bool count_on_leave_{false};
  // ADC
  adc_oneshot_unit_handle_t adc_{nullptr};
  adc_cali_handle_t cali_ipropi_{nullptr};
  adc_cali_handle_t cali_vbat_{nullptr};
  adc_channel_t ch_ipropi_{ADC_CHANNEL_2};
  adc_channel_t ch_vbat_{ADC_CHANNEL_3};
  adc_channel_t ch_signal_{ADC_CHANNEL_5};
  adc_cali_handle_t cali_signal_{nullptr};
  uint32_t cal_sig_min_mv_{0};
  uint32_t cal_sig_max_mv_{0};
  feeder_core::Gain active_gain_{feeder_core::Gain::LOW_GAIN};
  bool motor_hw_ready_{false};
};

}  // namespace feeder
}  // namespace esphome
