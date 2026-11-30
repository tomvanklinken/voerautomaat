#pragma once

#include <string>
#include <vector>

#include "esphome/core/component.h"
#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/preferences.h"
#include "esphome/components/deep_sleep/deep_sleep_component.h"
#include "esphome/components/sensor/sensor.h"
#include "esphome/components/text_sensor/text_sensor.h"
#ifdef USE_FEEDER_HTTP_OTA
#include "esphome/components/http_request/ota/ota_http_request.h"
#endif

#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"

#include "feeder_core.h"

namespace esphome {
namespace feeder {

// Everything that must survive deep sleep and battery changes. Stored in NVS via ESPHome
// preferences; written only when it changes (a handful of times per day).
struct PersistentState {
  int64_t last_done_utc{0};      // last scheduled feed that was started (written before the motor runs)
  int64_t last_sync_utc{0};      // last successful Wi-Fi/MQTT session
  int64_t pause_until_utc{0};
  int64_t fed_day{0};            // local day number of fed_today
  uint32_t fed_today{0};
  uint32_t portions_total{0};
  uint32_t schedule_crc{0};
  uint32_t config_crc{0};
  uint32_t pause_crc{0};
  uint32_t ota_mode_crc{0};
  uint8_t ota_mode{0};
  uint8_t has_config{0};
  char schedule[256]{};
  char ota_md5[33]{};            // md5 of the last firmware flashed via the ota topic
  feeder_core::FeederConfig config;
};

enum class Phase : uint8_t {
  START,
  FEEDING,
  CALIBRATING,
  WIFI_CONNECT,
  MQTT_CONNECT,
  WAIT_INBOX,
  SNTP,
  PUBLISH,
  WAIT_FLUSH,
  STAY_AWAKE,
  OTA,
  SLEEP,
};

class FeederComponent : public Component {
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
#ifdef USE_FEEDER_HTTP_OTA
  void set_ota(http_request::OtaHttpRequestComponent *ota) { this->ota_ = ota; }
#endif
  void set_default_schedule(const std::string &s) { this->default_schedule_ = s; }
  void set_default_config(const feeder_core::FeederConfig &c) { this->default_config_ = c; }
  void set_battery_thresholds(uint16_t empty_cell, uint16_t full_cell, uint16_t low_cell, uint16_t ota_min_cell) {
    battery_empty_cell_mv_ = empty_cell;
    battery_full_cell_mv_ = full_cell;
    battery_low_cell_mv_ = low_cell;
    ota_min_cell_mv_ = ota_min_cell;
  }
  void set_timing(uint32_t sync_interval_s, uint32_t max_late_s, uint32_t stay_awake_s) {
    sync_interval_s_ = sync_interval_s;
    max_late_s_ = max_late_s;
    stay_awake_s_ = stay_awake_s;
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
  void set_schedule_checksum_text(text_sensor::TextSensor *s) { schedule_checksum_ = s; }
  void set_config_checksum_text(text_sensor::TextSensor *s) { config_checksum_ = s; }
  void set_wake_reason_text(text_sensor::TextSensor *s) { wake_reason_ = s; }
  void set_clock_source_text(text_sensor::TextSensor *s) { clock_source_ = s; }
  void set_calibration_text(text_sensor::TextSensor *s) { calibration_ = s; }

  // --- component ---
  float get_setup_priority() const override { return setup_priority::LATE; }
  void setup() override;
  void loop() override;
  void dump_config() override;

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
  uint32_t read_current_ma_();
  void prepare_pins_for_sleep_();
  void sensor_power_(bool on);
  uint32_t read_signal_mv_();
  static void switch_isr_(FeederComponent *self);

  // flow
  void start_feeding_(uint32_t portions, const char *source);
  void loop_feeding_();
  void start_calibration_(const feeder_core::CalibrateRequest &req);
  void loop_calibration_();
  void start_wifi_();
  void on_mqtt_connected_();
  void on_message_(const std::string &topic, const std::string &payload);
  void process_inbox_();
  void publish_states_();
  void go_to_sleep_();
  void record_error_(const std::string &error);
  bool motor_work_pending_() const { return pending_portions_ > 0 || pending_calibration_; }

  // persistence
  void load_state_();
  void save_state_(bool commit_now);
  std::string topic_(const char *suffix) const;
  std::string iso_time_(int64_t utc) const;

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
#ifdef USE_FEEDER_HTTP_OTA
  http_request::OtaHttpRequestComponent *ota_{nullptr};
#endif
  std::string default_schedule_;
  feeder_core::FeederConfig default_config_;
  uint16_t battery_empty_cell_mv_{1050};
  uint16_t battery_full_cell_mv_{1550};
  uint16_t battery_low_cell_mv_{1150};
  uint16_t ota_min_cell_mv_{1250};
  uint32_t sync_interval_s_{24 * 3600};
  uint32_t max_late_s_{3600};
  uint32_t stay_awake_s_{300};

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
  text_sensor::TextSensor *schedule_checksum_{nullptr};
  text_sensor::TextSensor *config_checksum_{nullptr};
  text_sensor::TextSensor *wake_reason_{nullptr};
  text_sensor::TextSensor *clock_source_{nullptr};
  text_sensor::TextSensor *calibration_{nullptr};

  // runtime
  PersistentState state_;
  ESPPreferenceObject pref_;
  feeder_core::TimeZone tz_;
  feeder_core::Schedule schedule_;
  feeder_core::SyncTracker sync_;
  feeder_core::PortionRunner runner_;
  HighFrequencyLoopRequester high_freq_;
  Phase phase_{Phase::START};
  uint32_t phase_start_ms_{0};
  bool clock_ok_{false};
  bool need_sntp_{false};
  int64_t sntp_rtc_before_{0};
  uint32_t sntp_ms_before_{0};
  bool want_wifi_{false};
  bool subscribed_{false};
  bool flush_marker_sent_{false};
  std::string nonce_;
  std::string flush_nonce_;
  std::string wake_reason_str_{"reset"};
  std::string last_error_;
  std::string last_result_str_;
  std::string calibration_json_;
  struct Pending {
    feeder_core::Topic topic;
    std::string payload;
  };
  std::vector<Pending> inbox_;
  uint32_t pending_portions_{0};
  uint32_t portions_done_{0};
  uint32_t portions_this_run_{0};
  bool pending_calibration_{false};
  feeder_core::CalibrateRequest calibration_req_;
  bool ota_pending_{false};
  std::string ota_url_;
  std::string ota_md5_;
  bool stay_awake_{false};
  bool stay_for_ota_mode_{false};
  bool fault_seen_{false};
  uint32_t stay_awake_until_ms_{0};
  bool button_held_checked_{false};
  // measurements
  uint32_t vbat_rest_mv_{0};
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
