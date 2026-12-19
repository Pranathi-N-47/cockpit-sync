# Hardware Checklist — Phases 1–3 (Main ESP32 Potentiometers & Warning Boundaries)

> **Safety Notice:** Power potentiometers strictly from Main ESP32 `3.3V` and `GND`. Never connect >3.3 V or real automotive signals.

## 1. Flashing & Serial Monitor Setup

1. Open [main-esp32.ino](file:///c:/Users/prana/Desktop/Visteon_Project/firmware/main-esp32/main-esp32.ino) in Arduino IDE.
2. Select **Board:** `ESP32 Dev Module` and **Port:** `COM5`.
3. Upload the sketch, then open **Serial Monitor** at **`115200` baud**, line ending **`Newline`** (or `Both NL & CR`).

## 2. USB Serial Bench Commands

Type any of these commands into the Serial Monitor input box and press **Enter**:

- `help` — Lists all available commands.
- `raw` — Prints raw 12-bit ADC (`0–4095`) and EMA-filtered ADC for `GPIO33, 34, 35, 36, 32`.
- `status` — Prints an immediate snapshot of engineering values, ignition state, and active fault codes.
- `ignition_on` — Transitions simulated ignition to `ON` (`[ACK] cmd=ignition_on result=accepted state=ON`). Sending again returns `already_on`.
- `ignition_off` — Transitions simulated ignition to `OFF` (`[ACK] cmd=ignition_off result=accepted state=OFF`). Sending again returns `already_off`.
- `stream off` / `stream on` — Pauses or resumes the automatic 2 Hz diagnostic log.

## 3. Channel Isolation & Endpoint Checks

| Signal | GPIO | Min Check (`~0`) | Mid Check (`~2048`) | Max Check (`~4095`) | Pass? |
|---|---:|---|---|---|---|
| Fuel | `GPIO33` | `0.0%` (`FUEL_LOW`) | `~50.0%` | `100.0%` | [ ] |
| Battery | `GPIO34` | `0.0 V` (`BATTERY_LOW`) | `~9.0 V` (`BATTERY_LOW`) / `~12.0 V` (OK) | `18.0 V` (`BATTERY_HIGH`) | [ ] |
| Speed | `GPIO35` | `0.0 km/h` | `~100.0 km/h` | `200.0 km/h` (`SPEED_HIGH`) | [ ] |
| RPM | `GPIO36` | `0 RPM` | `~4000 RPM` | `8000 RPM` (`RPM_HIGH`) | [ ] |
| Engine Temp | `GPIO32` | `0.0 C` | `~65.0 C` | `130.0 C` (`ENGINE_TEMP_HIGH`) | [ ] |

## 4. Required `specs.md` Boundary Tests

| Signal | Normal / Boundary (No Warning) | Warning Threshold Active | Expected Fault Code | Pass? |
|---|---|---|---|---|
| Speed | `100.0 km/h`, `140.0 km/h` | `140.1+ km/h` (`141.0`, `200.0`) | `SPEED_HIGH` | [ ] |
| Battery (Low) | `9.6 V`, `12.0 V` | `9.5 V`, `0.0 V` | `BATTERY_LOW` | [ ] |
| Battery (High) | `14.7 V` | `14.8 V`, `18.0 V` | `BATTERY_HIGH` | [ ] |
| Fuel | `10.1%`, `50.0%`, `100.0%` | `10.0%`, `0.0%` | `FUEL_LOW` | [ ] |
| RPM | `3000`, `7000` | `7001+`, `8000` | `RPM_HIGH` | [ ] |
| Engine Temp | `90.0 C`, `105.0 C` | `105.1+ C` (`106.0`, `130.0`) | `ENGINE_TEMP_HIGH` | [ ] |
