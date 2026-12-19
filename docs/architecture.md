# Visteon Connected Cockpit — System Architecture

## 1. Authoritative Component Topology

```text
Five 10 kΩ Potentiometers (3.3 V only)
        |
        v
Main ESP32 (ESP32 Dev Module — COM5)
  - ADC1 sampling, multisampling, EMA filtering
  - Authoritative engineering conversions & warning thresholds
  - Authoritative ignition, navigation, and call state machine
  - BLE Peripheral ("CockpitSync")
        |
        | UART2 (115200 8N1, newline-delimited JSON)
        v
CYD ESP32-035 HW-951 (ESP32 Dev Module — COM13)
  - ST7796 320x480 TFT (Landscape 480x320, rotation 1)
  - XPT2046 shared-SPI resistive touch
  - LVGL 9.6.1 dashboard, top-bar tabs, navigation, diagnostics
  - Phone-style incoming-call notification banner (Accept / Decline)
  - Standby mode: backlight GPIO27 OFF (0%) while ignition is OFF
        ^
        | (via Main ESP32 BLE bridge)
Android Companion App ("CockpitSync", Kotlin + Jetpack Compose)
  - Live 5-signal telemetry & authoritative warnings via shared ClusterUiState
  - Simulated ignition TURN ON / TURN OFF with ACK/NACK tracking
  - Google Maps NotificationListenerService parser
  - Telecom ROLE_DIALER / InCallService call state & Accept/Decline handling
```

## 2. State Ownership Rules

1. **Single Source of Truth:** The Main ESP32 owns all telemetry conversions, warning flags (`SPEED_HIGH`, `BATTERY_LOW`, `BATTERY_HIGH`, `FUEL_LOW`, `RPM_HIGH`, `ENGINE_TEMP_HIGH`), sequence counters, and ignition state (`OFF` / `ON`).
2. **No Conflicting Recalculation:** Neither the CYD nor the Android UI independently recalculates conflicting warning states; both render the authoritative values and fault flags transmitted by the Main ESP32.
3. **Simulated Ignition Gate:** On boot or reset, the Main ESP32 initializes `ignition` to `OFF`. The CYD keeps its backlight (`GPIO27`) completely off (`0%`) until a validated `ignition_on` state is received from the Main ESP32.
4. **Honest Availability & Stale Handling:**
   - Missing UART or BLE updates trigger an explicit `STALE DATA` state rather than displaying frozen numbers as live.
   - Missing notification access or unrecognized Maps format produces `NAVIGATION DATA UNAVAILABLE`.
   - Missing Android `ROLE_DIALER` / `InCallService` capability produces `PHONE CONTROL UNAVAILABLE`.
   - No call audio is routed through the instrument cluster.

## 3. Prototype Safety Notice

All five analog channels are 3.3 V potentiometer simulations. Never connect automotive 12 V / CAN / sensor wiring directly to any ESP32 pin.
