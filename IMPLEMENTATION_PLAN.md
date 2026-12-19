# CockpitSync Instrument Cluster Implementation Plan

## 1. Project objective

Build the first working prototype of the CockpitSync automotive instrument cluster using:

- One main ESP32 controller.
- One CYD ESP32-035 HW-951 display controller.
- Five 10 kΩ potentiometers as simulated vehicle signals.
- A CYD display dashboard using LVGL.
- UART communication between the two ESP32 boards.
- BLE communication between the main ESP32 and the Android application.

The first implementation target is a reliable local cluster: all five potentiometers are read by the main ESP32, validated and converted into display values, transmitted over UART, and rendered on the CYD without flicker or blocking delays.

This remains a prototype. Do not connect vehicle electrical signals directly to the ESP32 inputs.

## 2. Confirmed baseline architecture

```text
Five potentiometers
        |
        v
Main ESP32
  ADC1 + state validation
        |
        | UART2, 115200 baud, JSON lines
        v
CYD ESP32-035
  LVGL + ST7796 display
        ^
        |
Android app over BLE
```

The main ESP32 owns the authoritative telemetry state. The CYD displays the latest valid state and reports communication faults. Android observes telemetry and later sends supported commands.

Android also controls a simulated ignition state. The CYD remains off or in standby until Android sends a valid `ignition_on` command through BLE, mimicking a cluster that powers up when the vehicle is turned on.

## 3. Hardware pin baseline

### Main ESP32 potentiometers

Use ADC1 pins only so the design remains compatible with Wi-Fi/BLE operation.

| Signal | GPIO | Expected range |
|---|---:|---:|
| Fuel level | GPIO33 | 0–100% |
| Battery level | GPIO34 | 0–100% |
| Speedometer | GPIO35 | 0–200 km/h, derived from 0–100% input |
| RPM | GPIO36 | 0–8000 RPM, derived from 0–100% input |
| Engine temperature | GPIO32 | -40–150 °C, derived from 0–100% input |

Each potentiometer is wired as follows:

```text
Outer terminal 1 -> main ESP32 3.3V
Middle wiper     -> assigned ADC GPIO
Outer terminal 2 -> main ESP32 GND
```

The exact main-board GPIO labels and physical exposure must be verified before permanent wiring. GPIO34–GPIO36 are input-only and must not be configured as outputs.

### Main ESP32 to CYD UART

| Main ESP32 | CYD P3 |
|---|---|
| GPIO17 TX | GPIO35 RX |
| GPIO16 RX | GPIO22 TX |
| GND | GND |

Use 3.3 V logic only. Do not connect 5 V or VIN for UART testing. Keep UART0/USB debugging separate from the cluster UART.

### CYD display baseline

The current LVGL display-driver configuration assumes the common HW-951 routing:

| Function | GPIO |
|---|---:|
| SPI SCLK | GPIO14 |
| SPI MOSI | GPIO13 |
| SPI MISO/read | GPIO12 |
| TFT CS | GPIO15 |
| TFT DC | GPIO2 |
| TFT reset | not connected / -1 |
| Backlight | GPIO27 |

This display mapping must be confirmed against the exact CYD revision if the screen is blank, incorrectly colored, or rotated incorrectly.

## 4. Software structure

Create the following structure as implementation grows:

```text
firmware/
├─ main-esp32/
│  ├─ main-esp32.ino
│  ├─ SensorHAL.h/.cpp
│  ├─ ClusterState.h/.cpp
│  ├─ UARTManager.h/.cpp
│  ├─ Protocol.h/.cpp
│  └─ Config.h
├─ cyd-display/
│  ├─ cyd-display.ino
│  ├─ DisplayHAL.h/.cpp
│  ├─ UARTManager.h/.cpp
│  ├─ Protocol.h/.cpp
│  └─ Config.h
android/
protocol/
├─ schemas/
├─ examples/
└─ README.md
test/
├─ protocol/
├─ hardware-checklists/
└─ desktop-sim/
docs/
├─ architecture.md
├─ pinout-and-wiring.md
├─ uart-protocol.md
└─ verification-log.md
```

For the initial bring-up, a single `.ino` file per board is acceptable. Split code into modules once the local UART dashboard is stable.

## 5. Implementation phases

### Phase 0 — Freeze the development environment

1. Keep the currently installed Arduino ESP32 core 4.x.
2. Do not use TFT_eSPI directly because the installed version references the removed `VSPI_HOST` symbol.
3. Use LVGL for the CYD user interface with a verified ST7796 display/touch driver layer compatible with ESP32 core 4.x.
4. Record the exact ESP32 core, LVGL version, display-driver version, board selection, and compile output in `docs/verification-log.md`.
5. Confirm whether the main board is an original ESP32-WROOM-class board and record its silkscreen/revision.

### Phase 1 — Verify each potentiometer independently

1. Connect only one potentiometer at a time.
2. Confirm the wiper reaches approximately 0 V and 3.3 V at the endpoints.
3. Read raw ADC values at minimum, midpoint, and maximum.
4. Confirm the three unused ADC pins are not floating during the test; temporarily connect unused inputs to GND if necessary.
5. Add all five potentiometers and confirm turning one does not materially change another.
6. Use averaging and discard the first ADC sample after switching channels.
7. Record raw readings and wiring observations.

Acceptance criteria:

- Every potentiometer changes only its assigned signal.
- Each channel has a stable monotonic reading.
- No input exceeds 3.3 V.
- Raw readings are approximately within the 0–4095 12-bit range.

### Phase 2 — Define the telemetry state

Create one authoritative state structure on the main ESP32:

```cpp
struct ClusterState {
  uint16_t fuel_percent;
  uint16_t battery_percent;
  uint16_t speed_kmh;
  uint16_t rpm;
  int16_t engine_temp_c;
  uint32_t timestamp_ms;
  uint32_t sequence;
  uint32_t fault_flags;
};
```

Recommended initial conversions:

```text
fuel_percent   = 0–100%
battery_percent = 0–100%
speed_kmh      = 0–200 km/h
rpm            = 0–8000 RPM
engine_temp_c  = -40–150 °C
```

Keep raw ADC values in diagnostics even if they are not sent in every display frame.

### Phase 3 — Implement the main ESP32 sensor layer

1. Configure all five ADC1 pins.
2. Set 12-bit resolution.
3. Apply the selected attenuation for the expected 0–3.3 V range.
4. Sample each input at approximately 10–50 Hz.
5. Average multiple samples per channel.
6. Apply a simple low-pass filter or exponential moving average.
7. Convert filtered readings into display units.
8. Clamp values to safe configured ranges.
9. Set fault flags for out-of-range, disconnected, or stale readings where detection is practical.
10. Keep sensor sampling independent from UART transmission.

Do not use long blocking delays. Use `millis()` scheduling or short bounded waits.

### Phase 4 — Implement the UART protocol

Use newline-delimited JSON at 115200 baud, 8 data bits, no parity, 1 stop bit.

Main-to-CYD telemetry example:

```json
{"type":"telemetry","seq":42,"timestamp_ms":123456,"fuel":73,"battery":91,"speed_kmh":58,"rpm":2450,"engine_temp_c":87,"faults":[]}
```

CYD-to-main event example:

```json
{"type":"ui_event","seq":19,"event":"screen_select","screen":"diagnostics"}
```

Protocol requirements:

- One complete JSON object per line.
- Reject malformed JSON without resetting the board.
- Limit maximum frame length, initially 256 bytes.
- Buffer partial lines until newline is received.
- Ignore stale sequence numbers where appropriate.
- Include a sequence number and sender timestamp.
- Add ACK/NACK responses for commands.
- Rate-limit display frames to approximately 10 Hz.
- Add a visible stale-data state if no valid telemetry is received for 1 second.

For the first test, a small manual parser is acceptable. Move to ArduinoJson or another validated parser when the protocol expands.

### Phase 5 — Bring up the CYD display with LVGL

1. Select and verify an LVGL display port and ST7796 panel driver compatible with ESP32 core 4.x.
2. Initialize the LVGL display buffer, flush callback, tick source, and task/timer model.
3. Confirm orientation, colors, touch coordinates, and readable text.
4. Confirm backlight control on GPIO27.
5. Build the dashboard using LVGL labels, bars, arcs, icons, and containers.
6. Update widgets from validated cluster state rather than redrawing the whole screen.
7. Show fuel, battery, speed, RPM, and engine temperature.
8. Show connection state: `WAITING`, `CONNECTED`, or `STALE DATA`.
9. Show a text/icon fault indicator in addition to color.
10. Keep UART reception, state validation, and LVGL rendering separate.
11. Run LVGL from one controlled context and avoid blocking delays in the LVGL loop.

The display update path must not perform full-screen redraws for every telemetry packet. Update LVGL objects only when values change to prevent flicker and unnecessary rendering load.

### Phase 6 — Add CYD touch navigation

After the static dashboard is stable:

1. Verify XPT2046 touch pins and calibration for the exact HW-951 revision.
2. Add large touch targets suitable for a resistive screen.
3. Add screens for:
   - Main dashboard.
   - Navigation/notification status.
   - Incoming-call information.
   - Diagnostics.
4. Send screen-selection events to the main ESP32.
5. Add ACK/NACK handling for supported UI commands.
6. Avoid blocking touch handlers or long redraw operations.

### Phase 7 — Add BLE on the main ESP32

1. Make the main ESP32 a BLE peripheral/server.
2. Expose a project-owned service with RX and TX characteristics.
3. Android writes commands to RX.
4. Main ESP32 notifies telemetry and events through TX.
5. Add connection and disconnection callbacks.
6. Reject unsupported or malformed commands.
7. Keep BLE processing independent from ADC sampling and UART handling.
8. Add reconnect behavior and an Android-connected state.
9. Keep payloads below the negotiated safe BLE size initially, or implement fragmentation/reassembly before larger messages are used.

### Phase 8 — Android integration

1. Create a Kotlin/Compose BLE connection manager.
2. Request Bluetooth permissions appropriate to the target Android version.
3. Scan only for the project service/device during development.
4. Connect and subscribe to telemetry notifications.
5. Parse telemetry into a `StateFlow` view model.
6. Show connection, telemetry, and fault status.
7. Add commands for screen selection and supported settings.
8. Add notification and incoming-call information only after the basic BLE path is reliable.
9. Handle permission denial, phone sleep, disconnect, reconnect, and lifecycle changes.
10. Add simulated ignition `TURN ON` and `TURN OFF` controls.
11. Send ignition commands over BLE and require an ACK/NACK from the main ESP32.
12. Forward ignition state from the main ESP32 to the CYD over UART.
13. Keep the CYD in standby until ignition is on.

### Phase 9 — Navigation notification integration

Navigation is implemented through Android notification access, not through a guaranteed public Google Maps turn-by-turn API.

1. Implement an Android `NotificationListenerService`.
2. Request the user to enable notification-listener access in Android Settings.
3. Filter notifications by the Google Maps package and navigation-related notification categories.
4. Extract the available notification text and extras for:
   - Turn direction.
   - Distance to the next maneuver.
   - Instruction text.
   - ETA or remaining-trip information where available.
5. Normalize the extracted content into a project-owned navigation state.
6. Treat Maps notification formats as device/app-version dependent; maintain parser fallbacks and log unknown layouts.
7. Transmit navigation state from Android to the main ESP32 over BLE.
8. Forward validated navigation state from the main ESP32 to the CYD over UART.
9. Display the instruction, distance, ETA, and directional indicator on an LVGL navigation screen.
10. Update the screen when a new notification arrives and clear it when navigation ends or the notification is removed.
11. Show an explicit `NAVIGATION DATA UNAVAILABLE` state when notification access is denied or the notification cannot be parsed.

This feature must be tested against the target phone, Android version, Google Maps version, language, and navigation mode. Google Maps notification text is not a stable structured contract, so extraction cannot be treated as universally guaranteed.

### Phase 10 — Phone-call integration

#### Call detection and caller information

1. Detect incoming, outgoing, active, disconnected, and missed-call states.
2. Use Android Telecom/Telephony APIs and an `InCallService` for the call lifecycle.
3. Request and handle the required phone-state and contact/call-log permissions.
4. Resolve caller name from contacts when permission and contact data are available.
5. Display the phone number when Android exposes it to the app.
6. Treat caller name/number as best-effort because Android version, device, carrier, call type, and privacy restrictions can limit availability.
7. Convert call state into a project-owned call state and send it Android -> BLE -> main ESP32 -> UART -> CYD.
8. Display incoming, outgoing, active, missed, unknown-number, and permission-denied states.

#### Accept and Decline controls

1. The CYD sends touch actions to the main ESP32 over UART.
2. The main ESP32 forwards call-control commands to Android over BLE.
3. Android executes Accept or Decline only when the app has the required Telecom capability.
4. To reliably provide its own in-call UI and answer/reject controls, the Android app must request the `ROLE_DIALER` role and implement a compliant `InCallService`.
5. Implement the required dialer intent handling and incoming/ongoing call UI expected by Android.
6. If the user does not grant the default-dialer role, keep the CYD buttons disabled or show `PHONE CONTROL UNAVAILABLE`; do not claim that a command succeeded.
7. Return an explicit ACK/NACK from Android so the CYD can show whether the action was accepted, rejected, or unavailable.
8. Test incoming calls, outgoing calls, missed calls, dual-SIM devices, Bluetooth-connected phones, locked phones, and denied permissions.

No call audio is routed through the instrument cluster. Audio remains under the phone and vehicle/Bluetooth audio system's control.

### Phase 11 — End-to-end navigation and call tests

Navigation tests:

- Google Maps notification access granted and denied.
- Active navigation with left, right, roundabout, U-turn, and destination instructions.
- Distance and ETA updates.
- Navigation cancellation and notification removal.
- Google Maps language/device-version variations.
- BLE disconnect during navigation.

Phone-call tests:

- Incoming call with a saved contact.
- Incoming call with an unknown number.
- Outgoing call.
- Missed call.
- Answer from the CYD.
- Decline from the CYD.
- Permission denial.
- Default-dialer role denied.
- Call ended or phone disconnected before a command arrives.
- No caller number/name available.

Call control and navigation extraction must be reported as unavailable when Android permissions, notification access, default-dialer role, device policy, carrier behavior, or app-version changes prevent the requested behavior.

Ignition/power tests:

- App starts with ignition off and CYD in standby.
- `ignition_on` wakes the display after a valid ACK.
- `ignition_off` returns the display to standby.
- Duplicate ignition commands are harmless.
- Invalid commands do not change the state.
- BLE loss while on produces a visible fault.
- Main ESP32 restart returns to a safe ignition-off state.

## 6. Test plan

### Sensor tests

- Minimum, midpoint, and maximum for all five potentiometers.
- One-potentiometer-at-a-time isolation test.
- Rapid movement and noise stability.
- Disconnected wiper behavior if practical.
- ADC raw value and converted value logging.

### UART tests

- Board-to-board text loopback.
- Telemetry at 115200 baud.
- Partial frame and delayed newline.
- Malformed JSON.
- Overlong frame.
- Duplicate and stale sequence number.
- Board reset during communication.
- Missing cable and missing common ground.

### Display tests

- Correct orientation, colors, LVGL widget rendering, and touch coordinates.
- No visible flicker during updates.
- Stable values while UART traffic is active.
- Stale-data warning after telemetry timeout.
- Recovery after the main ESP32 restarts.
- Touch target calibration and navigation.

### BLE tests

- First connection.
- Disconnect and reconnect.
- Android permission denial.
- Phone screen off/sleep.
- Repeated notifications.
- Malformed command writes.

## 7. Milestones and definition of done

### Milestone 1 — Sensor validation

All five potentiometers produce independent, stable, monotonic readings on the main ESP32.

### Milestone 2 — UART telemetry

The main ESP32 sends validated five-signal telemetry and the CYD receives it without corrupted frames.

### Milestone 3 — Local dashboard

The CYD renders all five values, updates without flicker, and shows a visible stale-data state.

### Milestone 4 — Touch and diagnostics

Touch navigation, connection status, raw ADC diagnostics, and fault display are working.

### Milestone 5 — BLE telemetry

Android connects to the main ESP32 and receives live telemetry reliably.

### Milestone 6 — Prototype completion

The verified wiring, protocol, firmware behavior, Android connection flow, test results, and known limitations are documented.

The first prototype is complete when all five potentiometers drive the main state, the main ESP32 and CYD exchange line-framed telemetry, the CYD renders a stable touch-enabled dashboard, and Android can connect over BLE to observe telemetry.

## 8. Safety and project constraints

- Use 3.3 V logic only.
- Never apply more than 3.3 V to an ADC input.
- Verify the physical pinout before permanent wiring.
- Keep CYD GPIO27 reserved for the backlight.
- Do not assume connector routing without continuity or schematic verification.
- Keep USB/UART0 debugging separate from the cluster UART.
- Do not connect vehicle wiring directly to this prototype.
- Treat all pin tables as a controlled baseline until physically verified.
- Automotive EMC, transients, reverse polarity, thermal design, enclosure design, and functional safety are not implemented by this prototype.
