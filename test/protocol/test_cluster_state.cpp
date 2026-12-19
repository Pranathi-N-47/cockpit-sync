#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../../firmware/main-esp32/ClusterState.h"

namespace {

bool approxEq(float a, float b, float eps = 0.05f) {
  return fabsf(a - b) <= eps;
}

float adcForEngineering(float target, float max_range) {
  return (target / max_range) * ClusterConfig::ADC_MAX_RAW_FLOAT;
}

void testInitialAndIgnitionBehavior() {
  ClusterState s;
  ClusterState_init(s, 100);
  assert(s.ignition == IgnitionState::OFF);
  assert(s.fault_flags == FAULT_NONE);

  // Duplicate OFF while OFF -> harmless ACK_ALREADY_OFF
  assert(ClusterState_applyIgnitionCommand(s, "ignition_off", 110) == IgnitionCmdResult::ACK_ALREADY_OFF);
  assert(s.ignition == IgnitionState::OFF);

  // Invalid command -> NACK, state unchanged
  assert(ClusterState_applyIgnitionCommand(s, "start_car", 120) == IgnitionCmdResult::NACK_INVALID_CMD);
  assert(s.ignition == IgnitionState::OFF);

  // Valid TURN ON
  assert(ClusterState_applyIgnitionCommand(s, "ignition_on", 130) == IgnitionCmdResult::ACK_TURNED_ON);
  assert(s.ignition == IgnitionState::ON);

  // Duplicate TURN ON -> harmless ACK_ALREADY_ON
  const uint32_t seq_before = s.sequence;
  assert(ClusterState_applyIgnitionCommand(s, "ignition_on", 140) == IgnitionCmdResult::ACK_ALREADY_ON);
  assert(s.ignition == IgnitionState::ON);
  assert(s.sequence == seq_before);

  // Invalid command while ON -> NACK, state remains ON
  assert(ClusterState_applyIgnitionCommand(s, "", 150) == IgnitionCmdResult::NACK_INVALID_CMD);
  assert(s.ignition == IgnitionState::ON);

  // Valid TURN OFF
  assert(ClusterState_applyIgnitionCommand(s, "ignition_off", 160) == IgnitionCmdResult::ACK_TURNED_OFF);
  assert(s.ignition == IgnitionState::OFF);
}

void runCase(
    float fuel_pct,
    float batt_v,
    float speed_kmh,
    float rpm_val,
    float temp_c,
    uint32_t expected_faults) {
  ClusterState s;
  ClusterState_init(s, 0);

  float filt[SENSOR_CHANNEL_COUNT];
  filt[CH_FUEL]        = adcForEngineering(fuel_pct,  100.0f);
  filt[CH_BATTERY]     = adcForEngineering(batt_v,    18.0f);
  filt[CH_SPEED]       = adcForEngineering(speed_kmh, 200.0f);
  filt[CH_RPM]         = adcForEngineering(rpm_val,   8000.0f);
  filt[CH_ENGINE_TEMP] = adcForEngineering(temp_c,    130.0f);

  uint16_t raw[SENSOR_CHANNEL_COUNT];
  for (int i = 0; i < SENSOR_CHANNEL_COUNT; ++i) {
    raw[i] = static_cast<uint16_t>(roundf(filt[i]));
  }

  ClusterState_updateFromAdc(s, raw, filt, false, 200);

  assert(approxEq(s.fuel_percent,    fuel_pct));
  assert(approxEq(s.battery_voltage, batt_v));
  assert(approxEq(s.speed_kmh,       speed_kmh));
  assert(approxEq(s.rpm,             rpm_val));
  assert(approxEq(s.engine_temp_c,   temp_c));

  if (s.fault_flags != expected_faults) {
    char actual_names[160];
    char expected_names[160];
    ClusterState_formatFaultList(s.fault_flags, actual_names, sizeof(actual_names));
    ClusterState_formatFaultList(expected_faults, expected_names, sizeof(expected_names));
    fprintf(stderr,
            "Boundary mismatch for [fuel=%.1f batt=%.1f speed=%.1f rpm=%.1f temp=%.1f]: "
            "got [%s] (0x%X), expected [%s] (0x%X)\n",
            s.fuel_percent, s.battery_voltage, s.speed_kmh, s.rpm, s.engine_temp_c,
            actual_names, s.fault_flags, expected_names, expected_faults);
    assert(s.fault_flags == expected_faults);
  }
}

void testAllSpecsBoundaries() {
  // Baseline healthy mid-band state: Fuel 50%, Batt 12.0V, Speed 100 km/h, RPM 3000, Temp 90C
  runCase(50.0f, 12.0f, 100.0f, 3000.0f, 90.0f, FAULT_NONE);

  // 1. Speed boundaries (specs.md Section 3.1 & 7): > 140.0 triggers SPEED_HIGH
  runCase(50.0f, 12.0f, 0.0f,   3000.0f, 90.0f, FAULT_NONE);
  runCase(50.0f, 12.0f, 140.0f, 3000.0f, 90.0f, FAULT_NONE);
  runCase(50.0f, 12.0f, 140.1f, 3000.0f, 90.0f, FAULT_SPEED_HIGH);
  runCase(50.0f, 12.0f, 141.0f, 3000.0f, 90.0f, FAULT_SPEED_HIGH);
  runCase(50.0f, 12.0f, 200.0f, 3000.0f, 90.0f, FAULT_SPEED_HIGH);

  // 2. Battery boundaries (specs.md Section 3.2 & 7): < 9.6 -> BATTERY_LOW; > 14.7 -> BATTERY_HIGH
  runCase(50.0f, 0.0f,  100.0f, 3000.0f, 90.0f, FAULT_BATTERY_LOW);
  runCase(50.0f, 9.5f,  100.0f, 3000.0f, 90.0f, FAULT_BATTERY_LOW);
  runCase(50.0f, 9.6f,  100.0f, 3000.0f, 90.0f, FAULT_NONE);
  runCase(50.0f, 12.0f, 100.0f, 3000.0f, 90.0f, FAULT_NONE);
  runCase(50.0f, 14.7f, 100.0f, 3000.0f, 90.0f, FAULT_NONE);
  runCase(50.0f, 14.8f, 100.0f, 3000.0f, 90.0f, FAULT_BATTERY_HIGH);
  runCase(50.0f, 18.0f, 100.0f, 3000.0f, 90.0f, FAULT_BATTERY_HIGH);

  // 3. Fuel boundaries (specs.md Section 3.3 & 7): <= 10.0 -> FUEL_LOW
  runCase(0.0f,   12.0f, 100.0f, 3000.0f, 90.0f, FAULT_FUEL_LOW);
  runCase(10.0f,  12.0f, 100.0f, 3000.0f, 90.0f, FAULT_FUEL_LOW);
  runCase(10.1f,  12.0f, 100.0f, 3000.0f, 90.0f, FAULT_NONE);
  runCase(100.0f, 12.0f, 100.0f, 3000.0f, 90.0f, FAULT_NONE);

  // 4. RPM boundaries (specs.md Section 3.4 & 7): > 7000.0 -> RPM_HIGH
  runCase(50.0f, 12.0f, 100.0f, 0.0f,    90.0f, FAULT_NONE);
  runCase(50.0f, 12.0f, 100.0f, 850.0f,  90.0f, FAULT_NONE);
  runCase(50.0f, 12.0f, 100.0f, 7000.0f, 90.0f, FAULT_NONE);
  runCase(50.0f, 12.0f, 100.0f, 7000.1f, 90.0f, FAULT_RPM_HIGH);
  runCase(50.0f, 12.0f, 100.0f, 7001.0f, 90.0f, FAULT_RPM_HIGH);
  runCase(50.0f, 12.0f, 100.0f, 8000.0f, 90.0f, FAULT_RPM_HIGH);

  // 5. Engine Temperature boundaries (specs.md Section 3.5 & 7): > 105.0 -> ENGINE_TEMP_HIGH
  runCase(50.0f, 12.0f, 100.0f, 3000.0f, 0.0f,   FAULT_NONE);
  runCase(50.0f, 12.0f, 100.0f, 3000.0f, 75.0f,  FAULT_NONE);
  runCase(50.0f, 12.0f, 100.0f, 3000.0f, 105.0f, FAULT_NONE);
  runCase(50.0f, 12.0f, 100.0f, 3000.0f, 105.1f, FAULT_ENGINE_TEMP_HIGH);
  runCase(50.0f, 12.0f, 100.0f, 3000.0f, 106.0f, FAULT_ENGINE_TEMP_HIGH);
  runCase(50.0f, 12.0f, 100.0f, 3000.0f, 130.0f, FAULT_ENGINE_TEMP_HIGH);

  // 6. Simultaneous multi-warning & sensor fault test
  ClusterState multi;
  ClusterState_init(multi, 0);
  uint16_t bad_raw[5] = {0, 5000, 4095, 4095, 4095}; // 5000 > 4095 -> SENSOR_FAULT
  float bad_filt[5]   = {0.0f, 4095.0f, 4095.0f, 4095.0f, 4095.0f};
  ClusterState_updateFromAdc(multi, bad_raw, bad_filt, false, 500);
  const uint32_t expected_multi =
      FAULT_FUEL_LOW | FAULT_BATTERY_HIGH | FAULT_SPEED_HIGH |
      FAULT_RPM_HIGH | FAULT_ENGINE_TEMP_HIGH | FAULT_SENSOR_FAULT;
  assert(multi.fault_flags == expected_multi);
}

} // namespace

int main() {
  testInitialAndIgnitionBehavior();
  testAllSpecsBoundaries();
  printf("ALL specs.md boundary and ignition state tests PASSED!\n");
  return 0;
}
