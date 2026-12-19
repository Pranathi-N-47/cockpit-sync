/*
 * CockpitSync — CYD Display ESP32 Firmware (Phase 5: LVGL 9.6.1 480x320 Dashboard)
 * Board: ESP32-035 HW-951 / ESP32 Dev Module (COM13) | Core: Arduino-ESP32 4.0.0
 */

#include <Arduino.h>

#include "Config.h"
#include "DisplayHAL.h"
#include "DisplayState.h"
#include "Protocol.h"
#include "UARTManager.h"

using namespace CydConfig;

namespace {

DisplayState g_displayState;
DisplayHAL   g_displayHal;
UARTManager  g_uartManager(Serial2);

} // namespace

void setup() {
  Serial.begin(DEBUG_SERIAL_BAUD);
  DisplayState_init(g_displayState);

  // Initialize ST7796 + XPT2046 + LVGL 9 first (backlight immediately set to 0% standby),
  // then start UART2 on P3 (RX=GPIO35, TX=GPIO22).
  g_displayHal.attachUart(g_uartManager);
  g_displayHal.begin();
  g_uartManager.begin(PIN_CLUSTER_UART_RX, PIN_CLUSTER_UART_TX, CLUSTER_UART_BAUD);

  Serial.printf("CockpitSync CYD [%s] ready (LVGL 480x320 standby).\n", FIRMWARE_VERSION);
}

void loop() {
  const uint32_t now_ms = millis();

  g_uartManager.update(g_displayState, now_ms);
  g_displayHal.update(g_displayState);

  delay(LVGL_TICK_MAX_SLEEP_MS);
}
