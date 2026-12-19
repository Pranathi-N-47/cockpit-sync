# CockpitSync Automotive Instrument Cluster — Developer Handoff

## 1. Purpose and scope

This project is a prototype automotive instrument cluster built from two ESP32 boards and an Android companion application. The system demonstrates a phone-connected dashboard with simulated vehicle telemetry, a dedicated display/touch UI, BLE communication to Android, and UART communication between the main controller and the display controller.

The five vehicle signals are currently simulated with potentiometers:

- Fuel level
- Battery level
- Speedometer
- RPM
- Engine temperature

This is a prototype/simulation. The potentiometers must not be replaced with direct vehicle wiring without a separate automotive electrical design, signal conditioning, protection, isolation, and safety review.

## 2. Goals

1. Read five analog sensor simulations on the main ESP32.
2. Connect the main ESP32 to Android over BLE.
3. Forward validated telemetry and UI commands between the main ESP32 and the display ESP32 over UART.
4. Render a responsive LVGL cluster dashboard on the CYD display.
5. Support touch navigation, notifications, and incoming-call information.
6. Reuse suitable ideas from the YatraMate Android application while separating automotive-cluster concerns from travel-app concerns.
7. Keep the design modular enough to migrate from Arduino to ESP-IDF later if production requirements demand it.

## 3. System architecture

```text
                   BLE
Android app  <---------------->  Main ESP32
Kotlin/Compose                    |  ADC1 potentiometers
                                  |  telemetry/state validation
                                  |  UART2
                                  v
                         CYD ESP32-035 HW-951
                         LVGL dashboard + touch
                         ST7796 / XPT2046
```

### Main ESP32 responsibilities

- Read the five potentiometers using ADC1.
- Convert raw readings to normalized values and display units.
- Apply filtering, range checks, freshness timestamps, and fault flags.
- Act as the BLE server/peripheral for Android.
- Maintain the authoritative cluster state.
- Send display state to the CYD over UART.
- Receive touch/UI events or acknowledgements from the CYD.
- Provide USB serial diagnostics through UART0 where available.

### CYD responsibilities

- Drive the ST7796 320×480 display.
- Read XPT2046 resistive touch input.
- Run LVGL screens, widgets, navigation, and rendering.
- Receive display state from the main ESP32 over UART.
- Send user actions and acknowledgements over UART.
- Do not connect to Android over BLE in the initial architecture.

### Android responsibilities

- Connect to the main ESP32 BLE server.
- Subscribe to telemetry/status notifications.
- Send configuration, navigation, and acknowledgement commands.
- Display phone-side status as appropriate.
- Provide navigation notifications and incoming-call information.
- Request and handle Android permissions for Bluetooth, notifications, contacts/call state as required by the target Android version.

Actual call control depends on Android APIs, permissions, device policy, and testing. No call audio is routed through the cluster.

## 4. Hardware

### Main ESP32

The exact DevKit/module variant is not yet verified. The design assumes an original ESP32-WROOM-class board with the listed GPIOs physically exposed. Confirm the silkscreen and continuity/pinout before wiring.

### CYD display board

Known board: **ESP32-035 HW-951**.

Known/display-detect details:

| Feature | Known detail |
|---|---|
| MCU | Original ESP32 on ESP32-035 |
| Display | ST7796, 320×480 |
| Touch | XPT2046 resistive touch |
| Backlight | GPIO27 |
| Display read | GPIO12 |
| RGB LED | GPIO4, GPIO17, GPIO16 |
| SD card | Present/detected; FAT filesystem status was not available |
| Other board features | Battery support, light sensor, amplifier reported |

### Potentiometers

Use one approximately 10 kΩ potentiometer per simulated signal.

For every potentiometer:

```text
outer terminal 1 -> main ESP32 3.3V
middle wiper     -> assigned ADC GPIO
outer terminal 2 -> main ESP32 GND
```

The two outer terminals may be swapped if the desired direction is reversed. Power from 3.3 V only; never allow an ADC input to exceed the ESP32 voltage range.

## 5. Current pin allocation and wiring

### Main ESP32 sensors — selected baseline

Only ADC1 pins are used to avoid the ESP32 ADC2/Wi-Fi interaction.

| Signal | Main ESP32 GPIO | ADC channel | Electrical connection |
|---|---:|---:|---|
| Fuel level | GPIO32 | ADC1_CH4 | Potentiometer wiper |
| Battery level | GPIO33 | ADC1_CH5 | Potentiometer wiper |
| Speedometer | GPIO34 | ADC1_CH6 | Potentiometer wiper |
| RPM | GPIO35 | ADC1_CH7 | Potentiometer wiper |
| Engine temperature | GPIO36 | ADC1_CH0 | Potentiometer wiper |

GPIO34–36 are input-only, which is suitable for analog inputs. GPIO32–36 must be confirmed on the exact main DevKit; this table is a project baseline, not a substitute for board verification.

### UART — currently selected plan

Use a hardware UART peripheral on each board, 115200 baud, 8 data bits, no parity, 1 stop bit, newline-delimited frames.

| Main ESP32 | CYD P3 |
|---|---|
| GPIO16 — UART2 RX | GPIO22 — TX |
| GPIO17 — UART2 TX | GPIO35 — RX |
| GND | GND |

Cross-connect signals: transmitter to receiver, receiver to transmitter, and common ground. Do not connect 5 V or VIN for UART testing. Keep board power arrangements controlled and independently powered during initial testing unless the power design has been reviewed.

**Serious verification warning:** GPIO16/17 are commonly UART2 pins on an ESP32, but the main board photo/labels did not conclusively establish that both are exposed and electrically available on this exact board. Verify the main board silkscreen, module routing, and continuity before wiring.

The main board's GPIO35 is assigned to RPM. The CYD's GPIO35 is a different chip and is assigned to UART RX; this is not a cross-board GPIO conflict.

### CYD connector cautions

The user-provided CYD P3 pinout is:

```text
P3: GND, GPIO35, GPIO22, GPIO21
```

Use GPIO35 as RX and GPIO22 as TX according to that provided pinout. GPIO35 is input-only, so it is appropriate for RX. Avoid GPIO21 because it is associated with TFT/backlight functionality in the documented board context. GPIO27 is also the documented backlight pin and must not be repurposed for UART while the display is in use.

P1 UART0 is shared with the CH340/USB serial path and can interfere with USB upload/debug. Do not use P1 as the default cluster UART without verifying the exact HW-951 connector routing. CN1 exposes GND/GPIO22/GPIO27/3V3, but GPIO27 is reserved by the backlight in this design.

The CYD connector labels and routing are based on the user-provided pinout; they remain subject to schematic or continuity verification. Do not assume an unverified connector is directly routed to the expected ESP32 UART pins.

### Superseded UART proposals

Earlier discussion mentioned main GPIO25/26 and CYD P1/GPIO1/3. Those are not the current selected plan. They are retained here only as historical context and must not be mixed with the GPIO16/17 and P3 GPIO22/35 wiring unless the team explicitly revises the design.

## 6. Communication protocols

### UART framing

Use one complete JSON object per line, terminated by `\\n`. No binary framing is required initially.

Example main-to-CYD telemetry:

```json
{"type":"telemetry","seq":42,"fuel":73,"battery":91,"speed_kmh":58,"rpm":2450,"engine_temp_c":87,"faults":[]}
```

Example CYD-to-main UI event:

```json
{"type":"ui_event","seq":19,"event":"screen_select","screen":"navigation"}
```

Recommended message fields:

- `type`: message category.
- `seq`: monotonically increasing sequence number.
- `timestamp_ms`: sender uptime or synchronized timestamp.
- `payload`: optional nested data for larger message families.
- `faults`: optional machine-readable fault list.

Required handling:

- Reject malformed JSON without crashing.
- Bound maximum frame length.
- Detect missing newline/partial frames with a receive buffer.
- Ignore stale sequence numbers where appropriate.
- Send explicit ACK/NACK for commands.
- Rate-limit display updates; sensor sampling may be faster than rendering.

### BLE

The main ESP32 is the BLE server/peripheral; Android is the client/central. A Nordic UART Service-style custom service is a reasonable starting point:

- RX characteristic: Android writes commands to the ESP32.
- TX characteristic: ESP32 notifies Android with telemetry/events.

Use project-owned UUIDs or validated NUS UUIDs consistently. Validate the BLE API examples against the exact Arduino-ESP32 core 4.0.0 and selected BLE library before implementation; do not assume older examples compile unchanged.

BLE payloads may also be JSON line-framed, but BLE characteristic writes/notifications are packetized, so implement fragmentation/reassembly or keep individual payloads below the negotiated safe size.

## 7. Firmware and software stack

Current framework: Arduino.

Current target:

- Arduino-ESP32 core 4.0.0.
- Main ESP32: Arduino BLE library/NimBLE-compatible approach, ADC, UART, state management.
- CYD: Arduino + LVGL + a CYD/HW-951-specific display/touch library or verified driver setup.
- Android: Kotlin + Jetpack Compose, Android BLE APIs, notification/call-state integration.

Create a small hardware-abstraction layer even within Arduino:

- `SensorHAL`
- `UARTManager`
- `BLEManager`
- `ClusterState`
- `DisplayHAL`
- `Protocol`

Arduino is appropriate for initial bring-up. ESP-IDF can be considered later for more explicit FreeRTOS tasking, production BLE control, power management, and driver configuration.

## 8. Display/UI requirements

The LVGL UI should include:

- Main dashboard with speed, RPM, fuel, battery, and engine temperature.
- Clear units and readable typography at 320×480.
- Warning/fault indication with color plus text/icon; do not rely on color alone.
- Navigation/notification screen.
- Incoming-call screen showing caller information where Android provides it.
- Touch targets large enough for the resistive XPT2046 panel.
- Connection status for main ESP32 and Android.
- Stale-data indication when telemetry stops.
- Optional settings/diagnostics screen for UART, BLE, ADC raw values, and firmware versions.

Avoid blocking delays in the LVGL loop. Use a periodic update task/timer and feed LVGL from one controlled context according to the selected LVGL porting model.

## 9. Android/YatraMate reuse

Inspect YatraMate for reusable patterns, not as an assumed drop-in cluster implementation. Potentially reusable areas include:

- Kotlin/Compose navigation structure.
- View-model/state-flow patterns.
- Notification presentation.
- BLE connection lifecycle abstractions, if present and compatible.
- Permission request flows.
- Call-state or contact display logic, subject to Android permissions and policy.

Refactor reused code behind cluster-specific interfaces. Remove travel-domain assumptions, avoid coupling the cluster UI to YatraMate screens, and test BLE behavior on the target Android versions and phone models.

## 10. Recommended repository structure

```text
cockpitsync/
├─ README.md
├─ docs/
│  ├─ architecture.md
│  ├─ pinout-and-wiring.md
│  ├─ uart-protocol.md
│  ├─ ble-protocol.md
│  └─ verification-log.md
├─ firmware/
│  ├─ main-esp32/
│  │  ├─ src/
│  │  ├─ include/
│  │  └─ platformio.ini or *.ino
│  └─ cyd-display/
│     ├─ src/
│     ├─ include/
│     └─ platformio.ini or *.ino
├─ android/
│  ├─ app/
│  └─ README.md
├─ protocol/
│  ├─ schemas/
│  └─ examples/
├─ test/
│  ├─ protocol/
│  ├─ desktop-sim/
│  └─ hardware-checklists/
└─ tools/
   ├─ uart-monitor/
   └─ calibration/
```

## 11. Step-by-step implementation workflow

1. Record exact board identities, silkscreen labels, revision, and photos.
2. Verify main GPIO32–36 and GPIO16/17 availability with the board documentation and continuity checks.
3. Verify the CYD P3 physical order and connector routing; document the result.
4. Bring up the main ESP32 over USB using UART0 only for diagnostics.
5. Read one potentiometer, print raw ADC and normalized values, and confirm 0–3.3 V behavior.
6. Add the remaining four potentiometers and verify each channel independently.
7. Run a UART loopback on each board before connecting boards together.
8. Connect CYD P3 GPIO22/35 and GND only; test bidirectional text/ACK frames at 115200.
9. Initialize the CYD display without UART, then validate ST7796 rendering and XPT2046 touch.
10. Add LVGL static dashboard widgets.
11. Add UART telemetry ingestion and update the dashboard from validated state.
12. Add UI events and ACK/NACK handling.
13. Add main ESP32 BLE advertising, service, characteristics, and Android connection.
14. Add Android telemetry subscription and command writes.
15. Integrate notifications and incoming-call information with permissions and lifecycle handling.
16. Add fault injection, stale-data behavior, reconnect behavior, and version reporting.
17. Freeze and publish the verified pinout and protocol documents.

## 12. Testing and debugging

### Hardware checks

- Confirm common ground before interpreting UART failures.
- Use 3.3 V logic only.
- Never connect 5 V to an ESP32 GPIO or ADC input.
- Confirm potentiometer wipers cannot exceed 3.3 V.
- Check for shorts around CYD backlight, RGB LED, SPI, and touch pins.
- Keep USB connected only as intended; UART0/P1 conflicts can create misleading symptoms.

### Firmware checks

- Log raw ADC, filtered ADC, normalized value, and fault state.
- Test each sensor at minimum, midpoint, and maximum.
- Test open wiper/disconnected sensor behavior if practical.
- Test malformed JSON, overlong frames, missing newline, duplicate sequence, and stale messages.
- Test UART reconnect/reset ordering.
- Test BLE disconnect, reconnect, permission denial, and phone sleep behavior.
- Ensure LVGL remains responsive while BLE/UART traffic is active.

### Acceptance criteria

- All five controls produce stable, monotonic simulated readings.
- Main ESP32 and CYD exchange telemetry and ACKs bidirectionally.
- Dashboard updates without visible blocking or corruption.
- Touch navigation works across all screens.
- Android connects, receives state, and can issue supported commands.
- Loss of BLE or UART produces an explicit visible fault/state.
- No unverified pin assignment remains in the final wiring guide.

## 13. Risks and open questions

1. **Exact main ESP32 model and exposed GPIOs:** not verified. Confirm GPIO16/17 and GPIO32–36 on the physical board.
2. **CYD connector routing:** P3 labels are user-provided and must be verified against the exact HW-951 revision or continuity-tested.
3. **CYD GPIO conflicts:** GPIO27 is backlight; GPIO21 and other display/peripheral pins must not be repurposed casually.
4. **P1/UART0:** connector routing and CH340 interaction are not electrically verified; avoid as default.
5. **BLE library/core compatibility:** validate all examples against Arduino-ESP32 core 4.0.0.
6. **LVGL driver configuration:** exact HW-951 panel initialization, rotation, touch calibration, and backlight control require hardware testing.
7. **Android call features:** caller information and call control require current Android permissions/APIs and device testing. Audio is out of scope.
8. **Automotive deployment:** this prototype has no automotive-grade EMC, transient, reverse-polarity, overvoltage, thermal, functional-safety, or enclosure design.
9. **Scaling:** JSON is appropriate for a prototype but may need a compact binary protocol, version negotiation, CRC, and stronger fault handling later.

## 14. Non-negotiable cautions

- Treat the pin tables as a controlled project baseline, not as electrically verified truth.
- Do not wire the main ESP32 until its physical GPIO16/17 and ADC1 labels are confirmed.
- Do not assume CYD P1 maps to GPIO1/GPIO3 or that any connector routing is correct without verification.
- Do not use CYD GPIO27 for UART while it is the display backlight.
- Keep the main GPIO35 RPM assignment conceptually separate from the CYD GPIO35 UART RX assignment; they are on different chips.
- Keep USB/UART0 debugging separate from the cluster UART during bring-up.
- Do not connect vehicle electrical signals directly to these prototype inputs.

## 15. Definition of done for the first prototype

The first prototype is complete when the verified wiring is documented, all five potentiometers drive the main ESP32 state, the main ESP32 and CYD exchange line-framed JSON over the selected UART, the CYD renders a touch-enabled LVGL cluster, and an Android Compose app connects over BLE to observe telemetry and exercise supported notification/call-information flows.

