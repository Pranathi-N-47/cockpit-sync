#include "ClusterState.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

using namespace ClusterConfig;

void ClusterState_init(ClusterState& state, uint32_t now_ms) {
  memset(&state, 0, sizeof(ClusterState));
  state.ignition              = IgnitionState::OFF; // Safe default per spec
  state.active_screen         = ClusterScreen::DASHBOARD;
  state.ble_connected         = false;
  state.cyd_connected         = false;
  state.timestamp_ms          = now_ms;
  state.last_sensor_update_ms = now_ms;
  state.sequence              = 0;
  state.fault_flags           = FAULT_NONE;
}

float ClusterState_clamp(float value, float min_val, float max_val) {
  if (isnan(value) || value < min_val) {
    return min_val;
  }
  if (value > max_val) {
    return max_val;
  }
  return value;
}

float ClusterState_roundTenth(float value) {
  return roundf(value * 10.0f) / 10.0f;
}

void ClusterState_updateFromAdc(
    ClusterState& state,
    const uint16_t raw_adc[SENSOR_CHANNEL_COUNT],
    const float filtered_adc[SENSOR_CHANNEL_COUNT],
    bool adc_fault_detected,
    uint32_t now_ms) {

  bool range_fault = adc_fault_detected;

  for (uint8_t i = 0; i < SENSOR_CHANNEL_COUNT; ++i) {
    state.raw_adc[i] = raw_adc[i];
    if (raw_adc[i] > ADC_MAX_RAW_INT || isnan(filtered_adc[i]) ||
        filtered_adc[i] < -1.0f || filtered_adc[i] > (ADC_MAX_RAW_FLOAT + 1.0f)) {
      range_fault = true;
    }
    state.filtered_adc[i] = ClusterState_clamp(filtered_adc[i], 0.0f, ADC_MAX_RAW_FLOAT);
  }

  // Normalized [0.0 .. 1.0] per specs.md Section 4
  const float norm_fuel  = state.filtered_adc[CH_FUEL]        / ADC_MAX_RAW_FLOAT;
  const float norm_batt  = state.filtered_adc[CH_BATTERY]     / ADC_MAX_RAW_FLOAT;
  const float norm_speed = state.filtered_adc[CH_SPEED]       / ADC_MAX_RAW_FLOAT;
  const float norm_rpm   = state.filtered_adc[CH_RPM]         / ADC_MAX_RAW_FLOAT;
  const float norm_temp  = state.filtered_adc[CH_ENGINE_TEMP] / ADC_MAX_RAW_FLOAT;

  // Convert and clamp to configured engineering ranges, quantized to 0.1 display precision
  // so displayed numbers and threshold comparisons never disagree at exact boundaries.
  state.fuel_percent = ClusterState_clamp(
      ClusterState_roundTenth(norm_fuel * FUEL_MAX_PCT),
      FUEL_MIN_PCT, FUEL_MAX_PCT);

  state.battery_voltage = ClusterState_clamp(
      ClusterState_roundTenth(norm_batt * BATTERY_MAX_V),
      BATTERY_MIN_V, BATTERY_MAX_V);

  state.speed_kmh = ClusterState_clamp(
      ClusterState_roundTenth(norm_speed * SPEED_MAX_KMH),
      SPEED_MIN_KMH, SPEED_MAX_KMH);

  state.rpm = ClusterState_clamp(
      ClusterState_roundTenth(norm_rpm * RPM_MAX),
      RPM_MIN, RPM_MAX);

  state.engine_temp_c = ClusterState_clamp(
      ClusterState_roundTenth(norm_temp * ENGINE_TEMP_MAX_C),
      ENGINE_TEMP_MIN_C, ENGINE_TEMP_MAX_C);

  state.sensor_fault          = range_fault;
  state.last_sensor_update_ms = now_ms;
  state.timestamp_ms          = now_ms;
  state.sequence             += 1;

  ClusterState_evaluateWarnings(state);
}

void ClusterState_evaluateWarnings(ClusterState& state) {
  // Explicit comparisons matching specs.md Section 5
  state.warn_speed_high       = (state.speed_kmh > SPEED_WARN_HIGH_KMH);
  state.warn_battery_low      = (state.battery_voltage < BATTERY_WARN_LOW_V);
  state.warn_battery_high     = (state.battery_voltage > BATTERY_WARN_HIGH_V);
  state.warn_fuel_low         = (state.fuel_percent <= FUEL_WARN_LOW_PCT);
  state.warn_rpm_high         = (state.rpm > RPM_WARN_HIGH);
  state.warn_engine_temp_high = (state.engine_temp_c > ENGINE_TEMP_WARN_HIGH_C);

  // Preserve non-sensor communication fault bits while refreshing signal warning bits
  const uint32_t preserved_comm_bits =
      state.fault_flags & (FAULT_UART_STALE | FAULT_BLE_DISCONNECTED);

  uint32_t flags = preserved_comm_bits;
  if (state.warn_speed_high)       flags |= FAULT_SPEED_HIGH;
  if (state.warn_battery_low)      flags |= FAULT_BATTERY_LOW;
  if (state.warn_battery_high)     flags |= FAULT_BATTERY_HIGH;
  if (state.warn_fuel_low)         flags |= FAULT_FUEL_LOW;
  if (state.warn_rpm_high)         flags |= FAULT_RPM_HIGH;
  if (state.warn_engine_temp_high) flags |= FAULT_ENGINE_TEMP_HIGH;
  if (state.sensor_fault)          flags |= FAULT_SENSOR_FAULT;

  state.fault_flags = flags;
}

IgnitionCmdResult ClusterState_applyIgnitionCommand(
    ClusterState& state,
    const char* cmd,
    uint32_t now_ms) {

  if (cmd == nullptr) {
    return IgnitionCmdResult::NACK_INVALID_CMD;
  }

  if (strcmp(cmd, "ignition_on") == 0) {
    state.timestamp_ms = now_ms;
    if (state.ignition == IgnitionState::ON) {
      return IgnitionCmdResult::ACK_ALREADY_ON;
    }
    state.ignition = IgnitionState::ON;
    state.sequence += 1;
    return IgnitionCmdResult::ACK_TURNED_ON;
  }

  if (strcmp(cmd, "ignition_off") == 0) {
    state.timestamp_ms = now_ms;
    if (state.ignition == IgnitionState::OFF) {
      return IgnitionCmdResult::ACK_ALREADY_OFF;
    }
    state.ignition = IgnitionState::OFF;
    state.sequence += 1;
    return IgnitionCmdResult::ACK_TURNED_OFF;
  }

  return IgnitionCmdResult::NACK_INVALID_CMD;
}

const char* ClusterState_faultBitName(uint32_t single_bit) {
  switch (single_bit) {
    case FAULT_SPEED_HIGH:       return "SPEED_HIGH";
    case FAULT_BATTERY_LOW:      return "BATTERY_LOW";
    case FAULT_BATTERY_HIGH:     return "BATTERY_HIGH";
    case FAULT_FUEL_LOW:         return "FUEL_LOW";
    case FAULT_RPM_HIGH:         return "RPM_HIGH";
    case FAULT_ENGINE_TEMP_HIGH: return "ENGINE_TEMP_HIGH";
    case FAULT_SENSOR_FAULT:     return "SENSOR_FAULT";
    case FAULT_UART_STALE:       return "UART_DISCONNECTED";
    case FAULT_BLE_DISCONNECTED: return "BLE_DISCONNECTED";
    default:                     return nullptr;
  }
}

size_t ClusterState_formatFaultList(uint32_t fault_flags, char* out_buf, size_t out_buf_size) {
  if (out_buf == nullptr || out_buf_size == 0) {
    return 0;
  }

  if (fault_flags == FAULT_NONE) {
    snprintf(out_buf, out_buf_size, "NONE");
    return strlen(out_buf);
  }

  static const uint32_t ordered_bits[] = {
      FAULT_SPEED_HIGH,
      FAULT_BATTERY_LOW,
      FAULT_BATTERY_HIGH,
      FAULT_FUEL_LOW,
      FAULT_RPM_HIGH,
      FAULT_ENGINE_TEMP_HIGH,
      FAULT_SENSOR_FAULT,
      FAULT_UART_STALE,
      FAULT_BLE_DISCONNECTED
  };

  out_buf[0] = '\0';
  size_t used = 0;

  for (size_t i = 0; i < (sizeof(ordered_bits) / sizeof(ordered_bits[0])); ++i) {
    const uint32_t bit = ordered_bits[i];
    if ((fault_flags & bit) == 0u) {
      continue;
    }
    const char* name = ClusterState_faultBitName(bit);
    if (name == nullptr) {
      continue;
    }
    const int written = snprintf(
        out_buf + used,
        out_buf_size - used,
        "%s%s",
        (used > 0 ? "," : ""),
        name);
    if (written < 0 || static_cast<size_t>(written) >= (out_buf_size - used)) {
      used = out_buf_size - 1;
      out_buf[used] = '\0';
      break;
    }
    used += static_cast<size_t>(written);
  }

  return used;
}
