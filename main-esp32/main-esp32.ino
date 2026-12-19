/*
 * CockpitSync — Main ESP32 Firmware
 * Board: ESP32 Dev Module | Core: Arduino-ESP32 4.0.0
 */

#include <Arduino.h>
#include <ctype.h>
#include <string.h>

#include "ClusterState.h"
#include "BLEManager.h"
#include "Config.h"
#include "Protocol.h"
#include "SensorHAL.h"
#include "UARTManager.h"

using namespace ClusterConfig;

namespace {

ClusterState g_clusterState;
SensorHAL g_sensorHal;
UARTManager g_uartManager(Serial2);
BLEManager g_bleManager;
NavigationData g_last_nav{};
CallData g_last_call{};

bool forwardCallAction(const char* action, const char*& detail) {
  const bool ok = g_bleManager.sendCallAction(action);
  detail = ok ? "forwarded_to_phone" : "ble_disconnected";
  return ok;
}

uint32_t g_lastLogMs = 0;
char g_cmdBuf[64];
size_t g_cmdLen = 0;

void printStatus() {
  char faults[160];
  ClusterState_formatFaultList(g_clusterState.fault_flags, faults,
                               sizeof(faults));
  Serial.printf("[CockpitSync ign=%s cyd=%s] SPD=%.1f km/h | BATT=%.1f V | "
                "FUEL=%.1f%% | RPM=%.0f | TEMP=%.1f C | FAULTS=[%s]\n",
                (g_clusterState.ignition == IgnitionState::ON) ? "ON" : "OFF",
                g_clusterState.cyd_connected ? "ON" : "WAIT",
                g_clusterState.speed_kmh, g_clusterState.battery_voltage,
                g_clusterState.fuel_percent, g_clusterState.rpm,
                g_clusterState.engine_temp_c, faults);
}

void handleSerialCmd(char *cmd) {
  while (*cmd && isspace(static_cast<unsigned char>(*cmd)))
    ++cmd;
  size_t len = strlen(cmd);
  while (len > 0 && isspace(static_cast<unsigned char>(cmd[len - 1])))
    cmd[--len] = '\0';
  if (len == 0)
    return;
  for (size_t i = 0; i < len; ++i)
    cmd[i] = static_cast<char>(tolower(static_cast<unsigned char>(cmd[i])));

  const uint32_t now_ms = millis();
  if (strcmp(cmd, "status") == 0) {
    printStatus();
    return;
  }

  if (strcmp(cmd, "ignition_on") == 0 || strcmp(cmd, "ignition_off") == 0) {
    const IgnitionCmdResult res =
        ClusterState_applyIgnitionCommand(g_clusterState, cmd, now_ms);
    g_uartManager.sendIgnitionState(g_clusterState, now_ms);
    g_uartManager.sendTelemetryNow(g_clusterState, now_ms);
    const bool ok = (res != IgnitionCmdResult::NACK_INVALID_CMD);
    Serial.printf("[%s] cmd=%s state=%s\n", ok ? "ACK" : "NACK", cmd,
                  (g_clusterState.ignition == IgnitionState::ON) ? "ON"
                                                                 : "OFF");
    return;
  }

  Serial.printf(
      "[NACK] unknown cmd '%s' (use ignition_on, ignition_off, status)\n", cmd);
}

void pollSerial() {
  while (Serial.available() > 0) {
    const int c = Serial.read();
    if (c < 0 || c == '\r')
      continue;
    if (c == '\n') {
      g_cmdBuf[g_cmdLen] = '\0';
      handleSerialCmd(g_cmdBuf);
      g_cmdLen = 0;
    } else if (g_cmdLen + 1 < sizeof(g_cmdBuf)) {
      g_cmdBuf[g_cmdLen++] = static_cast<char>(c);
    } else {
      while (Serial.available() > 0 && Serial.read() != '\n') {
      }
      g_cmdLen = 0;
    }
  }
}

} // namespace

void setup() {
  Serial.begin(DEBUG_SERIAL_BAUD);
  const uint32_t boot_ms = millis();

  ClusterState_init(g_clusterState, boot_ms);
  g_sensorHal.begin();
  g_sensorHal.sampleNow(g_clusterState, boot_ms);

  g_uartManager.begin(PIN_CLUSTER_UART_RX, PIN_CLUSTER_UART_TX,
                      CLUSTER_UART_BAUD);
  g_uartManager.setCallActionCallback(forwardCallAction);
  g_bleManager.begin(g_clusterState);
  g_uartManager.sendIgnitionState(g_clusterState, boot_ms);

  Serial.printf("CockpitSync Main ESP32 [%s] ready.\n", FIRMWARE_VERSION);
}

void loop() {
  const uint32_t now_ms = millis();
  pollSerial();
  g_sensorHal.update(g_clusterState, now_ms);
  g_bleManager.update(g_clusterState, now_ms);
  g_uartManager.update(g_clusterState, now_ms);
  if (memcmp(&g_last_nav, &g_clusterState.nav, sizeof(NavigationData)) != 0) {
    g_last_nav = g_clusterState.nav;
    g_uartManager.sendNavigationState(g_clusterState, now_ms);
  }
  if (memcmp(&g_last_call, &g_clusterState.call, sizeof(CallData)) != 0) {
    g_last_call = g_clusterState.call;
    g_uartManager.sendCallState(g_clusterState, now_ms);
  }
  g_bleManager.sendTelemetry(g_clusterState, now_ms);

  if ((now_ms - g_lastLogMs) >= DEBUG_LOG_INTERVAL_MS) {
    g_lastLogMs = now_ms;
    printStatus();
  }
}
