#pragma once

#include "esphome/core/component.h"
#include "esphome/core/version.h"
#include "esphome/components/ble_client/ble_client.h"
#include "esphome/components/esp32_ble/ble_uuid.h"
#include "esphome/components/climate/climate.h"
#include "esphome/components/climate/climate_mode.h"
#include "esphome/components/light/light_output.h"
#include "esphome/components/light/light_state.h"
#include "esphome/components/sensor/sensor.h"
#include "esphome/components/select/select.h"
#include <cinttypes>
#include <vector>

namespace esphome {
namespace dometic_fjx7 {

using esp32_ble::ESPBTUUID;

// DDM Protocol constants
static const uint8_t DDM_CMD_REPORT = 0x10;
static const uint8_t DDM_CMD_SET = 0x11;
static const uint8_t DDM_CMD_SUBSCRIBE = 0x12;

static const uint8_t DDM_PARAM_POWER = 0x01;
static const uint8_t DDM_PARAM_FAN_SPEED = 0x02;
static const uint8_t DDM_PARAM_AC_MODE = 0x03;
static const uint8_t DDM_PARAM_TARGET_TEMP = 0x04;
static const uint8_t DDM_PARAM_INTERIOR_LIGHT = 0x05;
static const uint8_t DDM_PARAM_FAN_SPEED_PCT = 0x06;
static const uint8_t DDM_PARAM_MEASURED_TEMP = 0x0A;
static const uint8_t DDM_PARAM_EXTERIOR_LIGHT = 0x0E;
static const uint8_t DDM_PARAM_SLEEP = 0x1B;
static const uint8_t DDM_PARAM_ADAPTIVE_POWER = 0x2D;

static const uint8_t DDM_GROUP_LO = 0x02;
static const uint8_t DDM_GROUP_HI = 0x01;

static const uint32_t AC_MODE_COOL = 0;
static const uint32_t AC_MODE_HEAT = 1;
static const uint32_t AC_MODE_FAN_ONLY = 2;
static const uint32_t AC_MODE_AUTO = 3;
static const uint32_t AC_MODE_DRY = 4;

static const uint32_t FAN_LOW = 0;
static const uint32_t FAN_MED = 1;
static const uint32_t FAN_HIGH = 2;
static const uint32_t FAN_TURBO = 3;
static const uint32_t FAN_AUTO = 5;

// Target temperature range accepted by the unit (matches the ADBD panel).
static const float TARGET_TEMP_MIN = 16.0f;
static const float TARGET_TEMP_MAX = 31.0f;

// Adaptive Power Mode (param 0x2D) raw values, indexed identically to the
// option strings exposed in select/__init__.py ("4A", "5A", "6A", "7A",
// "Unlimited"). Sniffed on an FJZ7 2200 (PR #6). Values 4/5/6 are reserved
// (possibly used on higher-current models) and are not exposed.
// Not yet confirmed on FJX-series units, so the parameter is only
// subscribed to when the adaptive_power select is configured in YAML.
static const uint32_t ADAPTIVE_POWER_VALUES[] = {0, 1, 2, 3, 7};
static const size_t ADAPTIVE_POWER_COUNT = 5;

static const ESPBTUUID SERVICE_UUID =
    ESPBTUUID::from_raw("537a0400-0995-481f-926c-1604e23fd515");
static const ESPBTUUID WRITE_CHAR_UUID =
    ESPBTUUID::from_raw("537a0401-0995-481f-926c-1604e23fd515");
static const ESPBTUUID NOTIFY_CHAR_UUID =
    ESPBTUUID::from_raw("537a0402-0995-481f-926c-1604e23fd515");

class DometicFJX7Climate;
class DometicFJX7Light;
class DometicFJX7Select;

class DometicFJX7 : public ble_client::BLEClientNode, public Component {
 public:
  void setup() override;
  void loop() override;
  void gattc_event_handler(esp_gattc_cb_event_t event, esp_gatt_if_t gattc_if,
                           esp_ble_gattc_cb_param_t *param) override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::AFTER_BLUETOOTH; }

  void set_climate(DometicFJX7Climate *climate) { this->climate_ = climate; }
  void set_interior_light(DometicFJX7Light *light) { this->interior_light_ = light; }
  void set_exterior_light(DometicFJX7Light *light) { this->exterior_light_ = light; }
  void set_measured_temp_sensor(sensor::Sensor *sensor) { this->measured_temp_sensor_ = sensor; }
  void set_fan_speed_pct_sensor(sensor::Sensor *sensor) { this->fan_speed_pct_sensor_ = sensor; }
  void set_adaptive_power_select(DometicFJX7Select *select) { this->adaptive_power_select_ = select; }

  void send_set_command(uint8_t param, uint32_t value);

 protected:
  void send_subscribe_(uint8_t param);
  void handle_report_(const uint8_t *data, uint16_t length);
  void publish_fan_speed_pct_();

  uint16_t write_handle_{0};
  uint16_t notify_handle_{0};
  bool subscribed_{false};

  bool power_{false};
  uint32_t fan_speed_{0};
  uint32_t ac_mode_{0};
  uint32_t target_temp_milli_{22000};
  int32_t measured_temp_milli_{0};  // signed: cabin can be below 0 C
  uint32_t fan_speed_pct_{0};
  bool interior_light_state_{false};
  bool exterior_light_state_{false};
  bool sleep_active_{false};
  uint32_t adaptive_power_{0};

  DometicFJX7Climate *climate_{nullptr};
  DometicFJX7Light *interior_light_{nullptr};
  DometicFJX7Light *exterior_light_{nullptr};
  sensor::Sensor *measured_temp_sensor_{nullptr};
  sensor::Sensor *fan_speed_pct_sensor_{nullptr};
  DometicFJX7Select *adaptive_power_select_{nullptr};

  std::vector<uint8_t> subscribe_queue_;
  uint8_t subscribe_idx_{0};
  uint32_t last_subscribe_send_{0};
  uint32_t last_poll_{0};
};

class DometicFJX7Climate : public climate::Climate, public Component {
 public:
  void setup() override;
  void set_parent(DometicFJX7 *parent) { this->parent_ = parent; }

  climate::ClimateTraits traits() override;
  void update_state(bool power, uint32_t ac_mode, uint32_t fan_speed,
                    float target_temp, float current_temp, bool sleep_active);

 protected:
  void control(const climate::ClimateCall &call) override;
  DometicFJX7 *parent_{nullptr};

  // Last state actually published. The AC reports each parameter separately,
  // so update_state() runs several times per change (and on every 30 s poll).
  // Republishing unchanged state spammed MQTT (6 identical bursts per command)
  // and kept re-opening Node-RED's echo-suppression window, dropping presses.
  bool published_{false};
  bool last_power_{false};
  uint32_t last_ac_mode_{0};
  uint32_t last_fan_speed_{0};
  float last_target_temp_{0};
  float last_current_temp_{0};
  bool last_sleep_{false};
};

class DometicFJX7Light : public light::LightOutput, public Component {
 public:
  void setup() override {}
  void set_parent(DometicFJX7 *parent) { this->parent_ = parent; }
  void set_param(uint8_t param) { this->param_ = param; }

  light::LightTraits get_traits() override;
  void write_state(light::LightState *state) override;
  void update_state(bool on);

 protected:
  DometicFJX7 *parent_{nullptr};
  uint8_t param_{0};
  light::LightState *light_state_{nullptr};
  uint32_t last_device_report_{0};
  bool last_device_state_{false};
};

class DometicFJX7Select : public select::Select, public Component {
 public:
  void setup() override {}
  void set_parent(DometicFJX7 *parent) { this->parent_ = parent; }

  // Called from DometicFJX7::handle_report_ when the device reports its
  // current Adaptive Power Mode raw value (0/1/2/3/7). Maps it back to the
  // matching option index and publishes it — this is the only place that
  // updates the visible HA state, so the UI always reflects device-confirmed
  // state rather than what was merely requested.
  void update_state(uint32_t value);

 protected:
  void control(size_t index) override;
  DometicFJX7 *parent_{nullptr};
};

}  // namespace dometic_fjx7
}  // namespace esphome
