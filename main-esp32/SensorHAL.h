#pragma once

#include <Arduino.h>
#include "ClusterState.h"
#include "Config.h"

class SensorHAL {
public:
  SensorHAL();

  // Configures ADC1 resolution (12-bit) and 11 dB attenuation (0..3.3 V range) on all 5 pins
  void begin();

  // Non-blocking periodic sample pass; updates `state` when interval elapses.
  // Returns true if a new sample pass executed on this call.
  bool update(ClusterState& state, uint32_t now_ms);

  // Forces an immediate sample pass regardless of timer (used once at startup)
  void sampleNow(ClusterState& state, uint32_t now_ms);

  // Channel metadata accessors for diagnostics
  static uint8_t     pinForChannel(uint8_t channel);
  static const char* nameForChannel(uint8_t channel);

private:
  uint16_t readAveragedChannel(uint8_t pin, bool& fault_out);

  bool     initialized_;
  bool     first_sample_;
  uint32_t last_sample_ms_;
  uint16_t raw_adc_[SENSOR_CHANNEL_COUNT];
  float    filtered_adc_[SENSOR_CHANNEL_COUNT];
};
