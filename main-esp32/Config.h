#pragma once

#include <stdint.h>

namespace ClusterConfig {

// Firmware version identifier
static constexpr const char* FIRMWARE_VERSION = "0.3.0-phase6";

// ---------------------------------------------------------------------------
// Main ESP32 Potentiometer Pin Assignments (ADC1 Only — BLE/Wi-Fi Compatible)
// ---------------------------------------------------------------------------
static constexpr uint8_t PIN_POT_FUEL        = 33; // ADC1_CH5: 0.0 - 100.0 %
static constexpr uint8_t PIN_POT_BATTERY     = 34; // ADC1_CH6 (input-only): 0.0 - 18.0 V
static constexpr uint8_t PIN_POT_SPEED       = 35; // ADC1_CH7 (input-only): 0.0 - 200.0 km/h
static constexpr uint8_t PIN_POT_RPM         = 36; // ADC1_CH0 (input-only): 0.0 - 8000.0 RPM
static constexpr uint8_t PIN_POT_ENGINE_TEMP = 32; // ADC1_CH4: 0.0 - 130.0 C

// ---------------------------------------------------------------------------
// Main ESP32 <-> CYD UART2 Pin Assignments (3.3 V logic only)
// Main GPIO17 TX -> CYD P3 GPIO35 RX
// Main GPIO16 RX <- CYD P3 GPIO22 TX
// ---------------------------------------------------------------------------
static constexpr int8_t   PIN_CLUSTER_UART_RX = 16;
static constexpr int8_t   PIN_CLUSTER_UART_TX = 17;
static constexpr uint32_t CLUSTER_UART_BAUD   = 115200;

// USB Diagnostics Serial (UART0)
static constexpr uint32_t DEBUG_SERIAL_BAUD   = 115200;

// ---------------------------------------------------------------------------
// ADC & Filtering Parameters
// ---------------------------------------------------------------------------
static constexpr uint8_t  ADC_RESOLUTION_BITS       = 12;
static constexpr uint16_t ADC_MAX_RAW_INT           = 4095;
static constexpr float    ADC_MAX_RAW_FLOAT         = 4095.0f;
static constexpr uint8_t  ADC_SAMPLES_PER_READ      = 8;     // Averaged after 1 discarded dummy read
static constexpr float    ADC_EMA_ALPHA             = 0.25f; // Low-pass smoothing factor (0..1)
static constexpr float    ADC_SNAP_DEADBAND_LSB     = 0.5f;  // Prevents asymptotic rail truncation
static constexpr uint32_t SENSOR_SAMPLE_INTERVAL_MS = 40;    // 25 Hz non-blocking sensor update
static constexpr uint32_t SENSOR_STALE_TIMEOUT_MS   = 500;   // Internal sensor freshness timeout

// ---------------------------------------------------------------------------
// UART Protocol, Telemetry, and Timeout Parameters
// ---------------------------------------------------------------------------
static constexpr uint32_t UART_TELEMETRY_ACTIVE_MS  = 100;  // 10 Hz when ignition is ON
static constexpr uint32_t UART_TELEMETRY_STANDBY_MS = 500;  // 2 Hz keepalive when ignition is OFF
static constexpr uint32_t UART_CYD_HEARTBEAT_TIMEOUT_MS = 2500; // CYD considered disconnected after 2.5 s
static constexpr uint32_t UART_ACK_RETRY_INTERVAL_MS    = 250;  // Ignition command retry interval
static constexpr uint8_t  UART_ACK_MAX_RETRIES          = 3;    // Retries if CYD ACK not received
static constexpr uint32_t DEBUG_LOG_INTERVAL_MS         = 500;  // 2 Hz USB Serial diagnostic stream

// ---------------------------------------------------------------------------
// Signal Engineering Ranges & Authoritative Warning Thresholds (specs.md)
// ---------------------------------------------------------------------------
static constexpr float SPEED_MIN_KMH            = 0.0f;
static constexpr float SPEED_MAX_KMH            = 200.0f;
static constexpr float SPEED_WARN_HIGH_KMH      = 140.0f; // Warning strictly > 140.0

static constexpr float BATTERY_MIN_V            = 0.0f;
static constexpr float BATTERY_MAX_V            = 18.0f;
static constexpr float BATTERY_WARN_LOW_V       = 9.6f;   // Warning strictly < 9.6
static constexpr float BATTERY_WARN_HIGH_V      = 14.7f;  // Warning strictly > 14.7

static constexpr float FUEL_MIN_PCT             = 0.0f;
static constexpr float FUEL_MAX_PCT             = 100.0f;
static constexpr float FUEL_WARN_LOW_PCT        = 10.0f;  // Warning <= 10.0

static constexpr float RPM_MIN                  = 0.0f;
static constexpr float RPM_MAX                  = 8000.0f;
static constexpr float RPM_WARN_HIGH            = 7000.0f; // Warning strictly > 7000.0

static constexpr float ENGINE_TEMP_MIN_C        = 0.0f;
static constexpr float ENGINE_TEMP_MAX_C        = 130.0f;
static constexpr float ENGINE_TEMP_WARN_HIGH_C  = 105.0f; // Warning strictly > 105.0

} // namespace ClusterConfig
