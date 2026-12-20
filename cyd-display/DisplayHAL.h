#pragma once

#include "Config.h"
#include "DisplayState.h"
#include "PanelDriver.h"

class UARTManager;

class DisplayHAL {
public:
  DisplayHAL();

  void attachUart(UARTManager& uart) { uart_ = &uart; }
  void selectScreen(ClusterScreen screen);
  void sendCallAction(const char* action);

  // Initializes ST7796 + XPT2046 + LVGL 9 in 480x320 landscape with backlight OFF (standby)
  void begin();

  // Non-blocking incremental UI update + LVGL timer pump
  void update(DisplayState& state);

private:
  void buildDashboardUi();
  void buildNavigationUi();
  void buildDiagnosticsUi();
  void buildCallOverlay();
  void applyIgnitionGate(DisplayState& state);
  void syncStatusHeader(const DisplayState& state, bool force);
  void syncTelemetryWidgets(const DisplayState& state, bool force);
  void syncNavigation(const DisplayState& state);
  void syncDiagnostics(const DisplayState& state);
  void syncCall(const DisplayState& state);
  void syncScreen(const DisplayState& state);

  bool        initialized_;
  bool        backlight_on_;
  UARTManager* uart_;
  DisplayState* state_;
  PanelDriver panel_;

  // Cached values to update only changed LVGL objects (prevents flicker)
  int32_t              cached_speed_tenth_;
  int32_t              cached_rpm_;
  int32_t              cached_fuel_tenth_;
  int32_t              cached_batt_tenth_;
  int32_t              cached_temp_tenth_;
  uint32_t             cached_faults_;
  bool                 cached_stale_;
  bool                 cached_has_tel_;
  bool                 cached_ble_;
  UartConnectionStatus cached_uart_status_;
  uint32_t call_start_ms_;
  char last_call_state_[16];
};
