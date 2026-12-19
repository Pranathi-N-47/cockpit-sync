#pragma once

#include <stddef.h>
#include <stdint.h>

namespace CydConfig {

static constexpr const char* FIRMWARE_VERSION = "0.3.0-phase5";

// CYD Display Orientation (ESP32-035 HW-951 ST7796 320x480 -> Landscape 480x320)
static constexpr uint16_t CYD_ROTATION          = 1;
static constexpr int16_t  SCREEN_WIDTH          = 480;
static constexpr int16_t  SCREEN_HEIGHT         = 320;
static constexpr size_t   LVGL_MAX_BUF_BYTES    = 19200; // 20 rows * 480 * 2B per DMA buffer
static constexpr uint8_t  PIN_BACKLIGHT         = 27;

// CYD P3 UART2 Wiring (3.3 V logic only)
// Main GPIO17 TX -> CYD P3 GPIO35 RX (input-only)
// Main GPIO16 RX <- CYD P3 GPIO22 TX
static constexpr int8_t   PIN_CLUSTER_UART_RX   = 35;
static constexpr int8_t   PIN_CLUSTER_UART_TX   = 22;
static constexpr uint32_t CLUSTER_UART_BAUD     = 115200;

static constexpr uint32_t DEBUG_SERIAL_BAUD     = 115200;

// Protocol Timing & Stale Thresholds
static constexpr uint32_t TELEMETRY_STALE_TIMEOUT_MS = 1000;
static constexpr uint32_t UART_LINK_LOST_TIMEOUT_MS  = 2000;
static constexpr uint32_t HEARTBEAT_TX_INTERVAL_MS   = 1000;
static constexpr uint32_t LVGL_TICK_MAX_SLEEP_MS     = 10;

} // namespace CydConfig
