#include "feeder.h"

#include <algorithm>
#include <cinttypes>
#include <ctime>
#include <sys/time.h>

#include "esphome/core/application.h"
#include "esphome/core/log.h"
#include "esphome/components/api/api_server.h"
#include "esphome/components/wifi/wifi_component.h"

#include "driver/gpio.h"
#include "driver/ledc.h"
#include "driver/rtc_io.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_sleep.h"
#include "esp_sntp.h"
#include "esp_system.h"
#include "soc/rtc.h"

namespace esphome {
namespace feeder {

static const char *const TAG = "feeder";

using namespace feeder_core;

// Survives deep sleep (not a power-on reset). Used for the clock-retry back-off and to recognise a
// brownout that happened while the motor was running.
static RTC_DATA_ATTR uint32_t rtc_clock_retry_attempt = 0;
static RTC_DATA_ATTR uint32_t rtc_motor_running = 0;
static RTC_DATA_ATTR uint32_t rtc_wake_counter = 0;
// How long the previous wake lasted (boot to sleep), reported at the next check-in (battery budget).
static RTC_DATA_ATTR uint32_t rtc_last_awake_ms = 0;

// Changed with the native-API rework (new PersistentState layout): the first boot of this firmware
// starts from the YAML defaults.
static constexpr uint32_t PREF_HASH = 0x7EEDE202;
static constexpr uint32_t FEED_PREF_HASH = 0x7EEDF001;  // FeedRecord, separate from PersistentState
static constexpr ledc_timer_t PWM_TIMER = LEDC_TIMER_1;
static constexpr ledc_channel_t PWM_CH_IN1 = LEDC_CHANNEL_4;
static constexpr ledc_channel_t PWM_CH_IN2 = LEDC_CHANNEL_5;
static constexpr uint32_t PWM_FREQ_HZ = 20000;  // above hearing; DRV8213 allows up to 100 kHz
static constexpr uint32_t PWM_MAX = (1u << 10) - 1;
static constexpr uint32_t WIFI_TIMEOUT_MS = 30000;
static constexpr uint32_t SNTP_TIMEOUT_MS = 15000;
// Time for the API to send the last states before the radio goes off. The API batches messages
// every batch_delay (10 ms in common/feeder.yaml); the shutdown then sends a disconnect and waits
// for Home Assistant to close the connection.
static constexpr uint32_t FLUSH_MS = 150;
static constexpr uint32_t CALIBRATION_RUN_MS = 20000;
static constexpr uint32_t BUTTON_PRESS_MS = 50;  // debounce for a press while awake
static constexpr uint32_t DRIVER_WAKE_MS = 1;    // brake before the first portion: > tWAKE + one PWM period

// ---------------------------------------------------------------------------------------------
// Hardware
// ---------------------------------------------------------------------------------------------

void FeederComponent::motor_hw_init_() {
  // Release the deep-sleep hold only after the pins are configured low, otherwise they glitch.
  for (InternalGPIOPin *p : {this->in1_, this->in2_, this->enable_}) {
    gpio_num_t g = static_cast<gpio_num_t>(p->get_pin());
    gpio_set_level(g, 0);
    gpio_set_direction(g, GPIO_MODE_OUTPUT);
    gpio_hold_dis(g);
  }
  gpio_hold_dis(static_cast<gpio_num_t>(this->gainsel_->get_pin()));

  ledc_timer_config_t timer = {};
  timer.speed_mode = LEDC_LOW_SPEED_MODE;
  timer.duty_resolution = LEDC_TIMER_10_BIT;
  timer.timer_num = PWM_TIMER;
  timer.freq_hz = PWM_FREQ_HZ;
  timer.clk_cfg = LEDC_AUTO_CLK;
  if (ledc_timer_config(&timer) != ESP_OK) {
    ESP_LOGE(TAG, "LEDC timer config failed");
    return;
  }
  const ledc_channel_t channels[2] = {PWM_CH_IN1, PWM_CH_IN2};
  InternalGPIOPin *pins[2] = {this->in1_, this->in2_};
  for (int i = 0; i < 2; i++) {
    ledc_channel_config_t ch = {};
    ch.gpio_num = pins[i]->get_pin();
    ch.speed_mode = LEDC_LOW_SPEED_MODE;
    ch.channel = channels[i];
    ch.intr_type = LEDC_INTR_DISABLE;
    ch.timer_sel = PWM_TIMER;
    ch.duty = 0;
    ch.hpoint = 0;
    if (ledc_channel_config(&ch) != ESP_OK) {
      ESP_LOGE(TAG, "LEDC channel config failed");
      return;
    }
  }
  this->motor_hw_ready_ = true;
}

// Drive/brake PWM (slow decay), as recommended in the DRV8213 datasheet §8.4.1: forward is IN1 = 1
// with IN2 = PWM-inverted, so the off-time brakes instead of coasting and IPROPI stays valid.
void FeederComponent::motor_drive_(Drive drive, uint16_t duty_permille) {
  if (!this->motor_hw_ready_)
    return;
  const uint32_t on = PWM_MAX * std::min<uint32_t>(duty_permille, 1000) / 1000;
  uint32_t d1 = 0;
  uint32_t d2 = 0;
  switch (drive) {
    case Drive::COAST:
      break;
    case Drive::FORWARD:
      d1 = PWM_MAX + 1;  // 100 %
      d2 = PWM_MAX - on;
      break;
    case Drive::REVERSE:
      d1 = PWM_MAX - on;
      d2 = PWM_MAX + 1;
      break;
    case Drive::BRAKE:
      d1 = d2 = PWM_MAX + 1;
      break;
  }
  ledc_set_duty(LEDC_LOW_SPEED_MODE, PWM_CH_IN1, d1);
  ledc_update_duty(LEDC_LOW_SPEED_MODE, PWM_CH_IN1);
  ledc_set_duty(LEDC_LOW_SPEED_MODE, PWM_CH_IN2, d2);
  ledc_update_duty(LEDC_LOW_SPEED_MODE, PWM_CH_IN2);
}

// GAINSEL is a tri-level input: low, high, or high impedance (pin as input).
void FeederComponent::set_gain_(Gain gain) {
  gpio_num_t g = static_cast<gpio_num_t>(this->gainsel_->get_pin());
  gpio_set_pull_mode(g, GPIO_FLOATING);
  switch (gain) {
    case Gain::LOW_GAIN:
      gpio_set_level(g, 0);
      gpio_set_direction(g, GPIO_MODE_OUTPUT);
      break;
    case Gain::HIGH_GAIN:
      gpio_set_level(g, 1);
      gpio_set_direction(g, GPIO_MODE_OUTPUT);
      break;
    case Gain::MID_GAIN:
      gpio_set_direction(g, GPIO_MODE_INPUT);
      break;
  }
  this->active_gain_ = gain;
}

// IMODE: input (floating) = 10 kΩ pull-up to SW3V3 = regulation on (also the state during reset
// and boot); output low = regulation off. Set before SW3V3 comes up, in case the driver latches
// its configuration pins at power-up (the datasheet does not say; see docs/datasheet-notes.md).
void FeederComponent::set_current_limit_(bool on) {
  gpio_num_t g = static_cast<gpio_num_t>(this->imode_->get_pin());
  gpio_set_pull_mode(g, GPIO_FLOATING);
  if (on) {
    gpio_set_direction(g, GPIO_MODE_INPUT);
  } else {
    gpio_set_level(g, 0);
    gpio_set_direction(g, GPIO_MODE_OUTPUT);
  }
  this->active_current_limit_ = on;
}

// SW3V3 powers the driver logic (VCC), sensor supply, VREF divider, pull-ups and the battery
// divider switch. Off means the motor driver is unpowered and cannot drive the motor.
void FeederComponent::power_aux_(bool on) {
  gpio_num_t g = static_cast<gpio_num_t>(this->enable_->get_pin());
  gpio_set_direction(g, GPIO_MODE_OUTPUT);
  gpio_set_level(g, on ? 1 : 0);
  if (on)
    delay(2);  // DRV8213 tWAKE 250 µs, divider RC 0.3 ms
}

bool FeederComponent::adc_init_() {
  adc_oneshot_unit_init_cfg_t init = {};
  init.unit_id = ADC_UNIT_1;
  init.ulp_mode = ADC_ULP_MODE_DISABLE;
  if (adc_oneshot_new_unit(&init, &this->adc_) != ESP_OK)
    return false;
  adc_unit_t unit;
  if (adc_oneshot_io_to_channel(this->ipropi_gpio_, &unit, &this->ch_ipropi_) != ESP_OK ||
      adc_oneshot_io_to_channel(this->vbat_gpio_, &unit, &this->ch_vbat_) != ESP_OK ||
      adc_oneshot_io_to_channel(this->signal_gpio_, &unit, &this->ch_signal_) != ESP_OK)
    return false;
  // IPROPI full scale is ~1.1 V (VREF 1.18 V clamp): 2.5 dB range (0..1.3 V).
  // Battery divider gives at most 2.1 V: 12 dB range.
  struct {
    adc_channel_t ch;
    adc_atten_t atten;
    adc_cali_handle_t *cali;
  } cfgs[3] = {{this->ch_ipropi_, ADC_ATTEN_DB_2_5, &this->cali_ipropi_},
               {this->ch_vbat_, ADC_ATTEN_DB_12, &this->cali_vbat_},
               {this->ch_signal_, ADC_ATTEN_DB_12, &this->cali_signal_}};  // raw sensor SIGNAL, 0..3.3 V
  for (auto &c : cfgs) {
    adc_oneshot_chan_cfg_t cc = {};
    cc.atten = c.atten;
    cc.bitwidth = ADC_BITWIDTH_DEFAULT;
    if (adc_oneshot_config_channel(this->adc_, c.ch, &cc) != ESP_OK)
      return false;
    adc_cali_curve_fitting_config_t cal = {};
    cal.unit_id = ADC_UNIT_1;
    cal.chan = c.ch;
    cal.atten = c.atten;
    cal.bitwidth = ADC_BITWIDTH_DEFAULT;
    if (adc_cali_create_scheme_curve_fitting(&cal, c.cali) != ESP_OK)
      *c.cali = nullptr;
  }
  return true;
}

uint32_t FeederComponent::read_mv_(adc_channel_t channel, adc_cali_handle_t cali) {
  if (this->adc_ == nullptr)
    return 0;
  int raw = 0;
  if (adc_oneshot_read(this->adc_, channel, &raw) != ESP_OK)
    return 0;
  int mv = 0;
  if (cali == nullptr || adc_cali_raw_to_voltage(cali, raw, &mv) != ESP_OK)
    mv = raw * 1000 / 4095;  // uncalibrated fallback
  return static_cast<uint32_t>(std::max(mv, 0));
}

uint32_t FeederComponent::read_vbat_mv_() {
  return static_cast<uint32_t>(this->read_mv_(this->ch_vbat_, this->cali_vbat_) * this->vbat_ratio_);
}

// Battery voltage with the motor off, SW3V3 (and so the divider switch Q4) already on. One reading
// was used before and came out ~0.7 V low on some power-ups (4.38 V on a 5.06 V supply, below the
// voltage under load of the same run). Settle longer, drop the first conversion, take the median.
uint32_t FeederComponent::read_vbat_rest_mv_() {
  delay(10);
  this->read_vbat_mv_();
  std::vector<uint32_t> samples;
  for (int i = 0; i < 7; i++) {
    samples.push_back(this->read_vbat_mv_());
    delayMicroseconds(200);
  }
  return median_u32(samples);
}

uint32_t FeederComponent::read_signal_mv_() { return this->read_mv_(this->ch_signal_, this->cali_signal_); }

// Powers the rotation sensor only while the motor runs: DRIVE (IR LED / hall supply) and the
// 47 kΩ bias on SIGNAL. Off = both pins floating, so no sensor current in deep sleep, whichever
// way the COM jumper is set.
void FeederComponent::sensor_power_(bool on) {
  const SensorBias b = sensor_bias(this->state_.config.sensor_type, this->state_.config.com_to_vcc);
  auto apply = [](InternalGPIOPin *pin, PinLevel level) {
    gpio_num_t g = static_cast<gpio_num_t>(pin->get_pin());
    gpio_set_pull_mode(g, GPIO_FLOATING);
    if (level == PinLevel::FLOAT) {
      gpio_set_direction(g, GPIO_MODE_INPUT);
    } else {
      gpio_set_level(g, level == PinLevel::HIGH ? 1 : 0);
      gpio_set_direction(g, GPIO_MODE_OUTPUT);
    }
  };
  apply(this->drive_, on ? b.drive : PinLevel::FLOAT);
  apply(this->bias_, on ? b.bias : PinLevel::FLOAT);
  if (on)
    delay(2);  // phototransistor and RC settle
}

uint32_t FeederComponent::read_current_ma_() {
  static const float GAIN_UA_PER_A[3] = {205.0f, 1050.0f, 4900.0f};  // DRV8213 table 8-3
  const float v = this->read_mv_(this->ch_ipropi_, this->cali_ipropi_) / 1000.0f;
  const float i_a = v / this->ripropi_ohm_ / (GAIN_UA_PER_A[static_cast<int>(this->active_gain_)] * 1e-6f);
  return static_cast<uint32_t>(i_a * 1000.0f);
}

void IRAM_ATTR FeederComponent::switch_isr_(FeederComponent *self) {
  const uint32_t now = static_cast<uint32_t>(micros());
  const bool level = self->switch_isr_pin_.digital_read();
  const bool active = self->switch_active_low_ ? !level : level;
  if (active == self->last_level_active_)
    return;
  if (now - self->last_edge_us_ < self->debounce_us_)
    return;
  self->last_edge_us_ = now;
  self->last_level_active_ = active;
  // One revolution ends on entering the active state (switch pressed / slot reached) or, with
  // stop_on_leave, on leaving it.
  if (active != self->count_on_leave_)
    self->edges_ = self->edges_ + 1;
}

void FeederComponent::prepare_pins_for_sleep_() {
  this->motor_drive_(Drive::COAST, 0);
  if (this->motor_hw_ready_) {
    ledc_stop(LEDC_LOW_SPEED_MODE, PWM_CH_IN1, 0);
    ledc_stop(LEDC_LOW_SPEED_MODE, PWM_CH_IN2, 0);
  }
  // Hold IN1/IN2 and SW3V3 low during deep sleep (the external 100 kΩ pull-downs do the same
  // job during reset and when the chip is unpowered). GAINSEL floats: the driver has no VCC.
  for (InternalGPIOPin *p : {this->in1_, this->in2_, this->enable_}) {
    gpio_num_t g = static_cast<gpio_num_t>(p->get_pin());
    gpio_reset_pin(g);
    gpio_set_direction(g, GPIO_MODE_OUTPUT);
    gpio_set_level(g, 0);
    gpio_hold_en(g);
  }
  for (InternalGPIOPin *p : {this->gainsel_, this->drive_, this->bias_, this->imode_}) {
    gpio_num_t g = static_cast<gpio_num_t>(p->get_pin());
    gpio_reset_pin(g);
    gpio_set_direction(g, GPIO_MODE_INPUT);
    gpio_set_pull_mode(g, GPIO_FLOATING);
  }
  this->led_->digital_write(false);
}

// ---------------------------------------------------------------------------------------------
// Persistence
// ---------------------------------------------------------------------------------------------

namespace {
void copy_text(char *dst, size_t size, const std::string &src) { snprintf(dst, size, "%s", src.c_str()); }
}  // namespace

void FeederComponent::load_state_() {
  this->pref_ = global_preferences->make_preference<PersistentState>(PREF_HASH, true);
  if (!this->pref_.load(&this->state_)) {
    ESP_LOGI(TAG, "No stored state, using defaults");
    this->state_ = PersistentState{};
    this->state_.config = this->default_config_;
    copy_text(this->state_.applied_schedule, sizeof(this->state_.applied_schedule), this->default_schedule_);
  }
  if (!this->state_.has_config)
    this->state_.config = this->default_config_;
  ParseResult r = parse_schedule(this->state_.applied_schedule);
  if (!r.ok) {
    ESP_LOGW(TAG, "Stored schedule invalid (%s), falling back to default", r.error.c_str());
    copy_text(this->state_.applied_schedule, sizeof(this->state_.applied_schedule), this->default_schedule_);
    r = parse_schedule(this->default_schedule_);
  }
  this->schedule_ = r.schedule;
  this->feed_pref_ = global_preferences->make_preference<FeedRecord>(FEED_PREF_HASH, true);
  if (!this->feed_pref_.load(&this->feed_record_))
    this->feed_record_ = FeedRecord{};
  if (schedule_uses_sun(this->schedule_) && !this->location_.has_value())
    this->record_error_("schema_zon_zonder_locatie");
}

void FeederComponent::save_state_(bool commit_now) {
  this->pref_.save(&this->state_);
  if (commit_now)
    global_preferences->sync();
}

// Keep this wake's feed (or skipped feed) so every later check-in can publish it again.
void FeederComponent::store_feed_record_() {
  if (this->last_feed_utc_ <= 0)
    return;
  FeedOutcome o;
  o.utc = this->last_feed_utc_;
  o.portions = static_cast<uint8_t>(std::min<uint32_t>(this->portions_done_, UINT8_MAX));
  o.result = this->last_result_str_;
  o.motor_ran = this->fault_log_valid_;  // the driver was powered for this feed
  o.avg_ma = this->last_avg_ma_;
  o.peak_ma = this->last_peak_ma_;
  o.run_ms = this->last_run_ms_;
  o.vbat_load_mv = this->vbat_load_mv_;
  o.driver_fault = format_fault_log(this->fault_log_);
  record_feed(this->feed_record_, o);
  this->feed_pref_.save(&this->feed_record_);
  global_preferences->sync();
}

std::string FeederComponent::iso_time_(int64_t utc) const {
  if (utc <= 0)
    return "";
  LocalTime lt = to_local(utc, this->tz_);
  const int32_t off = utc_offset_at(utc, this->tz_);
  char buf[40];
  snprintf(buf, sizeof(buf), "%04d-%02d-%02dT%02d:%02d:%02d%c%02d:%02d", lt.year, lt.month, lt.day, lt.hour,
           lt.minute, lt.second, off >= 0 ? '+' : '-', static_cast<int>(std::abs(off) / 3600),
           static_cast<int>((std::abs(off) / 60) % 60));
  return buf;
}

// ---------------------------------------------------------------------------------------------
// Setup: decide what this wake cycle has to do
// ---------------------------------------------------------------------------------------------

void FeederComponent::setup() {
  auto tz = parse_posix_tz(this->tz_text_);
  if (!tz.has_value()) {
    ESP_LOGE(TAG, "Invalid time zone '%s', using UTC", this->tz_text_.c_str());
    tz = TimeZone{};
  }
  this->tz_ = *tz;
  this->awake_since_ms_ = millis();

  // After an ext1 wake the button pad is still routed to the RTC IO mux: give it back first.
  const gpio_num_t button_gpio = static_cast<gpio_num_t>(this->button_->get_pin());
  if (rtc_gpio_is_valid_gpio(button_gpio))
    rtc_gpio_deinit(button_gpio);
  for (InternalGPIOPin *p : {this->led_, this->switch_, this->button_, this->fault_})
    p->setup();
  for (InternalGPIOPin *p : {this->drive_, this->bias_, this->imode_})
    gpio_hold_dis(static_cast<gpio_num_t>(p->get_pin()));
  this->set_current_limit_(true);

  this->motor_hw_init_();
  this->power_aux_(false);
  if (!this->adc_init_())
    ESP_LOGE(TAG, "ADC init failed");
  this->load_state_();
  this->switch_active_low_ = this->state_.config.switch_active_low;
  this->debounce_us_ = this->state_.config.debounce_us;
  this->count_on_leave_ = this->state_.config.stop_on_leave;
  this->sensor_power_(false);
  this->switch_isr_pin_ = this->switch_->to_isr();
  this->switch_->attach_interrupt(&FeederComponent::switch_isr_, this, gpio::INTERRUPT_ANY_EDGE);
  this->led_->digital_write(true);
#ifdef USE_OTA_STATE_LISTENER
  ota::get_global_ota_callback()->add_global_state_listener(this);
#endif
  // Register the helper subscriptions now: Home Assistant asks for them right after it connects.
  this->subscribe_ha_();

  rtc_wake_counter++;
  const int64_t now = ::time(nullptr);
  this->clock_ok_ = clock_valid(now);

  // Wake reason
  const esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
  const esp_reset_reason_t reset = esp_reset_reason();
  bool button = false;
  switch (cause) {
    case ESP_SLEEP_WAKEUP_TIMER:
      this->wake_reason_str_ = "timer";
      break;
    case ESP_SLEEP_WAKEUP_EXT1:
    case ESP_SLEEP_WAKEUP_GPIO:
      this->wake_reason_str_ = "knop";
      button = true;
      break;
    default:
      this->wake_reason_str_ = reset == ESP_RST_BROWNOUT ? "brownout" : (reset == ESP_RST_POWERON ? "aan" : "reset");
      break;
  }
  if (reset == ESP_RST_BROWNOUT && rtc_motor_running) {
    // The motor sagged the battery below the brownout level. The portion is not repeated
    // (last_done_utc and the daily reservation were stored before the motor started).
    this->record_error_("brownout");
  }
  rtc_motor_running = 0;

  // Battery at rest
  this->power_aux_(true);
  this->vbat_rest_mv_ = this->read_vbat_rest_mv_();
  this->power_aux_(false);
  if (battery_low(this->vbat_rest_mv_, this->cells_, this->battery_low_cell_mv_))
    this->record_error_("batterij_laag");

  // Until Home Assistant has connected once (new board, or after this firmware's first flash) the
  // board stays awake for a while, so it can be added in HA.
  if (!this->state_.api_seen) {
    this->stay_first_boot_ = true;
    this->want_wifi_ = true;
  }

  // Scheduled feeds that are due now. last_done_utc moves past them and is committed before
  // anything else happens: a reset from here on can only miss this feed, never repeat it.
  uint32_t portions = 0;
  if (this->clock_ok_) {
    rtc_clock_retry_attempt = 0;
    const int64_t before = this->state_.last_done_utc;
    auto due = due_feeds(this->schedule_, this->tz_, this->state_.last_done_utc, now, this->max_late_s_,
                         this->state_.pause_until_utc, this->location_opt_());
    for (const auto &ev : due) {
      portions += ev.portions;
      this->state_.last_done_utc = std::max(this->state_.last_done_utc, ev.utc);
    }
    // A missed feed that is too old is skipped for good: move last_done past it.
    if (due.empty() && now - this->state_.last_done_utc > static_cast<int64_t>(this->max_late_s_))
      this->state_.last_done_utc = now - this->max_late_s_;
    if (this->state_.last_done_utc != before && portions > 0)
      this->save_state_(true);
  }
  // A button press feeds one portion, but only with a valid clock (V13): without one the daily
  // maximum cannot be counted.
  if (button && this->clock_ok_)
    portions += 1;

  const bool sync_due = now - this->state_.last_sync_utc >= static_cast<int64_t>(this->sync_interval_s_);
  this->want_wifi_ = this->want_wifi_ || !this->clock_ok_ || sync_due || !this->last_error_.empty() ||
                     cause == ESP_SLEEP_WAKEUP_UNDEFINED;
  this->need_sntp_ = !this->clock_ok_ || sync_due;

  if (portions > 0 && !this->ha_entity_[HA_FROST].empty()) {
    // Frost check: ask Home Assistant first, feed afterwards (PROCESS).
    this->scheduled_pending_ = portions;
    this->start_wifi_();
  } else if (portions > 0) {
    this->start_feeding_(portions, button ? "knop" : "schema");
  } else if (this->want_wifi_) {
    this->start_wifi_();
  } else {
    this->phase_ = Phase::SLEEP;
  }
  this->phase_start_ms_ = millis();
}

void FeederComponent::record_error_(const std::string &error) {
  this->last_error_ = error;
  this->want_wifi_ = true;
  ESP_LOGW(TAG, "Error: %s", error.c_str());
}

// ---------------------------------------------------------------------------------------------
// Feeding
// ---------------------------------------------------------------------------------------------

void FeederComponent::start_feeding_(uint32_t portions, const char *source) {
  const int64_t now = ::time(nullptr);
  if (!this->clock_ok_) {
    // Never feed without a valid clock: the daily maximum would count against 1970 (V13).
    this->record_error_("geen_klok");
    this->after_motor_();
    return;
  }
  const int64_t today = to_local(now, this->tz_).day_number;
  const uint32_t allowed =
      reserve_portions(this->state_.daily, today, portions, this->state_.config.max_portions_per_day);
  if (allowed < portions)
    this->record_error_("max_porties_per_dag");
  // Commit the reservation before the motor runs: the daily maximum also holds across a reset.
  this->save_state_(true);
  if (allowed == 0) {
    this->after_motor_();
    return;
  }
  ESP_LOGI(TAG, "Feeding %" PRIu32 " portion(s) (%s)", allowed, source);
  if (!this->wifi_during_motor_ && wifi::global_wifi_component != nullptr &&
      !wifi::global_wifi_component->is_disabled())
    wifi::global_wifi_component->disable();  // no Wi-Fi while the motor runs
  this->pending_portions_ = allowed;
  this->portions_this_run_ = allowed;
  this->portions_done_ = 0;
  this->last_feed_utc_ = now;
  // Driver configuration pins first, then its supply.
  this->set_gain_(this->state_.config.gain);
  this->set_current_limit_(this->state_.config.current_limit);
  this->power_aux_(true);
  this->sensor_power_(true);
  this->vbat_rest_mv_ = this->read_vbat_rest_mv_();  // rest and load from the same moment
  // Wake the driver from auto-sleep before the first motor command (V39): nFAULT was read once low
  // a few µs after the first IN edge, while the driver was still waking (tWAKE <= 250 µs). Brake
  // with the motor standing still draws no current; the motor loop then starts from an awake driver.
  this->motor_drive_(Drive::BRAKE, 0);
  delay(DRIVER_WAKE_MS);
  // nFAULT once before the first motor command: low here is the driver still powering up or
  // waking, not an overcurrent (diagnostics only, V30).
  this->fault_log_ = FaultLog();
  this->fault_log_valid_ = true;
  this->portion_index_ = 1;
  fault_log_sample(this->fault_log_, !this->fault_->digital_read(), 1, 0, FaultPhase::POWER_UP);
  this->vbat_load_mv_ = UINT32_MAX;
  this->last_peak_ma_ = 0;
  this->last_avg_ma_ = 0;
  this->last_run_ms_ = 0;
  this->edges_ = 0;
  this->last_level_active_ = this->switch_active_low_ ? !this->switch_->digital_read() : this->switch_->digital_read();
  PortionLimits lim;
  lim.battery_guard_mv = std::max<uint32_t>(3050, this->state_.config.motor_vbat_min_cell_mv * this->cells_);
  rtc_motor_running = 1;
  this->portion_start_ms_ = millis();
  this->runner_.start(this->state_.config, lim, this->portion_start_ms_);
  this->high_freq_.start();
  this->phase_ = Phase::FEEDING;
  this->phase_start_ms_ = millis();
}

// Diagnostics only: classify the motor phase of an nFAULT sample (V30).
void FeederComponent::sample_fault_(bool low, Drive drive, uint32_t now_ms) {
  const uint32_t ms = now_ms - this->portion_start_ms_;
  FaultPhase phase = FaultPhase::BRAKE;
  if (drive == Drive::FORWARD)
    phase = ms < this->state_.config.ramp_ms ? FaultPhase::SOFT_START : FaultPhase::RUN;
  else if (drive == Drive::REVERSE)
    phase = FaultPhase::REVERSE;
  fault_log_sample(this->fault_log_, low, this->portion_index_, ms, phase);
}

void FeederComponent::loop_feeding_() {
  const uint32_t now = millis();
  const uint32_t vbat = this->read_vbat_mv_();
  const uint32_t ma = this->read_current_ma_();
  MotorCommand cmd = this->runner_.update(now, ma, vbat, this->edges_);
  this->motor_drive_(cmd.drive, cmd.duty_permille);
  // nFAULT (open drain, pulled up to SW3V3): OCP, TSD or VCC UVLO (SLVSGV9 §8.4.4). The driver
  // retries by itself; report it, and record when it happened (diagnostics, V30).
  const bool fault_low = !this->fault_->digital_read();
  this->sample_fault_(fault_low, cmd.drive, now);
  if (!this->fault_seen_ && fault_low) {
    this->fault_seen_ = true;
    this->record_error_("driver_fout");
  }
  if (this->runner_.result() == PortionResult::RUNNING)
    return;

  this->motor_drive_(Drive::BRAKE, 0);
  this->sample_fault_(!this->fault_->digital_read(), Drive::BRAKE, millis());
  this->last_peak_ma_ = std::max(this->last_peak_ma_, this->runner_.peak_ma());
  this->last_avg_ma_ = this->runner_.average_ma();
  this->last_run_ms_ = this->runner_.run_ms();
  this->vbat_load_mv_ = std::min(this->vbat_load_mv_, this->runner_.min_vbat_mv());
  this->last_result_str_ = result_name(this->runner_.result());
  if (this->runner_.result() != PortionResult::OK) {
    this->record_error_(this->last_result_str_);
    // Stop after a failed portion and give the unused reservation back (the failed portion
    // itself counts: it may have dropped food).
    release_portions(this->state_.daily, this->pending_portions_ - 1);
    this->pending_portions_ = 0;
  } else {
    this->portions_done_++;
    this->state_.portions_total++;
    this->pending_portions_--;
  }
  if (this->pending_portions_ > 0) {
    delay(150);  // short brake between portions
    this->sample_fault_(!this->fault_->digital_read(), Drive::BRAKE, millis());
    this->edges_ = 0;
    PortionLimits lim;
    lim.battery_guard_mv = std::max<uint32_t>(3050, this->state_.config.motor_vbat_min_cell_mv * this->cells_);
    this->portion_index_++;
    this->portion_start_ms_ = millis();
    this->runner_.start(this->state_.config, lim, this->portion_start_ms_);
    return;
  }
  // Done: coast (driver auto-sleeps), unpower the driver and the sensor.
  this->motor_drive_(Drive::COAST, 0);
  this->sensor_power_(false);
  this->power_aux_(false);
  rtc_motor_running = 0;
  this->high_freq_.stop();
  ESP_LOGI(TAG, "Feeding done: %" PRIu32 "/%" PRIu32 " ok, last result %s", this->portions_done_,
           this->portions_this_run_, this->last_result_str_.c_str());
  if (this->fault_log_.any)
    ESP_LOGW(TAG, "nFAULT: %s", format_fault_log(this->fault_log_).c_str());
  this->after_motor_();
}

void FeederComponent::start_calibration_(const CalibrateRequest &req) {
  ESP_LOGI(TAG, "Calibration run: %" PRIu32 " ms, gain %s, %s", req.run_ms, gain_name(req.gain),
           req.reverse ? "reverse" : "forward");
  this->pending_calibration_ = false;
  if (!this->wifi_during_motor_ && wifi::global_wifi_component != nullptr &&
      !wifi::global_wifi_component->is_disabled())
    wifi::global_wifi_component->disable();
  this->calibration_req_ = req;
  this->set_gain_(req.gain);
  this->set_current_limit_(this->state_.config.current_limit);
  this->power_aux_(true);
  this->sensor_power_(true);
  this->vbat_rest_mv_ = this->read_vbat_rest_mv_();
  this->cal_sig_min_mv_ = UINT32_MAX;
  this->cal_sig_max_mv_ = 0;
  this->cal_start_ms_ = millis();
  this->cal_inrush_ma_ = 0;
  this->cal_sum_ma_ = 0;
  this->cal_samples_ = 0;
  this->cal_peak_ma_ = 0;
  this->cal_min_vbat_mv_ = UINT32_MAX;
  this->cal_edges_ms_.clear();
  this->edges_ = 0;
  rtc_motor_running = 1;
  this->high_freq_.start();
  this->phase_ = Phase::CALIBRATING;
  this->phase_start_ms_ = millis();
}

void FeederComponent::loop_calibration_() {
  const uint32_t t = millis() - this->cal_start_ms_;
  const uint32_t vbat = this->read_vbat_mv_();
  const uint32_t ma = this->read_current_ma_();
  // Fixed duty, no stall handling: the point is to measure. Hardware current regulation (ITRIP)
  // and OCP still protect the driver. Abort if the battery guard would trip.
  const bool battery_low_now = vbat < 3050 && t > 200;
  this->motor_drive_(this->calibration_req_.reverse ? Drive::REVERSE : Drive::FORWARD,
                     this->state_.config.pwm_permille);
  if (t < 300)
    this->cal_inrush_ma_ = std::max(this->cal_inrush_ma_, ma);
  else {
    this->cal_sum_ma_ += ma;
    this->cal_samples_++;
  }
  this->cal_peak_ma_ = std::max(this->cal_peak_ma_, ma);
  this->cal_min_vbat_mv_ = std::min(this->cal_min_vbat_mv_, vbat);
  // Raw sensor level, so Schmitt thresholds / bias resistor can be checked without a scope.
  const uint32_t sig = this->read_signal_mv_();
  this->cal_sig_min_mv_ = std::min(this->cal_sig_min_mv_, sig);
  this->cal_sig_max_mv_ = std::max(this->cal_sig_max_mv_, sig);
  while (this->cal_edges_ms_.size() < this->edges_ && this->cal_edges_ms_.size() < 32)
    this->cal_edges_ms_.push_back(t);
  if (t < this->calibration_req_.run_ms && !battery_low_now)
    return;

  this->motor_drive_(Drive::BRAKE, 0);
  delay(100);
  this->motor_drive_(Drive::COAST, 0);
  this->sensor_power_(false);
  this->power_aux_(false);
  rtc_motor_running = 0;
  this->high_freq_.stop();
  std::string edges;
  for (uint32_t e : this->cal_edges_ms_) {
    if (!edges.empty())
      edges += ',';
    edges += std::to_string(e);
  }
  CalibrationSummary sum;
  sum.run_ms = t;
  sum.gain = this->calibration_req_.gain;
  sum.inrush_ma = this->cal_inrush_ma_;
  sum.avg_ma = this->cal_samples_ ? static_cast<uint32_t>(this->cal_sum_ma_ / this->cal_samples_) : 0;
  sum.peak_ma = this->cal_peak_ma_;
  sum.vbat_rest_mv = this->vbat_rest_mv_;
  sum.vbat_min_mv = this->cal_min_vbat_mv_;
  sum.aborted = battery_low_now;
  sum.current_limit = this->active_current_limit_;
  sum.sensor = this->state_.config.sensor_type;
  sum.signal_min_mv = this->cal_sig_min_mv_ == UINT32_MAX ? 0 : this->cal_sig_min_mv_;
  sum.signal_max_mv = this->cal_sig_max_mv_;
  sum.edges = this->edges_;
  sum.edges_ms = this->cal_edges_ms_;
  // The summary fits Home Assistant's 255-character state limit; the full edge list is logged.
  this->calibration_json_ = format_calibration(sum);
  this->vbat_load_mv_ = std::min(this->vbat_load_mv_, this->cal_min_vbat_mv_);
  ESP_LOGI(TAG, "Calibration: %s", this->calibration_json_.c_str());
  ESP_LOGI(TAG, "Calibration edges (ms): [%s]", edges.c_str());
  this->after_motor_();
}

// After feeding or a calibration run: store, then report to Home Assistant (reconnecting if the
// radio was off while the motor ran).
void FeederComponent::after_motor_() {
  this->store_feed_record_();
  this->save_state_(true);
  this->want_wifi_ = true;  // report every feed
  if (this->pending_calibration_) {
    this->start_calibration_(this->calibration_req_);
    return;
  }
  if (this->connected_()) {
    this->phase_ = Phase::REPORT;
    this->phase_start_ms_ = millis();
    return;
  }
  this->start_wifi_();
}

// A press while the board stays awake: low for BUTTON_PRESS_MS after the button was seen released.
// Arming on a release first means the press that woke the board (often still held) does not count
// twice.
bool FeederComponent::poll_button_awake_() {
  const bool low = !this->button_->digital_read();
  const uint32_t now = millis();
  if (!low) {
    this->button_armed_ = true;
    this->button_low_since_ms_ = 0;
    return false;
  }
  if (!this->button_armed_)
    return false;
  if (this->button_low_since_ms_ == 0) {
    this->button_low_since_ms_ = now == 0 ? 1 : now;
    return false;
  }
  if (now - this->button_low_since_ms_ < BUTTON_PRESS_MS)
    return false;
  this->button_armed_ = false;
  this->button_low_since_ms_ = 0;
  if (!this->clock_ok_) {
    ESP_LOGW(TAG, "Button ignored: no valid clock");
    return false;
  }
  ESP_LOGI(TAG, "Button pressed while awake");
  return true;
}

void FeederComponent::request_calibration() {
  CalibrateRequest req;
  req.run_ms = CALIBRATION_RUN_MS;
  req.gain = this->state_.config.gain;
  this->calibration_req_ = req;
  this->pending_calibration_ = true;
  this->ha_dirty_ = true;  // picked up in STAY_AWAKE / REPORT
}

void FeederComponent::request_sleep() {
  ESP_LOGI(TAG, "Sleep requested");
  this->sleep_requested_ = true;
  // Turn the stay-awake helper off as well, or the board would stay awake again at the next wake.
  if (this->stay_flag_ || this->ha_state_[HA_STAY_AWAKE] == "on")
    this->ha_action_("input_boolean.turn_off", this->ha_entity_[HA_STAY_AWAKE]);
  this->stay_flag_ = false;
  this->stay_flag_ended_ = true;
  this->stay_switch_pending_ = false;
  this->stay_update_ = false;
  this->stay_first_boot_ = false;
  this->publish_stay_switch_();
}

void FeederComponent::request_stay_awake() {
  ESP_LOGI(TAG, "Stay awake requested on the device");
  this->ha_action_("input_boolean.turn_on", this->ha_entity_[HA_STAY_AWAKE]);
  this->sleep_requested_ = false;
  this->stay_flag_ended_ = false;
  if (!this->stay_flag_) {
    this->stay_flag_ = true;
    this->stay_flag_since_ms_ = millis();
  }
  this->stay_switch_pending_ = true;
  this->publish_stay_switch_();
}

void FeederComponent::publish_stay_switch_() {
  if (this->stay_switch_ != nullptr)
    this->stay_switch_->publish_state(this->stay_flag_);
}

void FeederSwitch::write_state(bool state) {
  if (this->parent_ == nullptr)
    return;
  if (state) {
    this->parent_->request_stay_awake();
  } else {
    this->parent_->request_sleep();  // also turns the helper off
  }
}

void FeederButton::press_action() {
  if (this->parent_ == nullptr)
    return;
  if (this->kind_ == Kind::SLEEP) {
    this->parent_->request_sleep();
  } else {
    this->parent_->request_calibration();
  }
}

#ifdef USE_OTA_STATE_LISTENER
void FeederComponent::on_ota_global_state(ota::OTAState state, float, uint8_t, ota::OTAComponent *) {
  // Never fall asleep halfway through an upload (Update Manager or a manual upload).
  this->ota_running_ = state == ota::OTA_STARTED || state == ota::OTA_IN_PROGRESS;
}
#else
void FeederComponent::on_ota_global_state(ota::OTAState, float, uint8_t, ota::OTAComponent *) {}
#endif

// ---------------------------------------------------------------------------------------------
// Network: Wi-Fi, SNTP and the Home Assistant session
// ---------------------------------------------------------------------------------------------

bool FeederComponent::wifi_connected_() const {
  return wifi::global_wifi_component != nullptr && wifi::global_wifi_component->is_connected();
}

bool FeederComponent::connected_() const {
  return api::global_api_server != nullptr && api::global_api_server->is_connected_with_state_subscription();
}

void FeederComponent::start_wifi_() {
  if (wifi::global_wifi_component == nullptr) {
    this->phase_ = Phase::PROCESS;
    this->phase_start_ms_ = millis();
    return;
  }
  for (bool &r : this->ha_received_)
    r = false;  // states count once HA has (re)sent them on this connection
  if (wifi::global_wifi_component->is_disabled())
    wifi::global_wifi_component->enable();
  this->phase_ = Phase::WIFI_CONNECT;
  this->phase_start_ms_ = millis();
}

void FeederComponent::start_sntp_() {
  // SNTP starts as soon as Wi-Fi is up, independent of Home Assistant (V5).
  if (esp_sntp_enabled())
    esp_sntp_stop();
  esp_sntp_setoperatingmode(ESP_SNTP_OPMODE_POLL);
  esp_sntp_setservername(0, this->ntp_server_.c_str());
  sntp_set_sync_status(SNTP_SYNC_STATUS_RESET);
  this->sntp_rtc_before_ = ::time(nullptr);
  this->sntp_start_ms_ = millis();
  esp_sntp_init();
  this->sntp_running_ = true;
}

void FeederComponent::poll_sntp_() {
  if (!this->sntp_running_)
    return;
  // Read the status once: ESP-IDF's sntp_get_sync_status() resets COMPLETED to RESET on read
  // (lwip/apps/sntp/sntp.c), so a second call would report a successful sync as a time-out (V8).
  const bool ok = sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED;
  if (!ok && millis() - this->sntp_start_ms_ < SNTP_TIMEOUT_MS)
    return;
  esp_sntp_stop();
  this->sntp_running_ = false;
  this->need_sntp_ = false;
  if (ok) {
    const bool was_ok = this->clock_ok_;
    this->clock_ok_ = clock_valid(::time(nullptr));
    if (was_ok) {
      const int64_t expected = this->sntp_rtc_before_ + (millis() - this->sntp_start_ms_) / 1000;
      ESP_LOGI(TAG, "SNTP sync ok, RTC was off by %lld s since the last sync",
               static_cast<long long>(::time(nullptr) - expected));
    } else {
      ESP_LOGI(TAG, "SNTP sync ok, clock set");
    }
  } else {
    this->record_error_("ntp_timeout");
  }
}

void FeederComponent::subscribe_ha_() {
#ifdef USE_API_HOMEASSISTANT_STATES
  if (this->subscribed_ || api::global_api_server == nullptr)
    return;
  this->subscribed_ = true;
  for (uint8_t i = 0; i < HA_INPUT_COUNT; i++) {
    if (this->ha_entity_[i].empty())
      continue;
    api::global_api_server->subscribe_home_assistant_state(
        this->ha_entity_[i], {}, std::function<void(const std::string &)>([this, i](const std::string &state) {
          this->on_ha_state_(i, state);
        }));
  }
#endif
}

void FeederComponent::on_ha_state_(uint8_t input, const std::string &state) {
  ESP_LOGD(TAG, "HA %s = '%s'", this->ha_entity_[input].c_str(), state.c_str());
  this->ha_state_[input] = state;
  this->ha_received_[input] = true;
  this->ha_dirty_ = true;
}

bool FeederComponent::all_ha_states_received_() const {
  for (uint8_t i = 0; i < HA_INPUT_COUNT; i++)
    if (!this->ha_entity_[i].empty() && !this->ha_received_[i])
      return false;
  return true;
}

void FeederComponent::ha_action_(const char *service, const std::string &entity_id, const char *key,
                                 const std::string &value) {
#ifdef USE_API_HOMEASSISTANT_SERVICES
  if (entity_id.empty() || api::global_api_server == nullptr || !this->connected_())
    return;
  // Strings stay alive until send_homeassistant_action() has encoded the message.
  const std::string service_str = service;
  const std::string entity_key = "entity_id";
  api::HomeassistantActionRequest req;
  // ESPHome 2026.10 uses StringRef for these fields, 2026.11 ProgmemStringRef (explicit constructor
  // from StringRef): converting through the field's own type compiles with both.
  using ServiceRef = decltype(req.service);
  using MapRef = decltype(api::HomeassistantServiceMap::key);
  req.service = ServiceRef(StringRef(service_str));
  req.data.init(key != nullptr ? 2 : 1);
  api::HomeassistantServiceMap entity;
  entity.key = MapRef(StringRef(entity_key));
  entity.value = MapRef(StringRef(entity_id));
  req.data.push_back(entity);
  const std::string key_str = key != nullptr ? key : "";
  if (key != nullptr) {
    api::HomeassistantServiceMap kv;
    kv.key = MapRef(StringRef(key_str));
    kv.value = MapRef(StringRef(value));
    req.data.push_back(kv);
  }
  api::global_api_server->send_homeassistant_action(req);
  ESP_LOGI(TAG, "HA action %s %s", service, entity_id.c_str());
#else
  (void) service;
  (void) entity_id;
  (void) key;
  (void) value;
#endif
}

// Applies what Home Assistant asks for: settings, the frost check of a scheduled feed, a feed-now
// request and the stay-awake reasons. Called after the states arrived and on every change while
// the board stays awake.
void FeederComponent::process_ha_() {
  this->ha_dirty_ = false;
  this->apply_settings_();

  // Frost check for the scheduled feed of this wake (only fish feeder; without a value: feed).
  if (this->scheduled_pending_ > 0) {
    const std::string temp = this->ha_received_[HA_FROST] ? this->ha_state_[HA_FROST] : "";
    FrostDecision fd = decide_frost(temp, this->frost_below_c_);
    char buf[48];
    if (fd.action == FrostAction::SKIP) {
      snprintf(buf, sizeof(buf), "overgeslagen_vorst (%.1f C)", fd.celsius);
      this->last_result_str_ = buf;
      this->last_feed_utc_ = ::time(nullptr);
      this->portions_done_ = 0;
      this->store_feed_record_();
      ESP_LOGI(TAG, "Scheduled feed skipped: %.1f C below %.1f C", fd.celsius, this->frost_below_c_);
    } else {
      if (fd.action == FrostAction::FEED_NO_VALUE)
        this->record_error_("geen_temperatuur");
      this->pending_portions_ += this->scheduled_pending_;
    }
    this->scheduled_pending_ = 0;
  }

  this->handle_feed_request_();

  // Stay-awake flag (helper). It counts from the moment it was seen on.
  const bool flag = this->ha_received_[HA_STAY_AWAKE] && this->ha_state_[HA_STAY_AWAKE] == "on";
  // Once expired or ended by "Ga slapen" the flag stays off for the rest of this wake, even while HA
  // still shows "on" (the turn_off action may arrive later than the next state update).
  if (flag)
    this->stay_switch_pending_ = false;  // the helper caught up with the device switch
  if (flag && !this->stay_flag_ && !this->sleep_requested_ && !this->stay_flag_ended_) {
    this->stay_flag_ = true;
    this->stay_flag_since_ms_ = millis();
  } else if (!flag && !this->stay_switch_pending_) {
    this->stay_flag_ = false;
  }
  this->publish_stay_switch_();

  // Firmware update announced by HA: stay awake so the Update Manager can install it.
  // Decided once per wake: every wake counts as one attempt for the announced version.
  if (this->ha_received_[HA_FIRMWARE] && !this->update_decided_ && !this->sleep_requested_) {
    this->update_decided_ = true;
    UpdateWaitDecision ud = decide_update_wait(this->ha_state_[HA_FIRMWARE], this->project_version_,
                                               this->state_.update_target, this->state_.update_attempts,
                                               this->update_attempts_max_);
    if (ud.target != this->state_.update_target || ud.attempts != this->state_.update_attempts) {
      copy_text(this->state_.update_target, sizeof(this->state_.update_target), ud.target);
      this->state_.update_attempts = ud.attempts;
      this->save_state_(true);
    }
    if (ud.gave_up)
      this->record_error_("update_mislukt " + ud.target);
    if (ud.stay) {
      ESP_LOGI(TAG, "Firmware %s announced (running %s): waiting for the update", ud.target.c_str(),
               this->project_version_.c_str());
      this->stay_update_ = true;
      this->update_wait_since_ms_ = millis();
    }
  }
}

void FeederComponent::apply_settings_() {
  struct Item {
    Setting setting;
    HaInput input;
    char *applied;
    size_t size;
  };
  Item items[] = {
      {Setting::SCHEDULE, HA_SCHEDULE, this->state_.applied_schedule, sizeof(this->state_.applied_schedule)},
      {Setting::CONFIG, HA_CONFIG, this->state_.applied_config, sizeof(this->state_.applied_config)},
      {Setting::PAUSE_UNTIL, HA_PAUSE, this->state_.applied_pause, sizeof(this->state_.applied_pause)},
  };
  for (const auto &it : items) {
    if (!this->ha_received_[it.input])
      continue;
    const std::string &desired = this->ha_state_[it.input];
    SettingDecision d = decide_setting(it.setting, desired, it.applied, this->tz_);
    if (d.action == SettingAction::REJECT) {
      this->record_error_(std::string("ongeldig_") + setting_name(it.setting) + ": " + d.error);
      continue;
    }
    if (d.action != SettingAction::STORE)
      continue;
    if (desired.size() >= it.size) {
      this->record_error_(std::string("ongeldig_") + setting_name(it.setting) + ": te lang");
      continue;
    }
    switch (it.setting) {
      case Setting::SCHEDULE:
        this->schedule_ = parse_schedule(desired).schedule;
        if (schedule_uses_sun(this->schedule_) && !this->location_.has_value())
          this->record_error_("schema_zon_zonder_locatie");
        break;
      case Setting::CONFIG: {
        // The helper holds the complete set of overrides on top of the YAML defaults.
        FeederConfig c = this->default_config_;
        apply_config_json(desired, c);
        this->state_.config = c;
        this->state_.has_config = 1;
        this->debounce_us_ = c.debounce_us;
        this->switch_active_low_ = c.switch_active_low;
        this->count_on_leave_ = c.stop_on_leave;
        break;
      }
      case Setting::PAUSE_UNTIL:
        this->state_.pause_until_utc = *parse_pause_until(desired, this->tz_);
        break;
    }
    copy_text(it.applied, it.size, desired);
    this->save_state_(true);
    ESP_LOGI(TAG, "Applied %s: %s", setting_name(it.setting), desired.c_str());
  }
}

void FeederComponent::handle_feed_request_() {
  if (!this->ha_received_[HA_FEED_REQUEST])
    return;
  FeedRequestDecision d =
      decide_feed_request(this->ha_state_[HA_FEED_REQUEST], this->state_.feed_done_id, this->clock_ok_);
  switch (d.action) {
    case FeedRequestAction::NONE:
    case FeedRequestAction::WAIT_CLOCK:
      return;
    case FeedRequestAction::INVALID:
      this->record_error_("ongeldige_voeropdracht");
      this->ha_action_("input_text.set_value", this->ha_entity_[HA_FEED_REQUEST], "value", "");
      return;
    case FeedRequestAction::ALREADY_DONE:
      break;  // only repeat the reset below
    case FeedRequestAction::FEED:
      // Consume first (commit), feed afterwards: a reset can only lose this request, never repeat it.
      copy_text(this->state_.feed_done_id, sizeof(this->state_.feed_done_id), d.request.id);
      this->save_state_(true);
      this->pending_portions_ += d.request.portions;
      ESP_LOGI(TAG, "Feed-now request %s: %u portion(s)", d.request.id.c_str(), d.request.portions);
      break;
  }
  // Put the counter back to 0. Purely for the dashboard: the stored id prevents a repeat.
  this->ha_action_("input_number.set_value", this->feed_counter_entity_, "value", "0");
  this->ha_action_("input_text.set_value", this->ha_entity_[HA_FEED_REQUEST], "value", "");
}

// Ends stay-awake reasons whose time is up. The board never stays awake longer than the reason's
// maximum, so a forgotten helper cannot empty the battery.
void FeederComponent::update_stay_reasons_() {
  const uint32_t now = millis();
  if (this->stay_flag_ && now - this->stay_flag_since_ms_ >= this->stay_awake_s_ * 1000) {
    this->stay_flag_ = false;
    this->stay_flag_ended_ = true;
    this->stay_switch_pending_ = false;
    this->publish_stay_switch_();
    this->record_error_("wakker_blijven_verlopen");
    this->ha_action_("input_boolean.turn_off", this->ha_entity_[HA_STAY_AWAKE]);
  }
  if (this->stay_update_ && now - this->update_wait_since_ms_ >= this->update_wait_s_ * 1000)
    this->stay_update_ = false;  // decide_update_wait counts the attempt; the next wake retries
  if (this->stay_first_boot_ && (this->state_.api_seen || now - this->awake_since_ms_ >= this->first_boot_s_ * 1000))
    this->stay_first_boot_ = false;
}

// ---------------------------------------------------------------------------------------------
// Report
// ---------------------------------------------------------------------------------------------

void FeederComponent::publish_states_() {
  const int64_t now = ::time(nullptr);
  if (this->battery_voltage_ != nullptr && this->vbat_rest_mv_ > 0)
    this->battery_voltage_->publish_state(this->vbat_rest_mv_ / 1000.0f);
  // The load voltage is only measured while the motor runs: otherwise the one of the last feed.
  const FeedRecord &fr = this->feed_record_;
  if (this->battery_load_voltage_ != nullptr) {
    if (this->vbat_load_mv_ != UINT32_MAX && this->vbat_load_mv_ > 0)
      this->battery_load_voltage_->publish_state(this->vbat_load_mv_ / 1000.0f);
    else if (fr.has_motor && fr.vbat_load_mv > 0)
      this->battery_load_voltage_->publish_state(fr.vbat_load_mv / 1000.0f);
  }
  if (this->battery_percent_ != nullptr && this->vbat_rest_mv_ > 0)
    this->battery_percent_->publish_state(battery_percent(this->vbat_rest_mv_, this->cells_,
                                                          this->battery_empty_cell_mv_, this->battery_full_cell_mv_));
  if (this->portions_total_ != nullptr)
    this->portions_total_->publish_state(this->state_.portions_total);
  // The last feed from NVS, also at check-ins without a feed (V32): stored by store_feed_record_().
  if (fr.utc > 0) {
    if (this->last_portions_ != nullptr)
      this->last_portions_->publish_state(fr.portions);
    if (this->last_feed_ != nullptr)
      this->last_feed_->publish_state(this->iso_time_(fr.utc));
    if (this->last_result_ != nullptr)
      this->last_result_->publish_state(fr.result);
  }
  if (fr.has_motor) {
    if (this->motor_current_avg_ != nullptr)
      this->motor_current_avg_->publish_state(fr.avg_ma);
    if (this->motor_current_peak_ != nullptr)
      this->motor_current_peak_->publish_state(fr.peak_ma);
    if (this->run_time_ != nullptr)
      this->run_time_->publish_state(fr.run_ms / 1000.0f);
    if (this->driver_fault_text_ != nullptr)
      this->driver_fault_text_->publish_state(fr.driver_fault);
  }
  if (this->error_ != nullptr)
    this->error_->publish_state(this->last_error_.empty() ? "geen" : this->last_error_);
  if (this->schedule_text_ != nullptr)
    this->schedule_text_->publish_state(format_schedule(this->schedule_));
  if (this->applied_schedule_ != nullptr)
    this->applied_schedule_->publish_state(this->state_.applied_schedule);
  if (this->applied_config_ != nullptr)
    this->applied_config_->publish_state(this->state_.applied_config);
  if (this->applied_pause_ != nullptr)
    this->applied_pause_->publish_state(this->state_.applied_pause);
  if (this->feed_done_ != nullptr)
    this->feed_done_->publish_state(this->state_.feed_done_id);
  if (this->project_version_text_ != nullptr)
    this->project_version_text_->publish_state(this->project_version_);
  if (this->wake_reason_ != nullptr)
    this->wake_reason_->publish_state(this->wake_reason_str_);
  if (this->clock_source_ != nullptr)
    this->clock_source_->publish_state(rtc_clk_slow_src_get() == SOC_RTC_SLOW_CLK_SRC_XTAL32K ? "kristal"
                                                                                               : "intern_rc");
  if (this->calibration_ != nullptr && !this->calibration_json_.empty())
    this->calibration_->publish_state(this->calibration_json_);
  if (this->last_awake_ != nullptr && rtc_last_awake_ms > 0)
    this->last_awake_->publish_state(rtc_last_awake_ms / 1000.0f);
  if (this->ha_connect_ != nullptr && this->api_connected_ms_ > 0 && this->wifi_connected_ms_ > 0)
    this->ha_connect_->publish_state((this->api_connected_ms_ - this->wifi_connected_ms_) / 1000.0f);
  if (this->awake_text_ != nullptr) {
    std::string why;
    if (this->stay_flag_)
      why += "wakker_blijven ";
    if (this->stay_update_)
      why += "update ";
    if (this->stay_first_boot_)
      why += "eerste_start ";
    if (this->ota_running_)
      why += "ota ";
    this->awake_text_->publish_state(why.empty() ? "nee" : why.substr(0, why.size() - 1));
  }
  if (this->clock_ok_) {
    auto next = next_feed_after(this->schedule_, this->tz_, now, this->state_.pause_until_utc, this->location_opt_());
    if (this->next_feed_ != nullptr)
      this->next_feed_->publish_state(next.has_value() ? this->iso_time_(next->utc) : "");
    if (this->last_sync_ != nullptr && this->state_.last_sync_utc > 0)
      this->last_sync_->publish_state(this->iso_time_(this->state_.last_sync_utc));
  }
  if (this->heartbeat_ != nullptr)
    this->heartbeat_->publish_state(rtc_wake_counter);
}

// ---------------------------------------------------------------------------------------------
// Main loop: one wake cycle as a state machine
// ---------------------------------------------------------------------------------------------

void FeederComponent::loop() {
  const uint32_t now_ms = millis();
  const uint32_t in_phase = now_ms - this->phase_start_ms_;
  auto go = [this](Phase p) {
    this->phase_ = p;
    this->phase_start_ms_ = millis();
  };

  this->poll_sntp_();
  // Home Assistant's time component may set the clock before SNTP does.
  if (!this->clock_ok_ && clock_valid(::time(nullptr)))
    this->clock_ok_ = true;
  if (this->connected_() && !this->state_.api_seen) {
    this->state_.api_seen = 1;
    this->save_state_(true);
  }

  switch (this->phase_) {
    case Phase::START:
      break;
    case Phase::FEEDING:
      this->loop_feeding_();
      break;
    case Phase::CALIBRATING:
      this->loop_calibration_();
      break;
    case Phase::WIFI_CONNECT:
      if (this->wifi_connected_()) {
        this->wifi_connected_ms_ = millis();
        ESP_LOGI(TAG, "Wi-Fi up at %" PRIu32 " ms", this->wifi_connected_ms_);
        if (this->need_sntp_ && !this->sntp_running_)
          this->start_sntp_();
        go(Phase::WAIT_API);
      } else if (in_phase > WIFI_TIMEOUT_MS) {
        ESP_LOGW(TAG, "No Wi-Fi");
        this->record_error_("geen_wifi");
        go(Phase::PROCESS);  // without HA: a frost-checked feed goes ahead (decision Tom)
      }
      break;
    case Phase::WAIT_API:
      if (this->connected_()) {
        this->api_connected_ms_ = millis();
        ESP_LOGI(TAG, "Home Assistant connected %.1f s after Wi-Fi (at %" PRIu32 " ms)",
                 (this->api_connected_ms_ - this->wifi_connected_ms_) / 1000.0f, this->api_connected_ms_);
        go(Phase::WAIT_STATES);
      } else if (in_phase > this->ha_connect_timeout_s_ * 1000) {
        ESP_LOGW(TAG, "Home Assistant did not connect within %" PRIu32 " s", this->ha_connect_timeout_s_);
        this->record_error_("geen_ha");
        go(Phase::PROCESS);
      }
      break;
    case Phase::WAIT_STATES:
      if (this->all_ha_states_received_() || in_phase > this->ha_states_timeout_s_ * 1000) {
        if (!this->all_ha_states_received_()) {
          for (uint8_t i = 0; i < HA_INPUT_COUNT; i++)
            if (!this->ha_entity_[i].empty() && !this->ha_received_[i])
              ESP_LOGW(TAG, "No state from HA for %s", this->ha_entity_[i].c_str());
          this->record_error_("ha_waarde_ontbreekt");
        }
        this->ha_session_ok_ = true;
        ESP_LOGI(TAG, "HA states in at %" PRIu32 " ms", millis());
        go(Phase::PROCESS);
      }
      break;
    case Phase::PROCESS:
      // Feed decisions need a valid clock: give a running SNTP request its time first.
      if (!this->clock_ok_ && this->sntp_running_)
        break;
      this->process_ha_();
      if (this->pending_calibration_ && this->pending_portions_ == 0) {
        this->start_calibration_(this->calibration_req_);
      } else if (this->pending_portions_ > 0) {
        const uint32_t p = this->pending_portions_;
        this->pending_portions_ = 0;
        this->start_feeding_(p, "schema/voer_nu");
      } else {
        go(Phase::REPORT);
      }
      break;
    case Phase::REPORT:
      if (!this->report_sent_) {
        if (this->ha_session_ok_ && this->clock_ok_)
          this->state_.last_sync_utc = ::time(nullptr);
        this->save_state_(false);
        this->publish_states_();
        this->report_sent_ = true;
        this->phase_start_ms_ = millis();
        break;
      }
      if (millis() - this->phase_start_ms_ < FLUSH_MS)
        break;
      this->report_sent_ = false;
      this->update_stay_reasons_();
      if (!this->sleep_requested_ && (this->stay_flag_ || this->stay_update_ || this->stay_first_boot_ ||
                                      this->ota_running_ || this->ha_dirty_ || this->pending_calibration_)) {
        go(Phase::STAY_AWAKE);
      } else {
        go(Phase::SLEEP);
      }
      break;
    case Phase::STAY_AWAKE: {
      // While awake every change of a helper is applied at once (live subscription).
      if (this->ha_dirty_ || this->pending_calibration_) {
        if (this->ha_dirty_)
          this->process_ha_();
        if (this->pending_calibration_ && this->pending_portions_ == 0) {
          this->start_calibration_(this->calibration_req_);
          break;
        }
        if (this->pending_portions_ > 0) {
          const uint32_t p = this->pending_portions_;
          this->pending_portions_ = 0;
          this->start_feeding_(p, "voer_nu");
          break;
        }
        go(Phase::REPORT);
        break;
      }
      // The button wakes the board from deep sleep; while it stays awake, poll it here (V35).
      if (this->poll_button_awake_()) {
        this->start_feeding_(1, "knop");
        break;
      }
      this->update_stay_reasons_();
      const bool stay = this->stay_flag_ || this->stay_update_ || this->stay_first_boot_ || this->ota_running_;
      if (this->sleep_requested_ || !stay)
        go(Phase::REPORT);  // report the final state, then sleep
      break;
    }
    case Phase::SLEEP:
      if (this->ota_running_)
        break;
      this->go_to_sleep_();
      break;
  }
}

void FeederComponent::go_to_sleep_() {
  const int64_t now = ::time(nullptr);
  uint32_t sleep_s;
  if (!this->clock_ok_) {
    sleep_s = clock_retry_delay_s(rtc_clock_retry_attempt++);
    ESP_LOGW(TAG, "No valid clock, retry in %" PRIu32 " s", sleep_s);
  } else {
    auto next = next_feed_after(this->schedule_, this->tz_, now, this->state_.pause_until_utc, this->location_opt_());
    // If this wake wanted a check-in but did not get one, retry in an hour rather than in 24 h.
    int64_t last_sync = this->state_.last_sync_utc;
    if (this->want_wifi_ && !this->ha_session_ok_ && now - last_sync >= static_cast<int64_t>(this->sync_interval_s_))
      last_sync = now - this->sync_interval_s_ + 3600;
    WakePlan plan = plan_wake(now, next, last_sync, this->sync_interval_s_);
    sleep_s = static_cast<uint32_t>(std::min<int64_t>(plan.wake_utc - now, 7 * 24 * 3600));
    ESP_LOGI(TAG, "Sleeping %" PRIu32 " s (%s), awake %.1f s", sleep_s,
             plan.reason == WakeReason::FEED ? "feed" : "sync", millis() / 1000.0f);
  }
  rtc_last_awake_ms = millis();
  this->save_state_(true);
  this->prepare_pins_for_sleep_();
  this->deep_sleep_->set_sleep_duration(sleep_s * 1000u);
  // begin_sleep runs the shutdown hooks: the API server closes the HA connection cleanly.
  this->deep_sleep_->begin_sleep(true);
  this->phase_ = Phase::START;  // begin_sleep defers to the next loop
}

void FeederComponent::dump_config() {
  ESP_LOGCONFIG(TAG,
                "Feeder:\n"
                "  Name: %s\n"
                "  Firmware: %s\n"
                "  Cells: %u\n"
                "  Time zone: %s\n"
                "  Location: %s\n"
                "  Schedule: %s\n"
                "  Config: %s\n"
                "  Wi-Fi during motor: %s\n"
                "  RIPROPI: %.0f ohm, VBAT ratio %.3f",
                this->device_name_.c_str(), this->project_version_.c_str(), this->cells_, this->tz_text_.c_str(),
                this->location_.has_value() ? "set" : "none", format_schedule(this->schedule_).c_str(),
                config_to_json(this->state_.config).c_str(), YESNO(this->wifi_during_motor_), this->ripropi_ohm_,
                this->vbat_ratio_);
  for (uint8_t i = 0; i < HA_INPUT_COUNT; i++) {
    if (!this->ha_entity_[i].empty()) {
      ESP_LOGCONFIG(TAG, "  HA input: %s", this->ha_entity_[i].c_str());
    }
  }
  LOG_PIN("  IN1: ", this->in1_);
  LOG_PIN("  IN2: ", this->in2_);
  LOG_PIN("  SW3V3: ", this->enable_);
  LOG_PIN("  GAINSEL: ", this->gainsel_);
  LOG_PIN("  IMODE: ", this->imode_);
  LOG_PIN("  nFAULT: ", this->fault_);
  LOG_PIN("  Switch: ", this->switch_);
  LOG_PIN("  Button: ", this->button_);
  LOG_PIN("  LED: ", this->led_);
}

}  // namespace feeder
}  // namespace esphome
