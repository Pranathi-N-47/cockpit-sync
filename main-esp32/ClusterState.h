#pragma once

#include <stddef.h>
#include <stdint.h>
#include "Config.h"
#include "Protocol.h"

// Command acknowledgement outcomes
enum class IgnitionCmdResult : uint8_t {
  ACK_TURNED_ON = 0,
  ACK_ALREADY_ON,
  ACK_TURNED_OFF,
  ACK_ALREADY_OFF,
  NACK_INVALID_CMD
};

// Authoritative cluster telemetry and control state owned by Main ESP32
struct ClusterState {
  // Raw & filtered ADC diagnostics (0..4095)
  uint16_t raw_adc[SENSOR_CHANNEL_COUNT];
  float    filtered_adc[SENSOR_CHANNEL_COUNT];

  // Validated engineering values (rounded to 0.1 display resolution)
  float fuel_percent;      // 0.0 - 100.0 %
  float battery_voltage;   // 0.0 - 18.0 V
  float speed_kmh;         // 0.0 - 200.0 km/h
  float rpm;               // 0.0 - 8000.0 RPM
  float engine_temp_c;     // 0.0 - 130.0 C

  // Authoritative warning flags (evaluated strictly on Main ESP32)
  bool warn_speed_high;
  bool warn_battery_low;
  bool warn_battery_high;
  bool warn_fuel_low;
  bool warn_rpm_high;
  bool warn_engine_temp_high;
  bool sensor_fault;

  // Combined machine-readable fault mask
  uint32_t fault_flags;

  // Sequencing & freshness
  uint32_t sequence;
  uint32_t timestamp_ms;
  uint32_t last_sensor_update_ms;
  uint32_t last_cyd_rx_ms;

  // System / connection state
  IgnitionState  ignition;
  ClusterScreen  active_screen;
  bool           ble_connected;
  bool           cyd_connected;

  // Connected cockpit navigation & call state
  NavigationData nav;
  CallData       call;
};

// Lifecycle & pure conversion/validation helpers (host-testable)
void ClusterState_init(ClusterState& state, uint32_t now_ms = 0);

float ClusterState_roundTenth(float value);
float ClusterState_clamp(float value, float min_val, float max_val);

// Converts filtered 12-bit ADC readings (0..4095) into engineering units and updates warnings
void ClusterState_updateFromAdc(
    ClusterState& state,
    const uint16_t raw_adc[SENSOR_CHANNEL_COUNT],
    const float filtered_adc[SENSOR_CHANNEL_COUNT],
    bool adc_fault_detected,
    uint32_t now_ms);

// Evaluates specs.md warning thresholds against current engineering values in `state`
void ClusterState_evaluateWarnings(ClusterState& state);

// Applies an ignition command ("ignition_on" or "ignition_off"); duplicate commands are harmless
IgnitionCmdResult ClusterState_applyIgnitionCommand(
    ClusterState& state,
    const char* cmd,
    uint32_t now_ms);

// Updates CYD connection status and FAULT_UART_STALE bit cleanly
void ClusterState_setCydConnected(ClusterState& state, bool connected);

// Maps individual fault bit to machine-readable name from specs.md (or nullptr if unknown)
const char* ClusterState_faultBitName(uint32_t single_bit);

// Formats active fault names as comma-separated text (e.g., "FUEL_LOW,BATTERY_LOW" or "NONE")
size_t ClusterState_formatFaultList(uint32_t fault_flags, char* out_buf, size_t out_buf_size);
