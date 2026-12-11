#include "feeder.h"

#include <algorithm>
#include <cinttypes>
#include <ctime>
#include <sys/time.h>

#include "esphome/core/application.h"
#include "esphome/core/log.h"
#include "esphome/components/mqtt/mqtt_client.h"
#include "esphome/components/wifi/wifi_component.h"

#include "driver/gpio.h"
#include "driver/ledc.h"
#include "driver/rtc_io.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_random.h"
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

static constexpr uint32_t PREF_HASH = 0x7EEDE201;
static constexpr ledc_timer_t PWM_TIMER = LEDC_TIMER_1;
static constexpr ledc_channel_t PWM_CH_IN1 = LEDC_CHANNEL_4;
static constexpr ledc_channel_t PWM_CH_IN2 = LEDC_CHANNEL_5;
static constexpr uint32_t PWM_FREQ_HZ = 20000;  // above hearing; DRV8213 allows up to 100 kHz
static constexpr uint32_t PWM_MAX = (1u << 10) - 1;
static constexpr uint32_t WIFI_TIMEOUT_MS = 30000;
static constexpr uint32_t MQTT_TIMEOUT_MS = 20000;
static constexpr uint32_t INBOX_TIMEOUT_MS = 10000;
static constexpr uint32_t SNTP_TIMEOUT_MS = 15000;
static constexpr uint32_t FLUSH_TIMEOUT_MS = 5000;
static constexpr uint32_t OTA_MODE_MAX_S = 30 * 60;  // ota_mode=ON keeps the board awake at most this long per wake
static constexpr uint32_t LONG_PRESS_MS = 2000;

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

void FeederComponent::load_state_() {
  this->pref_ = global_preferences->make_preference<PersistentState>(PREF_HASH, true);
  if (!this->pref_.load(&this->state_)) {
    ESP_LOGI(TAG, "No stored state, using defaults");
    this->state_ = PersistentState{};
    this->state_.config = this->default_config_;
    snprintf(this->state_.schedule, sizeof(this->state_.schedule), "%s", this->default_schedule_.c_str());
  }
  if (!this->state_.has_config)
    this->state_.config = this->default_config_;
  ParseResult r = parse_schedule(this->state_.schedule);
  if (!r.ok) {
    ESP_LOGW(TAG, "Stored schedule invalid (%s), falling back to default", r.error.c_str());
    r = parse_schedule(this->default_schedule_);
  }
  this->schedule_ = r.schedule;
}

void FeederComponent::save_state_(bool commit_now) {
  this->pref_.save(&this->state_);
  if (commit_now)
    global_preferences->sync();
}

std::string FeederComponent::topic_(const char *suffix) const {
  return "voerautomaat/" + this->device_name_ + "/" + suffix;
}

std::string FeederComponent::iso_time_(int64_t utc) const {
  if (utc <= 0)
    return "";
  LocalTime lt = to_local(utc, this->tz_);
  const int32_t off = utc_offset_at(utc, this->tz_);
  char buf[40];
  snprintf(buf, sizeof(buf), "%04d-%02d-%02dT%02d:%02d:%02d%c%02d:%02d", lt.year, lt.month, lt.day, lt.hour,
           lt.minute, lt.second, off >= 0 ? '+' : '-', static_cast<int>(std::abs(off) / 3600), static_cast<int>((std::abs(off) / 60) % 60));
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
    // (last_done_utc was stored before the motor started).
    this->record_error_("brownout");
  }
  rtc_motor_running = 0;

  // Battery at rest
  this->power_aux_(true);
  this->vbat_rest_mv_ = this->read_vbat_mv_();
  this->power_aux_(false);

  // Scheduled feeds that are due now.
  uint32_t portions = 0;
  if (this->clock_ok_) {
    rtc_clock_retry_attempt = 0;
    auto due = due_feeds(this->schedule_, this->tz_, this->state_.last_done_utc, now, this->max_late_s_,
                         this->state_.pause_until_utc);
    for (const auto &ev : due) {
      portions += ev.portions;
      this->state_.last_done_utc = std::max(this->state_.last_done_utc, ev.utc);
    }
    // A missed feed that is too old is skipped for good: move last_done past it.
    if (due.empty() && now - this->state_.last_done_utc > static_cast<int64_t>(this->max_late_s_))
      this->state_.last_done_utc = now - this->max_late_s_;
  }
  if (button)
    portions += 1;

  this->want_wifi_ = !this->clock_ok_ || now - this->state_.last_sync_utc >= static_cast<int64_t>(this->sync_interval_s_) ||
                     !this->last_error_.empty() || cause == ESP_SLEEP_WAKEUP_UNDEFINED;
  this->need_sntp_ = !this->clock_ok_ || now - this->state_.last_sync_utc >= static_cast<int64_t>(this->sync_interval_s_);

  if (portions > 0) {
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
  if (this->clock_ok_) {
    const int64_t today = to_local(now, this->tz_).day_number;
    if (this->state_.fed_day != today) {
      this->state_.fed_day = today;
      this->state_.fed_today = 0;
    }
    const uint8_t allowed = cap_portions(portions, this->state_.fed_today, this->state_.config.max_portions_per_day);
    if (allowed < portions)
      this->record_error_("max_porties_per_dag");
    portions = allowed;
  } else {
    portions = std::min<uint32_t>(portions, 1);  // no clock: only a single button portion
  }
  // Store before the motor runs: a reset halfway must not repeat this feed.
  this->save_state_(true);
  if (portions == 0) {
    this->start_wifi_();
    return;
  }
  ESP_LOGI(TAG, "Feeding %" PRIu32 " portion(s) (%s)", portions, source);
  if (this->want_wifi_ && wifi::global_wifi_component != nullptr && !wifi::global_wifi_component->is_disabled())
    wifi::global_wifi_component->disable();  // no Wi-Fi while the motor runs
  this->pending_portions_ = portions;
  this->portions_this_run_ = portions;
  this->portions_done_ = 0;
  this->last_feed_utc_ = now;
  // Driver configuration pins first, then its supply.
  this->set_gain_(this->state_.config.gain);
  this->set_current_limit_(this->state_.config.current_limit);
  this->power_aux_(true);
  this->sensor_power_(true);
  this->vbat_load_mv_ = UINT32_MAX;
  this->last_peak_ma_ = 0;
  this->last_avg_ma_ = 0;
  this->last_run_ms_ = 0;
  this->edges_ = 0;
  this->last_level_active_ = this->switch_active_low_ ? !this->switch_->digital_read() : this->switch_->digital_read();
  PortionLimits lim;
  lim.battery_guard_mv = std::max<uint32_t>(3050, this->state_.config.motor_vbat_min_cell_mv * this->cells_);
  rtc_motor_running = 1;
  this->runner_.start(this->state_.config, lim, millis());
  this->high_freq_.start();
  this->phase_ = Phase::FEEDING;
}

void FeederComponent::loop_feeding_() {
  const uint32_t now = millis();
  const uint32_t vbat = this->read_vbat_mv_();
  const uint32_t ma = this->read_current_ma_();
  MotorCommand cmd = this->runner_.update(now, ma, vbat, this->edges_);
  this->motor_drive_(cmd.drive, cmd.duty_permille);
  // nFAULT (open drain, pulled up to SW3V3): OCP/TSD. The driver retries by itself; report it.
  if (!this->fault_seen_ && !this->fault_->digital_read()) {
    this->fault_seen_ = true;
    this->record_error_("driver_fout");
  }
  if (this->runner_.result() == PortionResult::RUNNING)
    return;

  this->motor_drive_(Drive::BRAKE, 0);
  this->last_peak_ma_ = std::max(this->last_peak_ma_, this->runner_.peak_ma());
  this->last_avg_ma_ = this->runner_.average_ma();
  this->last_run_ms_ = this->runner_.run_ms();
  this->vbat_load_mv_ = std::min(this->vbat_load_mv_, this->runner_.min_vbat_mv());
  this->last_result_str_ = result_name(this->runner_.result());
  if (this->runner_.result() != PortionResult::OK) {
    this->record_error_(this->last_result_str_);
    this->pending_portions_ = 0;  // stop after a failed portion
  } else {
    this->portions_done_++;
    this->state_.portions_total++;
    this->state_.fed_today++;
    this->pending_portions_--;
  }
  if (this->pending_portions_ > 0) {
    delay(150);  // short brake between portions
    this->edges_ = 0;
    PortionLimits lim;
    lim.battery_guard_mv = std::max<uint32_t>(3050, this->state_.config.motor_vbat_min_cell_mv * this->cells_);
    this->runner_.start(this->state_.config, lim, millis());
    return;
  }
  // Done: coast (driver auto-sleeps), unpower the driver and the sensor.
  this->motor_drive_(Drive::COAST, 0);
  this->sensor_power_(false);
  this->power_aux_(false);
  rtc_motor_running = 0;
  this->high_freq_.stop();
  this->save_state_(false);
  ESP_LOGI(TAG, "Feeding done: %" PRIu32 "/%" PRIu32 " ok, last result %s", this->portions_done_,
           this->portions_this_run_, this->last_result_str_.c_str());
  this->want_wifi_ = true;  // report every feed
  if (this->pending_calibration_) {
    this->start_calibration_(this->calibration_req_);
    return;
  }
  this->start_wifi_();
}

void FeederComponent::start_calibration_(const CalibrateRequest &req) {
  ESP_LOGI(TAG, "Calibration run: %" PRIu32 " ms, gain %s, %s", req.run_ms, gain_name(req.gain),
           req.reverse ? "reverse" : "forward");
  this->pending_calibration_ = false;
  if (wifi::global_wifi_component != nullptr && !wifi::global_wifi_component->is_disabled())
    wifi::global_wifi_component->disable();
  this->calibration_req_ = req;
  this->set_gain_(req.gain);
  this->set_current_limit_(this->state_.config.current_limit);
  this->power_aux_(true);
  this->sensor_power_(true);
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
}

void FeederComponent::loop_calibration_() {
  const uint32_t t = millis() - this->cal_start_ms_;
  const uint32_t vbat = this->read_vbat_mv_();
  const uint32_t ma = this->read_current_ma_();
  // Fixed duty, no stall handling: the point is to measure. Hardware current regulation (ITRIP)
  // and OCP still protect the driver. Abort if the battery guard would trip.
  const bool battery_low = vbat < 3050 && t > 200;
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
  if (t < this->calibration_req_.run_ms && !battery_low)
    return;

  this->motor_drive_(Drive::BRAKE, 0);
  delay(100);
  this->motor_drive_(Drive::COAST, 0);
  this->sensor_power_(false);
  this->power_aux_(false);
  rtc_motor_running = 0;
  this->high_freq_.stop();
  const uint32_t edge_count = this->edges_;
  std::string edges;
  for (uint32_t e : this->cal_edges_ms_) {
    if (!edges.empty())
      edges += ',';
    edges += std::to_string(e);
  }
  char buf[700];
  snprintf(buf, sizeof(buf),
           "{\"run_ms\":%" PRIu32 ",\"gain\":\"%s\",\"inrush_ma\":%" PRIu32 ",\"avg_ma\":%" PRIu32
           ",\"peak_ma\":%" PRIu32 ",\"vbat_rest_mv\":%" PRIu32 ",\"vbat_min_mv\":%" PRIu32 ",\"aborted\":%s,"
           "\"current_limit\":%s,\"sensor\":\"%s\",\"signal_min_mv\":%" PRIu32 ",\"signal_max_mv\":%" PRIu32 ",\"edges\":%" PRIu32
           ",\"edges_per_s\":%.2f,\"edges_ms\":[%s]}",
           t, gain_name(this->calibration_req_.gain), this->cal_inrush_ma_,
           this->cal_samples_ ? static_cast<uint32_t>(this->cal_sum_ma_ / this->cal_samples_) : 0, this->cal_peak_ma_,
           this->vbat_rest_mv_, this->cal_min_vbat_mv_, battery_low ? "true" : "false",
           this->active_current_limit_ ? "true" : "false", sensor_type_name(this->state_.config.sensor_type),
           this->cal_sig_min_mv_ == UINT32_MAX ? 0 : this->cal_sig_min_mv_, this->cal_sig_max_mv_, edge_count,
           t > 0 ? edge_count * 1000.0f / t : 0.0f, edges.c_str());
  this->calibration_json_ = buf;
  this->vbat_load_mv_ = std::min(this->vbat_load_mv_, this->cal_min_vbat_mv_);
  ESP_LOGI(TAG, "Calibration: %s", buf);
  this->start_wifi_();
}

// ---------------------------------------------------------------------------------------------
// Wi-Fi / MQTT session
// ---------------------------------------------------------------------------------------------

void FeederComponent::start_wifi_() {
  if (wifi::global_wifi_component == nullptr) {
    this->phase_ = Phase::SLEEP;
    return;
  }
  if (wifi::global_wifi_component->is_disabled())
    wifi::global_wifi_component->enable();
  this->phase_ = Phase::WIFI_CONNECT;
  this->phase_start_ms_ = millis();
}

void FeederComponent::on_mqtt_connected_() {
  if (!this->subscribed_) {
    this->subscribed_ = true;
    mqtt::global_mqtt_client->subscribe(
        this->topic_("set/#"), [this](const std::string &topic, const std::string &payload) {
          this->on_message_(topic, payload);
        },
        1);
    mqtt::global_mqtt_client->subscribe(
        this->topic_("sync"), [this](const std::string &, const std::string &payload) {
          this->sync_.on_marker(payload);
        },
        1);
  }
  // The broker delivers retained messages on subscribe, before our own marker comes back.
  char nonce[20];
  snprintf(nonce, sizeof(nonce), "%08" PRIx32 "%04" PRIx32, esp_random(), rtc_wake_counter & 0xFFFF);
  this->nonce_ = nonce;
  this->sync_.start(this->nonce_);
  mqtt::global_mqtt_client->publish(this->topic_("sync"), this->nonce_, 1, false);
}

void FeederComponent::on_message_(const std::string &topic, const std::string &payload) {
  const Topic t = classify_topic(this->topic_("set/"), topic);
  if (t == Topic::UNKNOWN)
    return;
  this->inbox_.push_back({t, payload});
}

void FeederComponent::process_inbox_() {
  const int64_t now = ::time(nullptr);
  for (const auto &msg : this->inbox_) {
    uint32_t stored = 0;
    switch (msg.topic) {
      case Topic::SCHEDULE:
        stored = this->state_.schedule_crc;
        break;
      case Topic::CONFIG:
        stored = this->state_.config_crc;
        break;
      case Topic::PAUSE_UNTIL:
        stored = this->state_.pause_crc;
        break;
      case Topic::OTA_MODE:
        stored = this->state_.ota_mode_crc;
        break;
      default:
        break;
    }
    const std::string err = validate_payload(msg.topic, msg.payload, this->tz_);
    InboxAction action = classify_message(msg.topic, msg.payload, stored, err);
    const char *name = topic_suffix(msg.topic);
    switch (action.kind) {
      case InboxKind::IGNORE:
        break;
      case InboxKind::REJECT:
        this->record_error_(std::string("ongeldig_") + name + ": " + action.error);
        break;
      case InboxKind::CLEAR_ONLY:
        mqtt::global_mqtt_client->publish(this->topic_((std::string("set/") + name).c_str()), std::string(), 1, true);
        this->record_error_(std::string("ongeldig_") + name + ": " + action.error);
        break;
      case InboxKind::STORE: {
        const uint32_t crc = feeder_core::crc32(msg.payload);
        if (msg.topic == Topic::SCHEDULE) {
          ParseResult r = parse_schedule(msg.payload);
          this->schedule_ = r.schedule;
          snprintf(this->state_.schedule, sizeof(this->state_.schedule), "%s", msg.payload.c_str());
          this->state_.schedule_crc = crc;
        } else if (msg.topic == Topic::CONFIG) {
          FeederConfig c = this->default_config_;  // config topic is complete, not a delta on the old one
          apply_config_json(msg.payload, c);
          this->state_.config = c;
          this->state_.has_config = 1;
          this->debounce_us_ = c.debounce_us;
          this->switch_active_low_ = c.switch_active_low;
          this->count_on_leave_ = c.stop_on_leave;
          this->state_.config_crc = crc;
        } else if (msg.topic == Topic::PAUSE_UNTIL) {
          this->state_.pause_until_utc = *parse_pause_until(msg.payload, this->tz_);
          this->state_.pause_crc = crc;
        } else if (msg.topic == Topic::OTA_MODE) {
          this->state_.ota_mode = *feeder_core::parse_on_off(msg.payload) ? 1 : 0;
          this->state_.ota_mode_crc = crc;
        }
        this->save_state_(true);
        ESP_LOGI(TAG, "Stored %s (checksum %s)", name, checksum_hex(crc).c_str());
        break;
      }
      case InboxKind::CLEAR_THEN_EXECUTE:
        // Clear first: a crash halfway must not repeat the command.
        mqtt::global_mqtt_client->publish(this->topic_((std::string("set/") + name).c_str()), std::string(), 1, true);
        if (msg.topic == Topic::FEED_NOW) {
          this->pending_portions_ += *parse_feed_now(msg.payload);
        } else if (msg.topic == Topic::CALIBRATE) {
          this->calibration_req_ = *parse_calibrate(msg.payload);
          this->pending_calibration_ = true;
        } else if (msg.topic == Topic::OTA) {
          const uint32_t cell = per_cell_mv(this->vbat_load_mv_ != UINT32_MAX && this->vbat_load_mv_ > 0
                                                ? this->vbat_load_mv_
                                                : this->vbat_rest_mv_,
                                            this->cells_);
          OtaDecision d = decide_ota(msg.payload, this->state_.ota_md5, cell, this->ota_min_cell_mv_);
          if (d.action == OtaAction::FLASH) {
            this->ota_pending_ = true;
            this->ota_url_ = d.url;
            this->ota_md5_ = d.md5;
          } else if (d.action == OtaAction::SKIP_BATTERY) {
            this->record_error_("ota_batterij_te_laag");
          }
        }
        break;
    }
  }
  this->inbox_.clear();
  (void) now;
}

void FeederComponent::publish_states_() {
  const int64_t now = ::time(nullptr);
  if (this->battery_voltage_ != nullptr && this->vbat_rest_mv_ > 0)
    this->battery_voltage_->publish_state(this->vbat_rest_mv_ / 1000.0f);
  if (this->battery_load_voltage_ != nullptr && this->vbat_load_mv_ != UINT32_MAX && this->vbat_load_mv_ > 0)
    this->battery_load_voltage_->publish_state(this->vbat_load_mv_ / 1000.0f);
  if (this->battery_percent_ != nullptr && this->vbat_rest_mv_ > 0)
    this->battery_percent_->publish_state(battery_percent(this->vbat_rest_mv_, this->cells_,
                                                          this->battery_empty_cell_mv_, this->battery_full_cell_mv_));
  if (this->portions_total_ != nullptr)
    this->portions_total_->publish_state(this->state_.portions_total);
  if (this->last_feed_utc_ > 0) {
    if (this->last_portions_ != nullptr)
      this->last_portions_->publish_state(this->portions_done_);
    if (this->motor_current_avg_ != nullptr)
      this->motor_current_avg_->publish_state(this->last_avg_ma_);
    if (this->motor_current_peak_ != nullptr)
      this->motor_current_peak_->publish_state(this->last_peak_ma_);
    if (this->run_time_ != nullptr)
      this->run_time_->publish_state(this->last_run_ms_ / 1000.0f);
    if (this->last_feed_ != nullptr)
      this->last_feed_->publish_state(this->iso_time_(this->last_feed_utc_));
    if (this->last_result_ != nullptr)
      this->last_result_->publish_state(this->last_result_str_);
  }
  if (this->error_ != nullptr)
    this->error_->publish_state(this->last_error_.empty() ? "geen" : this->last_error_);
  if (this->schedule_text_ != nullptr)
    this->schedule_text_->publish_state(format_schedule(this->schedule_));
  if (this->schedule_checksum_ != nullptr)
    this->schedule_checksum_->publish_state(checksum_hex(this->state_.schedule_crc));
  if (this->config_checksum_ != nullptr)
    this->config_checksum_->publish_state(checksum_hex(this->state_.config_crc));
  if (this->wake_reason_ != nullptr)
    this->wake_reason_->publish_state(this->wake_reason_str_);
  if (this->clock_source_ != nullptr)
    this->clock_source_->publish_state(rtc_clk_slow_src_get() == SOC_RTC_SLOW_CLK_SRC_XTAL32K ? "kristal"
                                                                                               : "intern_rc");
  if (this->calibration_ != nullptr && !this->calibration_json_.empty())
    this->calibration_->publish_state(this->calibration_json_);
  if (this->clock_ok_) {
    auto next = next_feed_after(this->schedule_, this->tz_, now, this->state_.pause_until_utc);
    if (this->next_feed_ != nullptr)
      this->next_feed_->publish_state(next.has_value() ? this->iso_time_(next->utc) : "");
    if (this->last_sync_ != nullptr)
      this->last_sync_->publish_state(this->iso_time_(now));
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

  // Long press of the button (woken by the button and still held): stay awake for manual OTA.
  if (!this->button_held_checked_ && this->wake_reason_str_ == "knop" && now_ms > LONG_PRESS_MS) {
    this->button_held_checked_ = true;
    if (!this->button_->digital_read()) {
      ESP_LOGI(TAG, "Long press: staying awake for %" PRIu32 " s", this->stay_awake_s_);
      this->stay_awake_ = true;
      this->stay_awake_until_ms_ = now_ms + this->stay_awake_s_ * 1000;
      this->want_wifi_ = true;
    }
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
      if (wifi::global_wifi_component->is_connected()) {
        go(Phase::MQTT_CONNECT);
      } else if (in_phase > WIFI_TIMEOUT_MS) {
        ESP_LOGW(TAG, "No Wi-Fi");
        go(Phase::SLEEP);
      }
      break;
    case Phase::MQTT_CONNECT:
      if (mqtt::global_mqtt_client != nullptr && mqtt::global_mqtt_client->is_connected()) {
        this->on_mqtt_connected_();
        go(Phase::WAIT_INBOX);
      } else if (in_phase > MQTT_TIMEOUT_MS) {
        ESP_LOGW(TAG, "No MQTT");
        go(Phase::SLEEP);
      }
      break;
    case Phase::WAIT_INBOX:
      if (this->sync_.done() || in_phase > INBOX_TIMEOUT_MS) {
        if (!this->sync_.done())
          this->record_error_("sync_timeout");
        this->process_inbox_();
        if (this->motor_work_pending_()) {
          // Run the motor without Wi-Fi, then come back for a second, short session.
          if (this->pending_portions_ > 0) {
            const uint32_t p = this->pending_portions_;
            this->pending_portions_ = 0;
            this->start_feeding_(p, "feed_now");
          } else {
            this->start_calibration_(this->calibration_req_);
          }
          break;
        }
        go(this->need_sntp_ ? Phase::SNTP : Phase::PUBLISH);
        if (this->need_sntp_) {
          if (esp_sntp_enabled())
            esp_sntp_stop();
          esp_sntp_setoperatingmode(ESP_SNTP_OPMODE_POLL);
          esp_sntp_setservername(0, this->ntp_server_.c_str());
          sntp_set_sync_status(SNTP_SYNC_STATUS_RESET);
          // RTC time and uptime before the sync, to log the drift since the previous sync.
          this->sntp_rtc_before_ = ::time(nullptr);
          this->sntp_ms_before_ = millis();
          esp_sntp_init();
        }
      }
      break;
    case Phase::SNTP: {
      // Read the status once: ESP-IDF's sntp_get_sync_status() resets COMPLETED to RESET on read
      // (lwip/apps/sntp/sntp.c), so a second call here would report a successful sync as a time-out.
      const bool ok = sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED;
      if (ok || in_phase > SNTP_TIMEOUT_MS) {
        esp_sntp_stop();
        this->need_sntp_ = false;
        if (ok) {
          this->clock_ok_ = clock_valid(::time(nullptr));
          const int64_t expected = this->sntp_rtc_before_ + (millis() - this->sntp_ms_before_) / 1000;
          const int64_t drift = ::time(nullptr) - expected;
          ESP_LOGI(TAG, "SNTP sync ok, RTC was off by %lld s since the last sync", static_cast<long long>(drift));
        } else {
          this->record_error_("ntp_timeout");
        }
        go(Phase::PUBLISH);
      }
      break;
    }
    case Phase::PUBLISH:
      if (this->clock_ok_) {
        this->state_.last_sync_utc = ::time(nullptr);
        this->save_state_(false);
      }
      this->publish_states_();
      // Second marker: MQTT keeps order per connection, so when it comes back the broker has
      // everything we published before it.
      this->flush_nonce_ = this->nonce_ + "f";
      this->sync_.start(this->flush_nonce_);
      mqtt::global_mqtt_client->publish(this->topic_("sync"), this->flush_nonce_, 1, false);
      go(Phase::WAIT_FLUSH);
      break;
    case Phase::WAIT_FLUSH:
      if (this->sync_.done() || in_phase > FLUSH_TIMEOUT_MS) {
        if (this->ota_pending_) {
          go(Phase::OTA);
        } else if (this->stay_awake_ || this->state_.ota_mode) {
          if (!this->stay_awake_) {
            this->stay_awake_ = true;
            this->stay_for_ota_mode_ = true;
            this->stay_awake_until_ms_ = millis() + OTA_MODE_MAX_S * 1000;
          }
          go(Phase::STAY_AWAKE);
        } else {
          go(Phase::SLEEP);
        }
      }
      break;
    case Phase::OTA:
#ifdef USE_FEEDER_HTTP_OTA
      if (this->ota_ != nullptr) {
        ESP_LOGI(TAG, "OTA from %s", this->ota_url_.c_str());
        snprintf(this->state_.ota_md5, sizeof(this->state_.ota_md5), "%s", this->ota_md5_.c_str());
        this->save_state_(true);
        this->ota_pending_ = false;
        this->ota_->set_url(this->ota_url_);
        this->ota_->set_md5(this->ota_md5_);
        this->ota_->flash();  // reboots on success
        // Only reached on failure.
        this->state_.ota_md5[0] = '\0';
        this->save_state_(true);
        this->record_error_("ota_mislukt");
      }
#endif
      this->ota_pending_ = false;
      go(Phase::PUBLISH);
      break;
    case Phase::STAY_AWAKE:
      // Keep processing new messages (ota_mode OFF, feed_now) while awake.
      if (!this->inbox_.empty()) {
        this->process_inbox_();
        if (this->motor_work_pending_()) {
          const uint32_t p = this->pending_portions_;
          this->pending_portions_ = 0;
          if (p > 0)
            this->start_feeding_(p, "feed_now");
          else
            this->start_calibration_(this->calibration_req_);
          break;
        }
        if (this->stay_for_ota_mode_ && !this->state_.ota_mode)
          this->stay_awake_until_ms_ = millis();  // ota_mode switched OFF
      }
      if (static_cast<int32_t>(millis() - this->stay_awake_until_ms_) >= 0) {
        this->stay_awake_ = false;
        this->stay_for_ota_mode_ = false;
        go(Phase::PUBLISH);
      }
      break;
    case Phase::SLEEP:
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
    auto next = next_feed_after(this->schedule_, this->tz_, now, this->state_.pause_until_utc);
    // If this session did not sync (no Wi-Fi), retry the sync in an hour rather than in 24 h.
    int64_t last_sync = this->state_.last_sync_utc;
    if (this->want_wifi_ && now - last_sync >= static_cast<int64_t>(this->sync_interval_s_))
      last_sync = now - this->sync_interval_s_ + 3600;
    WakePlan plan = plan_wake(now, next, last_sync, this->sync_interval_s_);
    sleep_s = static_cast<uint32_t>(std::min<int64_t>(plan.wake_utc - now, 7 * 24 * 3600));
    ESP_LOGI(TAG, "Sleeping %" PRIu32 " s (%s)", sleep_s, plan.reason == WakeReason::FEED ? "feed" : "sync");
  }
  this->save_state_(true);
  this->prepare_pins_for_sleep_();
  this->deep_sleep_->set_sleep_duration(sleep_s * 1000u);
  this->deep_sleep_->begin_sleep(true);
  this->phase_ = Phase::START;  // begin_sleep defers to the next loop
}

void FeederComponent::dump_config() {
  ESP_LOGCONFIG(TAG,
                "Feeder:\n"
                "  Name: %s\n"
                "  Cells: %u\n"
                "  Time zone: %s\n"
                "  Schedule: %s\n"
                "  Config: %s\n"
                "  RIPROPI: %.0f ohm, VBAT ratio %.3f",
                this->device_name_.c_str(), this->cells_, this->tz_text_.c_str(),
                format_schedule(this->schedule_).c_str(), config_to_json(this->state_.config).c_str(),
                this->ripropi_ohm_, this->vbat_ratio_);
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
