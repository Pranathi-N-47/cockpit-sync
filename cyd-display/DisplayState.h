#pragma once

#include <stdint.h>
#include <string.h>
#include "Protocol.h"

enum class UartConnectionStatus : uint8_t {
  WAITING_FOR_DATA = 0,
  CONNECTED        = 1,
  STALE_DATA       = 2,
  DISCONNECTED     = 3
};

// CYD display-side mirror of authoritative Main ESP32 state (never recalculates conflicting warnings)
struct DisplayState {
  bool          ignition_on;
  bool          ble_connected;
  ClusterScreen active_screen;

  // Authoritative telemetry from Main ESP32
  float    fuel_percent;
  float    battery_voltage;
  float    speed_kmh;
  float    rpm;
  float    engine_temp_c;
  uint16_t raw_adc[SENSOR_CHANNEL_COUNT];
  uint32_t fault_flags;

  // Connected features
  NavigationData nav;
  CallData       call;

  // Link & freshness status
  UartConnectionStatus uart_status;
  bool                 has_received_telemetry;
  bool                 telemetry_stale;
  uint32_t             last_telemetry_rx_ms;
  uint32_t             last_any_rx_ms;
  uint32_t             last_main_seq;
  uint32_t             last_main_ts;

  // Last ACK/NACK feedback from Main ESP32
  bool     has_last_ack;
  bool     last_ack_ok;
  char     last_ack_cmd[32];
  char     last_ack_detail[48];

  // Dirty flags for flicker-free incremental LVGL object updates (Phase 5+)
  bool dirty_ignition;
  bool dirty_telemetry;
  bool dirty_status;
  bool dirty_nav;
  bool dirty_call;
};

inline void DisplayState_init(DisplayState& ds) {
  memset(&ds, 0, sizeof(DisplayState));
  ds.ignition_on    = false; // Backlight OFF in standby until ignition_on arrives
  ds.ble_connected  = false;
  ds.active_screen  = ClusterScreen::DASHBOARD;
  ds.uart_status    = UartConnectionStatus::WAITING_FOR_DATA;

  ds.nav.available  = false;
  ds.nav.active     = false;
  strcpy(ds.nav.direction, "NONE");

  strcpy(ds.call.state, "NONE");
  ds.call.control_available = false;

  ds.dirty_ignition  = true;
  ds.dirty_telemetry = true;
  ds.dirty_status    = true;
  ds.dirty_nav       = true;
  ds.dirty_call      = true;
}

inline const char* DisplayState_uartStatusText(UartConnectionStatus st) {
  switch (st) {
    case UartConnectionStatus::WAITING_FOR_DATA: return "WAITING FOR DATA";
    case UartConnectionStatus::CONNECTED:        return "CONNECTED";
    case UartConnectionStatus::STALE_DATA:       return "STALE DATA";
    case UartConnectionStatus::DISCONNECTED:     return "UART DISCONNECTED";
    default:                                     return "WAITING FOR DATA";
  }
}
