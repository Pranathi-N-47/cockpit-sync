/*
 * Visteon Connected Cockpit — Main ESP32 Firmware (Phases 1–3: Sensors & Authoritative State)
 *
 * Target Board: ESP32 Dev Module (esp32:esp32:esp32) on COM5
 * Core:         Arduino-ESP32 4.0.0
 *
 * Safety Notice:
 *   Prototype potentiometer simulation only (3.3 V logic/inputs).
 *   Never connect vehicle electrical signals or >3.3 V to any ESP32 pin.
 *
 * USB Serial Monitor (115200 baud, newline-terminated) Bench Commands:
 *   help          - Print available bench commands
 *   status        - Print immediate telemetry & warning snapshot
 *   raw           - Print raw + filtered 12-bit ADC values per GPIO
 *   ignition_on   - Simulate ignition TURN ON  (returns ACK)
 *   ignition_off  - Simulate ignition TURN OFF (returns ACK)
 *   stream on     - Enable periodic 2 Hz diagnostic output (default: ON)
 *   stream off    - Pause periodic diagnostic output
 */

#include <Arduino.h>
#include <ctype.h>
#include <string.h>

#include "ClusterState.h"
#include "Config.h"
#include "SensorHAL.h"

using namespace ClusterConfig;

namespace {

ClusterState g_clusterState;
SensorHAL    g_sensorHal;

bool     g_streamDiagnostics = true;
uint32_t g_lastDebugLogMs    = 0;

static constexpr size_t SERIAL_CMD_BUF_LEN = 96;
char   g_serialCmdBuf[SERIAL_CMD_BUF_LEN];
size_t g_serialCmdLen = 0;

void printBanner() {
  Serial.println();
  Serial.println(F("============================================================"));
  Serial.printf(" Visteon Connected Cockpit - Main ESP32 [%s]\n", FIRMWARE_VERSION);
  Serial.println(F(" Pins: FUEL=33 | BATT=34 | SPEED=35 | RPM=36 | TEMP=32"));
  Serial.println(F(" Ignition Default: OFF | Type 'help' + Enter for commands"));
  Serial.println(F("============================================================"));
}

void printHelp() {
  Serial.println(F("--- Main ESP32 Bench Commands (115200 baud, Newline) ---"));
  Serial.println(F("  help          : Show this command list"));
  Serial.println(F("  status        : Print current engineering telemetry & faults"));
  Serial.println(F("  raw           : Print raw & filtered 12-bit ADC per channel"));
  Serial.println(F("  ignition_on   : Set simulated ignition ON  (idempotent ACK)"));
  Serial.println(F("  ignition_off  : Set simulated ignition OFF (idempotent ACK)"));
  Serial.println(F("  stream on     : Resume 2 Hz USB diagnostic log"));
  Serial.println(F("  stream off    : Pause 2 Hz USB diagnostic log"));
}

void printStatusSnapshot() {
  char faults[160];
  ClusterState_formatFaultList(g_clusterState.fault_flags, faults, sizeof(faults));

  Serial.printf(
      "[STATE seq=%lu t=%lums ign=%s] "
      "SPEED=%.1f km/h%s | BATT=%.1f V%s | FUEL=%.1f%%%s | RPM=%.0f%s | TEMP=%.1f C%s | FAULTS=[%s]\n",
      static_cast<unsigned long>(g_clusterState.sequence),
      static_cast<unsigned long>(g_clusterState.timestamp_ms),
      (g_clusterState.ignition == IgnitionState::ON) ? "ON" : "OFF",
      g_clusterState.speed_kmh,
      g_clusterState.warn_speed_high ? "(!)" : "",
      g_clusterState.battery_voltage,
      (g_clusterState.warn_battery_low || g_clusterState.warn_battery_high) ? "(!)" : "",
      g_clusterState.fuel_percent,
      g_clusterState.warn_fuel_low ? "(!)" : "",
      g_clusterState.rpm,
      g_clusterState.warn_rpm_high ? "(!)" : "",
      g_clusterState.engine_temp_c,
      g_clusterState.warn_engine_temp_high ? "(!)" : "",
      faults);
}

void printRawAdcSnapshot() {
  Serial.printf("[ADC seq=%lu] ", static_cast<unsigned long>(g_clusterState.sequence));
  for (uint8_t ch = 0; ch < SENSOR_CHANNEL_COUNT; ++ch) {
    Serial.printf(
        "%s(GPIO%u)=%u(filt:%.1f)%s",
        SensorHAL::nameForChannel(ch),
        SensorHAL::pinForChannel(ch),
        g_clusterState.raw_adc[ch],
        g_clusterState.filtered_adc[ch],
        (ch + 1 < SENSOR_CHANNEL_COUNT) ? " | " : "\n");
  }
}

void handleSerialCommand(char* line) {
  // Trim leading whitespace
  while (*line != '\0' && isspace(static_cast<unsigned char>(*line))) {
    ++line;
  }
  // Trim trailing whitespace
  size_t len = strlen(line);
  while (len > 0 && isspace(static_cast<unsigned char>(line[len - 1]))) {
    line[--len] = '\0';
  }
  if (len == 0) {
    return;
  }

  // Normalize command to lowercase for bench ergonomics
  for (size_t i = 0; i < len; ++i) {
    line[i] = static_cast<char>(tolower(static_cast<unsigned char>(line[i])));
  }

  const uint32_t now_ms = millis();

  if (strcmp(line, "help") == 0 || strcmp(line, "?") == 0) {
    printHelp();
    return;
  }

  if (strcmp(line, "status") == 0) {
    printStatusSnapshot();
    return;
  }

  if (strcmp(line, "raw") == 0) {
    printRawAdcSnapshot();
    return;
  }

  if (strcmp(line, "stream on") == 0) {
    g_streamDiagnostics = true;
    Serial.println(F("[DIAG] Periodic 2 Hz USB Serial diagnostic stream: ENABLED"));
    return;
  }

  if (strcmp(line, "stream off") == 0) {
    g_streamDiagnostics = false;
    Serial.println(F("[DIAG] Periodic 2 Hz USB Serial diagnostic stream: PAUSED (type 'status' or 'stream on')"));
    return;
  }

  if (strcmp(line, "ignition_on") == 0 || strcmp(line, "ignition_off") == 0) {
    const IgnitionCmdResult res = ClusterState_applyIgnitionCommand(g_clusterState, line, now_ms);
    switch (res) {
      case IgnitionCmdResult::ACK_TURNED_ON:
        Serial.println(F("[ACK] cmd=ignition_on result=accepted state=ON"));
        break;
      case IgnitionCmdResult::ACK_ALREADY_ON:
        Serial.println(F("[ACK] cmd=ignition_on result=already_on state=ON"));
        break;
      case IgnitionCmdResult::ACK_TURNED_OFF:
        Serial.println(F("[ACK] cmd=ignition_off result=accepted state=OFF"));
        break;
      case IgnitionCmdResult::ACK_ALREADY_OFF:
        Serial.println(F("[ACK] cmd=ignition_off result=already_off state=OFF"));
        break;
      default:
        Serial.println(F("[NACK] cmd=ignition result=invalid_command"));
        break;
    }
    return;
  }

  Serial.printf("[NACK] Unknown bench command '%s' (state unchanged). Type 'help'.\n", line);
}

void pollDebugSerial() {
  while (Serial.available() > 0) {
    const int c = Serial.read();
    if (c < 0) {
      break;
    }
    if (c == '\r') {
      continue;
    }
    if (c == '\n') {
      g_serialCmdBuf[g_serialCmdLen] = '\0';
      handleSerialCommand(g_serialCmdBuf);
      g_serialCmdLen = 0;
      continue;
    }
    if (g_serialCmdLen + 1 < SERIAL_CMD_BUF_LEN) {
      g_serialCmdBuf[g_serialCmdLen++] = static_cast<char>(c);
    } else {
      // Bound maximum frame length; discard overflowed line safely without crashing
      while (Serial.available() > 0 && Serial.read() != '\n') {
      }
      g_serialCmdLen = 0;
      Serial.println(F("[NACK] Serial command exceeded max length; rejected."));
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

  printBanner();
  printRawAdcSnapshot();
  printStatusSnapshot();
}

void loop() {
  const uint32_t now_ms = millis();

  // 1. Non-blocking USB Serial command handler
  pollDebugSerial();

  // 2. Non-blocking 25 Hz ADC1 sampling, filtering, conversion & warning evaluation
  g_sensorHal.update(g_clusterState, now_ms);

  // 3. Rate-limited 2 Hz USB Serial diagnostic stream
  if (g_streamDiagnostics && (now_ms - g_lastDebugLogMs) >= DEBUG_LOG_INTERVAL_MS) {
    g_lastDebugLogMs = now_ms;
    printStatusSnapshot();
  }
}
