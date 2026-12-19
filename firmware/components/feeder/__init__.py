"""ESPHome external component for the battery-powered feeder controller.

The decision logic lives in feeder_core.{h,cpp} (pure C++, unit-tested on the host); this file
only maps the YAML configuration onto the C++ component.
"""

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome import pins
from esphome.components import button, deep_sleep, ota, sensor, switch, text_sensor
from esphome.components.esp32 import include_builtin_idf_component
from esphome.core import CORE
from esphome.const import (
    CONF_ID,
    DEVICE_CLASS_CURRENT,
    DEVICE_CLASS_DURATION,
    DEVICE_CLASS_TIMESTAMP,
    DEVICE_CLASS_VOLTAGE,
    ENTITY_CATEGORY_DIAGNOSTIC,
    STATE_CLASS_MEASUREMENT,
    STATE_CLASS_TOTAL_INCREASING,
    UNIT_MILLIAMP,
    UNIT_PERCENT,
    UNIT_SECOND,
    UNIT_VOLT,
)

DEPENDENCIES = ["esp32", "wifi", "api", "deep_sleep"]
AUTO_LOAD = ["sensor", "text_sensor", "button", "switch"]
MULTI_CONF = False

feeder_ns = cg.esphome_ns.namespace("feeder")
FeederComponent = feeder_ns.class_("FeederComponent", cg.Component)
FeederButton = feeder_ns.class_("FeederButton", button.Button)
FeederButtonKind = FeederButton.enum("Kind", is_class=True)
FeederSwitch = feeder_ns.class_("FeederSwitch", switch.Switch)
feeder_core_ns = cg.global_ns.namespace("feeder_core")
FeederConfig = feeder_core_ns.struct("FeederConfig")
Gain = feeder_core_ns.enum("Gain", is_class=True)
GAINS = {"low": Gain.LOW_GAIN, "mid": Gain.MID_GAIN, "high": Gain.HIGH_GAIN}

CONF_DEVICE_NAME = "device_name"
CONF_TIMEZONE = "timezone"
CONF_NTP_SERVER = "ntp_server"
CONF_CELLS = "cells"
CONF_DEEP_SLEEP_ID = "deep_sleep_id"
CONF_LOCATION = "location"
CONF_HOME_ASSISTANT = "home_assistant"
CONF_WIFI_DURING_MOTOR = "wifi_during_motor"
CONF_BUTTONS = "buttons"
CONF_SWITCHES = "switches"
CONF_PINS = "pins"
CONF_ADC = "adc"
CONF_DEFAULT_SCHEDULE = "default_schedule"
CONF_DEFAULTS = "defaults"
CONF_BATTERY = "battery"
CONF_TIMING = "timing"
CONF_SENSORS = "sensors"

# Order matches the HaInput enum in feeder.h.
HA_INPUTS = ["schedule", "config", "pause_until", "feed_request", "stay_awake", "firmware_version",
             "frost_temperature"]

PIN_KEYS_OUT = ["in1", "in2", "enable", "gainsel", "imode", "led", "sensor_drive", "sensor_bias"]
PIN_KEYS_IN = ["fault", "button", "sensor_edge"]
SensorType = feeder_core_ns.enum("SensorType", is_class=True)
SENSOR_TYPES = {"switch": SensorType.SWITCH, "ir_pair": SensorType.IR_PAIR, "hall": SensorType.HALL}


def _validate_posix_tz(value):
    value = cv.string_strict(value)
    if "," not in value and not value.rstrip("0123456789-+:").isalpha():
        raise cv.Invalid("timezone must be a POSIX TZ string, e.g. CET-1CEST,M3.5.0,M10.5.0/3")
    return value


DEFAULTS_SCHEMA = cv.Schema(
    {
        cv.Optional("pwm", default=80): cv.int_range(10, 100),
        cv.Optional("ramp_ms", default=300): cv.int_range(0, 5000),
        cv.Optional("sensor_type", default="switch"): cv.enum(SENSOR_TYPES, lower=True),
        cv.Optional("com_to_vcc", default=False): cv.boolean,
        cv.Optional("edges_per_portion", default=1): cv.int_range(1, 1000),
        cv.Optional("stop_on_leave", default=False): cv.boolean,
        cv.Optional("run_on_ms", default=0): cv.int_range(0, 5000),
        cv.Optional("sensor_blank_ms", default=300): cv.int_range(0, 10000),
        cv.Optional("edge_stall_ms", default=0): cv.int_range(0, 10000),
        cv.Optional("timeout_ms", default=8000): cv.int_range(500, 60000),
        cv.Optional("timed_portion_ms", default=0): cv.int_range(0, 60000),
        cv.Optional("stall_ma", default=800): cv.int_range(10, 2000),
        cv.Optional("stall_ms", default=300): cv.int_range(20, 5000),
        cv.Optional("reverse_on_stall", default=True): cv.boolean,
        cv.Optional("reverse_ms", default=400): cv.int_range(0, 5000),
        cv.Optional("max_retries", default=2): cv.int_range(0, 10),
        cv.Optional("switch_active_low", default=True): cv.boolean,
        cv.Optional("debounce_us", default=20000): cv.int_range(0, 500000),
        cv.Optional("max_portions_per_day", default=10): cv.int_range(1, 100),
        cv.Optional("gain", default="low"): cv.enum(GAINS, lower=True),
        cv.Optional("current_limit", default=True): cv.boolean,
        cv.Optional("motor_vbat_min_cell_mv", default=1000): cv.int_range(800, 1400),
    }
)

BATTERY_SCHEMA = cv.Schema(
    {
        cv.Optional("empty_cell_mv", default=1050): cv.int_range(700, 1500),
        cv.Optional("full_cell_mv", default=1550): cv.int_range(1000, 1800),
        cv.Optional("low_cell_mv", default=1150): cv.int_range(700, 1500),
        cv.Optional("ota_min_cell_mv", default=1250): cv.int_range(700, 1600),
    }
)

TIMING_SCHEMA = cv.Schema(
    {
        cv.Optional("sync_interval", default="24h"): cv.positive_time_period_seconds,
        cv.Optional("max_late", default="1h"): cv.positive_time_period_seconds,
        # Longest the stay-awake helper keeps the board awake; then the board turns it off itself.
        cv.Optional("stay_awake", default="30min"): cv.positive_time_period_seconds,
        cv.Optional("ha_connect_timeout", default="60s"): cv.positive_time_period_seconds,
        cv.Optional("ha_states_timeout", default="5s"): cv.positive_time_period_seconds,
        # How long the board waits for the Update Manager after a newer version was announced.
        cv.Optional("update_wait", default="15min"): cv.positive_time_period_seconds,
        cv.Optional("update_attempts", default=2): cv.int_range(1, 10),
        # Awake time after the first boot until Home Assistant has connected once (adding the device).
        cv.Optional("first_boot", default="10min"): cv.positive_time_period_seconds,
    }
)


def _entity_id(value):
    value = cv.string_strict(value)
    if "." not in value or " " in value:
        raise cv.Invalid("expected a Home Assistant entity id like input_text.voerautomaat_vis_schema")
    return value


HA_SCHEMA = cv.Schema(
    {
        cv.Required("schedule"): _entity_id,
        cv.Required("config"): _entity_id,
        cv.Required("pause_until"): _entity_id,
        cv.Required("feed_request"): _entity_id,
        cv.Required("feed_counter"): _entity_id,
        cv.Required("stay_awake"): _entity_id,
        cv.Required("firmware_version"): _entity_id,
        # Connect before a scheduled feed and skip it below `frost_below` (fish feeder only).
        cv.Optional("frost_temperature"): _entity_id,
        cv.Optional("frost_below", default=0.0): cv.float_range(min=-20, max=20),
    }
)


def _latlon(value):
    # Accepts a number or a string (`!secret` values arrive as strings).
    try:
        return float(value)
    except (TypeError, ValueError) as err:
        raise cv.Invalid("expected decimal degrees, e.g. 52.37") from err


LOCATION_SCHEMA = cv.Schema(
    {
        cv.Required("latitude"): cv.All(_latlon, cv.float_range(min=-90, max=90)),
        cv.Required("longitude"): cv.All(_latlon, cv.float_range(min=-180, max=180)),
    }
)

BUTTONS_SCHEMA = cv.Schema(
    {
        cv.Optional("sleep"): button.button_schema(FeederButton, icon="mdi:sleep"),
        cv.Optional("calibrate"): button.button_schema(
            FeederButton, icon="mdi:tape-measure", entity_category=ENTITY_CATEGORY_DIAGNOSTIC
        ),
    }
)

SWITCHES_SCHEMA = cv.Schema(
    {
        cv.Optional("stay_awake"): switch.switch_schema(FeederSwitch, icon="mdi:coffee"),
    }
)

SENSOR_DEFS = {
    "battery_voltage": dict(unit_of_measurement=UNIT_VOLT, accuracy_decimals=2,
                            device_class=DEVICE_CLASS_VOLTAGE, state_class=STATE_CLASS_MEASUREMENT),
    "battery_load_voltage": dict(unit_of_measurement=UNIT_VOLT, accuracy_decimals=2,
                                 device_class=DEVICE_CLASS_VOLTAGE, state_class=STATE_CLASS_MEASUREMENT),
    "battery_percent": dict(unit_of_measurement=UNIT_PERCENT, accuracy_decimals=0,
                            state_class=STATE_CLASS_MEASUREMENT),
    "motor_current_avg": dict(unit_of_measurement=UNIT_MILLIAMP, accuracy_decimals=0,
                              device_class=DEVICE_CLASS_CURRENT, state_class=STATE_CLASS_MEASUREMENT),
    "motor_current_peak": dict(unit_of_measurement=UNIT_MILLIAMP, accuracy_decimals=0,
                               device_class=DEVICE_CLASS_CURRENT, state_class=STATE_CLASS_MEASUREMENT),
    "run_time": dict(unit_of_measurement=UNIT_SECOND, accuracy_decimals=1,
                     device_class=DEVICE_CLASS_DURATION, state_class=STATE_CLASS_MEASUREMENT),
    "portions_total": dict(accuracy_decimals=0, state_class=STATE_CLASS_TOTAL_INCREASING),
    "last_portions": dict(accuracy_decimals=0),
    "heartbeat": dict(accuracy_decimals=0, entity_category=ENTITY_CATEGORY_DIAGNOSTIC),
    "last_awake": dict(unit_of_measurement=UNIT_SECOND, accuracy_decimals=1, device_class=DEVICE_CLASS_DURATION,
                       state_class=STATE_CLASS_MEASUREMENT, entity_category=ENTITY_CATEGORY_DIAGNOSTIC),
    "ha_connect_time": dict(unit_of_measurement=UNIT_SECOND, accuracy_decimals=1, device_class=DEVICE_CLASS_DURATION,
                            state_class=STATE_CLASS_MEASUREMENT, entity_category=ENTITY_CATEGORY_DIAGNOSTIC),
}
TEXT_DEFS = {
    "last_feed": dict(device_class=DEVICE_CLASS_TIMESTAMP),
    "last_result": dict(),
    "error": dict(),
    "next_feed": dict(device_class=DEVICE_CLASS_TIMESTAMP),
    "last_sync": dict(device_class=DEVICE_CLASS_TIMESTAMP, entity_category=ENTITY_CATEGORY_DIAGNOSTIC),
    "schedule": dict(),
    "applied_schedule": dict(entity_category=ENTITY_CATEGORY_DIAGNOSTIC),
    "applied_config": dict(entity_category=ENTITY_CATEGORY_DIAGNOSTIC),
    "applied_pause": dict(entity_category=ENTITY_CATEGORY_DIAGNOSTIC),
    "feed_done": dict(entity_category=ENTITY_CATEGORY_DIAGNOSTIC),
    "awake_reason": dict(entity_category=ENTITY_CATEGORY_DIAGNOSTIC),
    "firmware_version": dict(entity_category=ENTITY_CATEGORY_DIAGNOSTIC),
    "wake_reason": dict(entity_category=ENTITY_CATEGORY_DIAGNOSTIC),
    "clock_source": dict(entity_category=ENTITY_CATEGORY_DIAGNOSTIC),
    "calibration": dict(entity_category=ENTITY_CATEGORY_DIAGNOSTIC),
    "driver_fault": dict(entity_category=ENTITY_CATEGORY_DIAGNOSTIC),
}
SENSOR_SETTERS = {
    "battery_voltage": "set_battery_voltage_sensor",
    "battery_load_voltage": "set_battery_load_voltage_sensor",
    "battery_percent": "set_battery_percent_sensor",
    "motor_current_avg": "set_motor_current_avg_sensor",
    "motor_current_peak": "set_motor_current_peak_sensor",
    "run_time": "set_run_time_sensor",
    "portions_total": "set_portions_total_sensor",
    "last_portions": "set_last_portions_sensor",
    "heartbeat": "set_heartbeat_sensor",
    "last_awake": "set_last_awake_sensor",
    "ha_connect_time": "set_ha_connect_sensor",
}
TEXT_SETTERS = {
    "last_feed": "set_last_feed_text",
    "last_result": "set_last_result_text",
    "error": "set_error_text",
    "next_feed": "set_next_feed_text",
    "last_sync": "set_last_sync_text",
    "schedule": "set_schedule_text",
    "applied_schedule": "set_applied_schedule_text",
    "applied_config": "set_applied_config_text",
    "applied_pause": "set_applied_pause_text",
    "feed_done": "set_feed_done_text",
    "awake_reason": "set_awake_text",
    "firmware_version": "set_project_version_text",
    "wake_reason": "set_wake_reason_text",
    "clock_source": "set_clock_source_text",
    "calibration": "set_calibration_text",
    "driver_fault": "set_driver_fault_text",
}

SENSORS_SCHEMA = cv.Schema(
    {
        **{cv.Optional(k): sensor.sensor_schema(**v) for k, v in SENSOR_DEFS.items()},
        **{cv.Optional(k): text_sensor.text_sensor_schema(**v) for k, v in TEXT_DEFS.items()},
    }
)


def _validate_schedule(value):
    # Same rules as feeder_core::parse_schedule, checked again at runtime.
    value = cv.string(value)
    if len(value) > 255:
        raise cv.Invalid("schedule longer than 255 characters")
    return value


CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(FeederComponent),
        cv.Required(CONF_DEVICE_NAME): cv.All(cv.string_strict, cv.Length(min=1, max=32)),
        cv.Optional(CONF_TIMEZONE, default="CET-1CEST,M3.5.0,M10.5.0/3"): _validate_posix_tz,
        cv.Required(CONF_NTP_SERVER): cv.string_strict,
        cv.Required(CONF_CELLS): cv.one_of(3, 4, int=True),
        cv.Required(CONF_DEEP_SLEEP_ID): cv.use_id(deep_sleep.DeepSleepComponent),
        cv.Optional(CONF_LOCATION): LOCATION_SCHEMA,
        cv.Required(CONF_HOME_ASSISTANT): HA_SCHEMA,
        # Keep Wi-Fi on while the motor runs: saves a reconnect when the feeder reports every feed.
        cv.Optional(CONF_WIFI_DURING_MOTOR, default=False): cv.boolean,
        cv.Optional(CONF_BUTTONS, default={}): BUTTONS_SCHEMA,
        cv.Optional(CONF_SWITCHES, default={}): SWITCHES_SCHEMA,
        cv.Required(CONF_PINS): cv.Schema(
            {
                **{cv.Required(k): pins.internal_gpio_output_pin_schema for k in PIN_KEYS_OUT},
                **{cv.Required(k): pins.internal_gpio_input_pin_schema for k in PIN_KEYS_IN},
            }
        ),
        cv.Required(CONF_ADC): cv.Schema(
            {
                cv.Required("ipropi_gpio"): cv.int_range(0, 6),
                cv.Required("vbat_gpio"): cv.int_range(0, 6),
                cv.Required("signal_gpio"): cv.int_range(0, 6),
                cv.Optional("ripropi_ohm", default=3600): cv.float_range(min=100, max=100000),
                cv.Optional("vbat_ratio", default=147.0 / 47.0): cv.float_range(min=1.0, max=10.0),
            }
        ),
        cv.Optional(CONF_DEFAULT_SCHEDULE, default=""): _validate_schedule,
        cv.Optional(CONF_DEFAULTS, default={}): DEFAULTS_SCHEMA,
        cv.Optional(CONF_BATTERY, default={}): BATTERY_SCHEMA,
        cv.Optional(CONF_TIMING, default={}): TIMING_SCHEMA,
        cv.Optional(CONF_SENSORS, default={}): SENSORS_SCHEMA,
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    include_builtin_idf_component("esp_adc")
    include_builtin_idf_component("esp_driver_ledc")

    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)

    cg.add(var.set_device_name(config[CONF_DEVICE_NAME]))
    cg.add(var.set_timezone(config[CONF_TIMEZONE]))
    cg.add(var.set_ntp_server(config[CONF_NTP_SERVER]))
    cg.add(var.set_cells(config[CONF_CELLS]))

    ds = await cg.get_variable(config[CONF_DEEP_SLEEP_ID])
    cg.add(var.set_deep_sleep(ds))
    # Never sleep halfway through an OTA upload.
    ota.request_ota_state_listeners()

    if CONF_LOCATION in config:
        loc = config[CONF_LOCATION]
        cg.add(var.set_location(loc["latitude"], loc["longitude"]))
    ha = config[CONF_HOME_ASSISTANT]
    for index, key in enumerate(HA_INPUTS):
        if key in ha:
            cg.add(var.set_ha_entity(index, ha[key]))
    cg.add(var.set_feed_counter_entity(ha["feed_counter"]))
    cg.add(var.set_frost_below(ha["frost_below"]))
    cg.add(var.set_wifi_during_motor(config[CONF_WIFI_DURING_MOTOR]))
    project = CORE.config.get("esphome", {}).get("project", {})
    cg.add(var.set_project_version(project.get("version", "0")))

    p = config[CONF_PINS]
    pin_vars = {}
    for key in PIN_KEYS_OUT + PIN_KEYS_IN:
        pin_vars[key] = await cg.gpio_pin_expression(p[key])
    cg.add(
        var.set_pins(
            pin_vars["in1"], pin_vars["in2"], pin_vars["enable"], pin_vars["gainsel"],
            pin_vars["fault"], pin_vars["button"], pin_vars["led"],
        )
    )
    cg.add(var.set_imode_pin(pin_vars["imode"]))
    cg.add(var.set_sensor_pins(pin_vars["sensor_edge"], pin_vars["sensor_drive"], pin_vars["sensor_bias"]))

    adc = config[CONF_ADC]
    cg.add(var.set_adc_gpios(adc["ipropi_gpio"], adc["vbat_gpio"], adc["signal_gpio"]))
    cg.add(var.set_ripropi_ohm(adc["ripropi_ohm"]))
    cg.add(var.set_vbat_ratio(adc["vbat_ratio"]))

    cg.add(var.set_default_schedule(config[CONF_DEFAULT_SCHEDULE]))
    d = config[CONF_DEFAULTS]
    cfg = cg.StructInitializer(
        FeederConfig,
        ("pwm_permille", d["pwm"] * 10),
        ("ramp_ms", d["ramp_ms"]),
        ("edges_per_portion", d["edges_per_portion"]),
        ("portion_timeout_ms", d["timeout_ms"]),
        ("edge_stall_ms", d["edge_stall_ms"]),
        ("stop_on_leave", d["stop_on_leave"]),
        ("run_on_ms", d["run_on_ms"]),
        ("sensor_blank_ms", d["sensor_blank_ms"]),
        ("timed_portion_ms", d["timed_portion_ms"]),
        ("stall_ma", d["stall_ma"]),
        ("stall_ms", d["stall_ms"]),
        ("reverse_on_stall", d["reverse_on_stall"]),
        ("reverse_ms", d["reverse_ms"]),
        ("max_retries", d["max_retries"]),
        ("switch_active_low", d["switch_active_low"]),
        ("debounce_us", d["debounce_us"]),
        ("sensor_type", d["sensor_type"]),
        ("com_to_vcc", d["com_to_vcc"]),
        ("max_portions_per_day", d["max_portions_per_day"]),
        ("gain", d["gain"]),
        ("current_limit", d["current_limit"]),
        ("motor_vbat_min_cell_mv", d["motor_vbat_min_cell_mv"]),
    )
    cg.add(var.set_default_config(cfg))

    b = config[CONF_BATTERY]
    cg.add(var.set_battery_thresholds(b["empty_cell_mv"], b["full_cell_mv"], b["low_cell_mv"], b["ota_min_cell_mv"]))
    t = config[CONF_TIMING]
    cg.add(var.set_timing(t["sync_interval"].total_seconds, t["max_late"].total_seconds,
                          t["stay_awake"].total_seconds, t["ha_connect_timeout"].total_seconds,
                          t["ha_states_timeout"].total_seconds, t["update_wait"].total_seconds,
                          t["update_attempts"], t["first_boot"].total_seconds))

    s = config[CONF_SENSORS]
    for key, setter in SENSOR_SETTERS.items():
        if key in s:
            sens = await sensor.new_sensor(s[key])
            cg.add(getattr(var, setter)(sens))
    for key, setter in TEXT_SETTERS.items():
        if key in s:
            ts = await text_sensor.new_text_sensor(s[key])
            cg.add(getattr(var, setter)(ts))

    kinds = {"sleep": FeederButtonKind.SLEEP, "calibrate": FeederButtonKind.CALIBRATE}
    for key, kind in kinds.items():
        if key in config[CONF_BUTTONS]:
            btn = await button.new_button(config[CONF_BUTTONS][key])
            cg.add(btn.set_parent(var, kind))
    if "stay_awake" in config[CONF_SWITCHES]:
        sw = await switch.new_switch(config[CONF_SWITCHES]["stay_awake"])
        cg.add(sw.set_parent(var))
        cg.add(var.set_stay_awake_switch(sw))
