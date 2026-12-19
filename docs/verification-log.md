# Verification Log

## Phase 0 — Environment Freeze (2026-12-19)

| Item | Verified Value | Status |
|---|---|---|
| Host OS | Windows (PowerShell 5.1) | Verified |
| Arduino CLI | Bundled Arduino IDE `arduino-cli.exe` | Verified |
| ESP32 Core | `esp32:esp32` `4.0.0` | Verified |
| Main ESP32 Target | `esp32:esp32:esp32` (`ESP32 Dev Module`, `COM5`) | User-confirmed hardware wiring; host compile verified per phase |
| CYD ESP32 Target | `esp32:esp32:esp32` (`ESP32 Dev Module`, `COM13`, `ESP32-035 HW-951`) | User-confirmed hardware wiring; host compile verified per phase |
| LVGL Version | `lvgl` `9.6.1` | Verified in Arduino libraries |
| CYD Display/Touch Driver | `chipguy_ESP32-CYD-Resistive_display` `2.6.0` (ESP-IDF SPI master + XPT2046 shared bus, no `TFT_eSPI` dependency) | Verified in Arduino libraries |
| Android Toolchain | Android Studio JBR + Android SDK Platform 36/37 + Build-Tools `36.0.0` | Verified |
| Physical Hardware Status | Potentiometers (`33, 34, 35, 36, 32`) and UART (`Main 17/16 <-> CYD 35/22`) wired by user | User-tested connections; end-to-end target firmware verification pending manual flash |

### Hardware & Target Verification Notes

- Per project rules, target-device behavior (ADC noise floor, BLE link stability, Google Maps notification parsing on target phone, and Android `ROLE_DIALER`/`InCallService` call control) remains marked **Pending On-Device Verification** until flashed and exercised on `COM5`, `COM13`, and the test Android phone.

---

## Phases 1–3 — Main ESP32 Sensor Layer & Authoritative State (2026-12-19)

- **Target Compile (`arduino-cli compile --fqbn esp32:esp32:esp32` on Core `4.0.0`):**
  - Exit code: `0`
  - Flash usage: `304,433 / 1,310,720 bytes (23%)`
  - RAM usage: `23,528 / 327,680 bytes (7%)`
- **Host Boundary & State Unit Tests (`g++ -std=c++17 -Wall -Wextra -Werror` on `test_cluster_state.cpp`):**
  - Exit code: `0` (`ALL specs.md boundary and ignition state tests PASSED!`)
  - Verified all boundary points from `specs.md` (`Speed > 140.0`, `Battery < 9.6` / `> 14.7`, `Fuel <= 10.0`, `RPM > 7000.0`, `Temp > 105.0`), out-of-range ADC `SENSOR_FAULT` flagging, safe `ignition = OFF` default, harmless duplicate ignition commands, and NACK on invalid commands.
- **Target Device Status:** Pending manual flash to Main ESP32 (`COM5`).

