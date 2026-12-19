#include "SensorHAL.h"

#include <math.h>

using namespace ClusterConfig;

namespace {

static constexpr uint8_t kChannelPins[SENSOR_CHANNEL_COUNT] = {
    PIN_POT_FUEL,        // CH_FUEL        -> GPIO33
    PIN_POT_BATTERY,     // CH_BATTERY     -> GPIO34 (input-only)
    PIN_POT_SPEED,       // CH_SPEED       -> GPIO35 (input-only)
    PIN_POT_RPM,         // CH_RPM         -> GPIO36 (ADC1_CH0, input-only)
    PIN_POT_ENGINE_TEMP  // CH_ENGINE_TEMP -> GPIO32
};

static constexpr const char* kChannelNames[SENSOR_CHANNEL_COUNT] = {
    "FUEL",
    "BATTERY",
    "SPEED",
    "RPM",
    "ENGINE_TEMP"
};

} // namespace

SensorHAL::SensorHAL()
    : initialized_(false),
      first_sample_(true),
      last_sample_ms_(0) {
  for (uint8_t i = 0; i < SENSOR_CHANNEL_COUNT; ++i) {
    raw_adc_[i]      = 0;
    filtered_adc_[i] = 0.0f;
  }
}

void SensorHAL::begin() {
  // Set 12-bit ADC width (0..4095) and 11 dB attenuation (~0..3.3 V range) on ADC1 pins.
  // GPIO34-36 are input-only; explicit INPUT mode without pullups avoids driving any input.
  analogReadResolution(ADC_RESOLUTION_BITS);

  for (uint8_t i = 0; i < SENSOR_CHANNEL_COUNT; ++i) {
    const uint8_t pin = kChannelPins[i];
    pinMode(pin, INPUT);
    analogSetPinAttenuation(pin, ADC_11db);
  }

  initialized_  = true;
  first_sample_ = true;
}

bool SensorHAL::update(ClusterState& state, uint32_t now_ms) {
  if (!initialized_) {
    begin();
  }

  if (!first_sample_ && (now_ms - last_sample_ms_) < SENSOR_SAMPLE_INTERVAL_MS) {
    // Flag sensor staleness if sampling was unexpectedly starved
    if ((now_ms - state.last_sensor_update_ms) > SENSOR_STALE_TIMEOUT_MS) {
      state.sensor_fault = true;
      ClusterState_evaluateWarnings(state);
    }
    return false;
  }

  sampleNow(state, now_ms);
  return true;
}

void SensorHAL::sampleNow(ClusterState& state, uint32_t now_ms) {
  if (!initialized_) {
    begin();
  }

  bool any_fault = false;

  for (uint8_t ch = 0; ch < SENSOR_CHANNEL_COUNT; ++ch) {
    bool ch_fault = false;
    const uint16_t avg_raw = readAveragedChannel(kChannelPins[ch], ch_fault);
    if (ch_fault) {
      any_fault = true;
    }

    raw_adc_[ch] = avg_raw;
    const float sample_f = static_cast<float>(avg_raw);

    if (first_sample_) {
      filtered_adc_[ch] = sample_f;
    } else {
      float next = (ADC_EMA_ALPHA * sample_f) + ((1.0f - ADC_EMA_ALPHA) * filtered_adc_[ch]);
      // Snap within sub-LSB deadband so 0 and 4095 endpoints reach exact rails cleanly
      if (fabsf(sample_f - next) < ADC_SNAP_DEADBAND_LSB) {
        next = sample_f;
      }
      filtered_adc_[ch] = next;
    }
  }

  first_sample_   = false;
  last_sample_ms_ = now_ms;

  ClusterState_updateFromAdc(state, raw_adc_, filtered_adc_, any_fault, now_ms);
}

uint16_t SensorHAL::readAveragedChannel(uint8_t pin, bool& fault_out) {
  fault_out = false;

  // Discard first conversion after mux switch to reduce cross-channel capacitance carryover
  (void)analogRead(pin);

  uint32_t sum = 0;
  uint8_t  valid_reads = 0;

  for (uint8_t s = 0; s < ADC_SAMPLES_PER_READ; ++s) {
    const uint16_t r = analogRead(pin);
    if (r > ADC_MAX_RAW_INT) {
      fault_out = true;
      continue;
    }
    sum += r;
    valid_reads++;
  }

  if (valid_reads == 0) {
    fault_out = true;
    return 0;
  }

  // Rounded integer mean
  return static_cast<uint16_t>((sum + (valid_reads / 2u)) / valid_reads);
}

uint8_t SensorHAL::pinForChannel(uint8_t channel) {
  if (channel >= SENSOR_CHANNEL_COUNT) {
    return 0;
  }
  return kChannelPins[channel];
}

const char* SensorHAL::nameForChannel(uint8_t channel) {
  if (channel >= SENSOR_CHANNEL_COUNT) {
    return "UNKNOWN";
  }
  return kChannelNames[channel];
}
