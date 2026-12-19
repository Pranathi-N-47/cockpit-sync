# CockpitSync UI Specifications

## 1. Purpose

This document defines the visual and interaction requirements for both interfaces in the project:

1. The CYD ESP32 instrument-cluster display.
2. The Android companion application.

Both interfaces should feel like parts of one connected automotive system. The CYD must be glanceable while driving; the Android app can provide detailed status, configuration, permissions, diagnostics, navigation, and call-management feedback.

## 2. Shared design direction

### Visual character

- Dark automotive cockpit appearance.
- High contrast and large typography.
- Minimal decorative content.
- Clear hierarchy between primary values, secondary status, and warnings.
- Consistent terminology between the CYD and Android app.
- Avoid color-only communication; pair colors with text, icons, or patterns.

### Shared color system

| Purpose | Suggested color |
|---|---|
| Background | Near-black / charcoal |
| Primary text | White |
| Secondary text | Cool gray |
| Speed / normal telemetry | Cyan or blue |
| Fuel | Green |
| Battery | Yellow or green |
| Navigation | Blue |
| Active call | Green |
| Decline / critical warning | Red |
| Caution / temperature warning | Amber |
| Disconnected / stale | Gray or red |

Colors are guidance, not the only indicator. Every warning must include a label or icon.

### Shared information architecture

Use the same major concepts on both platforms:

- Dashboard
- Navigation
- Calls
- Notifications
- Diagnostics
- Connection
- Faults

## 3. CYD display target

### Hardware and orientation

- Display: CYD ESP32-035 HW-951.
- Panel: ST7796, nominally 320×480.
- Planned UI orientation: landscape, 480×320.
- UI framework: LVGL.
- Touch: XPT2046 resistive touch after the display path is stable.
- Rendering: update LVGL objects and changed regions; do not clear and redraw the entire screen for every telemetry packet.

The exact panel, rotation, touch calibration, and driver configuration must be verified on the physical HW-951 revision.

## 4. CYD main dashboard

### Required layout

The dashboard must use the following layout:

```text
┌──────────────────────────────────────────────┐
│ COCKPITSYNC             BLE ●  UART ●        │
├───────────────────────┬──────────────────────┤
│                       │        RPM           │
│                       │     ◜──────◝         │
│       SPEED           │    /  2450  \\        │
│     ╭────────╮        │   ◟────────◞         │
│   ╱     58     ╲      │                        │
│  │    km/h      │     │        FUEL          │
│   ╲            ╱      │     ◜──────◝         │
│     ╰────────╯        │    /   73%  \\        │
│                       │   ◟────────◞         │
├───────────────────────┴──────────────────────┤
│ BATTERY  ███████████████░░░  91%             │
│ TEMP     ███████████░░░░░░░  87°C            │
└──────────────────────────────────────────────┘
```

### Left half: analog speedometer

The speedometer is the dominant element and occupies the left half of the screen.

- Use a circular or broad semicircular analog dial.
- Include tick marks and numeric labels.
- Use a moving needle or prominent arc indicator.
- Show the current digital speed in the center or lower center.
- Show `km/h` directly beside or beneath the value.
- Suggested range: 0–200 km/h.
- Use a cyan/blue normal zone and an amber/red high-speed zone.
- The current value must remain readable while the needle moves.

### Upper-right: RPM dial

- Place the RPM dial above the fuel dial.
- Use a smaller analog meter than the speedometer.
- Suggested range: 0–8000 RPM.
- Use a warning-colored red zone at high RPM.
- Show the numeric RPM value in the center or directly below the dial.
- Label the dial `RPM`.

### Middle-right: fuel dial

- Place the fuel dial below RPM.
- Suggested range: 0–100%.
- Use a green-to-amber visual progression where practical.
- Include a fuel-pump icon or clear `FUEL` label.
- Show the percentage numerically.
- Provide a low-fuel warning state.

### Bottom: battery and engine temperature bars

Use two full-width horizontal bars beneath the dial area.

Battery bar:

- Label: `BATTERY`.
- Show percentage numerically.
- Green when healthy, amber when low, red when critical.

Engine-temperature bar:

- Label: `TEMP` or `ENGINE TEMP`.
- Show degrees Celsius numerically.
- Use normal, warm, and over-temperature zones.
- Show `°C` explicitly.

## 5. CYD dashboard status and fault behavior

The top status area should show:

- BLE connection state.
- UART connection/data state.
- Current time if available.
- A compact fault indicator when necessary.

Required states:

- `WAITING FOR DATA`
- `CONNECTED`
- `STALE DATA`
- `BLE DISCONNECTED`
- `UART DISCONNECTED`
- `SENSOR FAULT`
- `NAVIGATION UNAVAILABLE`
- `PHONE CONTROL UNAVAILABLE`

If telemetry has not been received within the configured timeout, freeze or gray the stale values and show a visible stale-data message. Do not display old values as if they are current.

## 6. CYD additional screens

### Navigation screen

Show:

- Direction arrow.
- Turn instruction.
- Distance to the next maneuver.
- ETA.
- Remaining trip distance where available.
- Navigation active/inactive state.
- `NAVIGATION DATA UNAVAILABLE` when notification access or parsing is unavailable.

Example:

```text
┌──────────────────────────────────────────────┐
│ NAVIGATION                             BACK  │
├──────────────────────────────────────────────┤
│                    ↰                         │
│             Turn left in 250 m               │
│                                              │
│                 12 min ETA                   │
│          Destination in 4.8 km               │
└──────────────────────────────────────────────┘
```

### Incoming-call screen

Show:

- `INCOMING CALL`.
- Caller name when available.
- Caller number when available.
- Unknown-caller fallback.
- Large `ACCEPT` and `DECLINE` touch targets.
- A disabled/unavailable state when Android cannot provide call control.

### Diagnostics screen

Show:

- Raw ADC values for all five potentiometers.
- Converted fuel, battery, speed, RPM, and temperature values.
- BLE state.
- UART state.
- Last telemetry timestamp.
- Firmware versions.
- Fault flags.

## 7. LVGL implementation guidance

Use LVGL widgets and custom styling rather than bitmap screenshots for live values.

Recommended widgets:

- `lv_meter` for the speedometer, RPM, and fuel dials.
- `lv_arc` for custom gauge arcs and warning zones.
- `lv_bar` for battery and engine temperature.
- `lv_label` for numeric values, units, status, and instructions.
- `lv_image` or vector-like icon assets for arrows, fuel, battery, call, and connection indicators.
- `lv_obj` containers for dashboard regions and overlays.

Useful references:

- [LVGL meter widget](https://lvgl.io/docs/open/8.3/widgets/extra/meter)
- [LVGL arc widget](https://lvgl.io/docs/open/widgets/arc)
- [LVGL arc examples](https://lvgl.io/docs/open/examples/widgets/arc)
- [SquareLine Studio](https://squareline.io/)

SquareLine Studio can be used to prototype the layout and export LVGL code. Live telemetry, stale-data behavior, UART state, BLE state, navigation data, and call actions should remain implemented in the project code rather than being hard-coded into generated UI files.

## 8. Android app target

### Platform and framework

- Kotlin.
- Jetpack Compose.
- Material 3 as the base component and theming system.
- ViewModel plus `StateFlow` for UI state.
- Separate BLE, navigation-notification, call, permission, and presentation layers.

Recommended references:

- [Material Design 3](https://m3.material.io/)
- [Compose Material 3](https://developer.android.com/jetpack/androidx/releases/compose-material3)
- [Material 3 in Compose](https://developer.android.com/develop/ui/compose/designsystems/material3)
- Jetpack Compose Navigation documentation for screen routing.

Material 3 should provide the structural components, while the app adds the project’s dark cockpit theme, telemetry cards, status chips, navigation cards, and call controls.

## 9. Android app screens

### Home / connected cockpit screen

Show:

- App/project name.
- Simulated ignition state: `OFF`, `TURNING ON`, `ON`, or `TURNING OFF`.
- Prominent `TURN ON` / `TURN OFF` control.
- Main ESP32 connection status.
- CYD/UART status when reported.
- Speedometer card showing current speed in km/h, range 0–200 km/h, and the high-speed warning above 140 km/h.
- Fuel card showing 0–100% and the low-fuel warning at 10% or less.
- Battery card showing voltage, valid range 9.6–14.7 V, and low/high voltage warnings outside that range.
- RPM card showing 0–8000 RPM and the high-RPM warning above 7000 RPM.
- Engine-temperature card showing °C and the high-temperature warning above 105 °C.
- Navigation status and the latest navigation instruction.
- Notification summary.
- Current call state and call-control availability.
- Active warning/fault summary with measured value and threshold.

The Android app may show more detailed values than the CYD but must use the same names and units.

### Live dashboard screen

Provide a larger, scrollable view of all telemetry:

- Current speed in km/h.
- Fuel percentage.
- Battery voltage.
- Engine RPM.
- Engine temperature in °C.
- Current warning state for every signal.
- Raw/normalized state where diagnostics are enabled.
- Value freshness.
- Connection state.
- Fault details.

### Navigation screen

Show:

- Parsed Google Maps navigation instruction.
- Direction icon.
- Distance to the next turn.
- ETA.
- Remaining distance.
- Notification-listener permission status.
- Last received notification time.
- Parser status if the notification format is not recognized.

### Notifications screen

The app must provide a notification view containing:

- Google Maps navigation updates.
- Incoming-call notifications.
- Missed-call notifications.
- Vehicle/cluster warnings from the main ESP32.
- BLE, UART, sensor, and permission-related status notifications.

Each notification should show its type, title, message, source, time received, and read/unread state.

The app should clearly distinguish between `navigation active`, `navigation unavailable`, and `navigation data not recognized`.

### Calls screen

Show:

- Current call state.
- Caller name and number where available.
- Incoming, outgoing, active, missed, and ended states.
- Accept and Decline controls when available.
- `Default phone app required` when the app does not hold the required role.
- Phone-state, contacts, and call-log permission state.

### Device and permissions screen

Show and explain:

- BLE permission and connection.
- Notification-listener access for Google Maps.
- Phone-state permission.
- Contacts permission.
- Call-log permission if required by the selected implementation.
- Default-dialer role status.
- Location permission and foreground-service status if GPS/location features are enabled.
- Ignition command state and last command ACK/NACK.

Each denied permission should include a button that opens the relevant Android settings page.

### Diagnostics screen

Show:

- BLE packets sent and received.
- Last UART telemetry frame.
- Last navigation notification.
- Last call event.
- ACK/NACK results.
- Firmware versions.
- Parser errors.
- Reconnection events.

The diagnostics screen must also show the five live values and warning evaluations:

| Value | Displayed information |
|---|---|
| Speed | Current km/h, 0–200 range, warning above 140 km/h |
| Battery | Current voltage, valid range 9.6–14.7 V, low/high warning state |
| Fuel | Current percentage, warning at 10% or less |
| RPM | Current RPM, 0–8000 range, warning above 7000 RPM |
| Engine temperature | Current °C, warning above 105 °C |

## 10. Android design language

Use Material 3 components with a custom dark cockpit theme:

- Dark surface cards with subtle borders.
- Large numeric telemetry cards.
- Filled status chips for Connected, Stale, Warning, and Unavailable.
- Rounded cards and bottom navigation for the app.
- Clear primary actions and restrained motion.
- Accessible text sizes and contrast.
- Support phone portrait layouts first; adapt to larger screens later.

Do not copy the CYD screen literally into the Android app. The Android app should be a companion/control interface, while the CYD remains the glanceable driving display.

## 11. Navigation and call data flow

### Navigation

```text
Google Maps notification
        |
        v
Android NotificationListenerService
        |
        v
Parsed NavigationState
        |
        | BLE
        v
Main ESP32
        |
        | UART JSON
        v
CYD LVGL navigation screen
```

Navigation notification extraction is dependent on Google Maps notification contents and may vary by Android version, Google Maps version, language, device, and navigation mode. The app must expose an unavailable state rather than inventing data.

### Phone calls

```text
Android Telecom/Telephony
        |
        v
Android call-state service
        |
        | BLE
        v
Main ESP32
        |
        | UART JSON
        v
CYD incoming-call screen
        |
        | Accept/Decline touch event
        v
Main ESP32 -> BLE -> Android InCallService
```

Accept/Decline control depends on the Android app meeting the required default-dialer and `InCallService` requirements. If those requirements are not met, controls must be disabled and the unavailable reason shown.

No call audio is routed through the instrument cluster.

## 12. UI behavior and performance requirements

- Never block the LVGL task with BLE, UART, or Android-like processing.
- Update gauges and bars only when their values change.
- Avoid full-screen redraws for each telemetry frame.
- Animate needles smoothly but clamp update frequency to protect responsiveness.
- Use a stale-data timeout for telemetry.
- Preserve readable values during animation.
- Provide text labels in addition to colors and icons.
- Make CYD touch targets large enough for resistive touch.
- Make Android actions explicit and confirm unavailable states.
- Log parser failures without crashing the app or firmware.

## 11. Android live-state and notification behavior

The Android app is a full companion display, not only a BLE settings tool. It must continuously expose the latest cluster state and notifications when connected.

The shared `ClusterUiState` should contain speed, fuel percentage, battery voltage, RPM, engine temperature, active warning flags, last update time, BLE state, and UART/display state.

All app screens that show telemetry must read from this shared state so values and warnings remain consistent.

The notification state should contain navigation instructions, incoming-call state, missed-call events, vehicle warnings, connection events, and permission events.

When BLE disconnects, keep the last values visible but label them `STALE`, show the last update time, disable cluster-dependent controls, retain received notifications, and provide a reconnect action. Replace stale values only after a valid telemetry frame arrives.

## 13. Recommended build order

1. Build the CYD LVGL dashboard with simulated local values.
2. Add the analog speedometer, RPM dial, fuel dial, battery bar, and temperature bar.
3. Add stable LVGL value updates without flicker.
4. Connect UART telemetry from the main ESP32.
5. Add CYD connection and stale-data states.
6. Build the Android home and dashboard screens with simulated state.
7. Add BLE telemetry.
8. Add Google Maps notification parsing and the navigation screen.
9. Add call-state display.
10. Add default-dialer/InCallService integration and test Accept/Decline.
11. Add end-to-end diagnostics and permission states.

## 14. UI acceptance criteria

- Speedometer is the largest visual element on the left half of the CYD.
- RPM and fuel are smaller analog dials stacked on the right.
- Battery and engine temperature are horizontal bars underneath.
- All five telemetry values are readable at a glance.
- The Android app displays speed, battery voltage, fuel percentage, RPM, and engine temperature.
- The Android app displays the active warning state and threshold for each value.
- The Android app displays navigation, call, vehicle-warning, connection, and permission notifications.
- Dashboard updates without flicker.
- Navigation screen shows direction, instruction, distance, and ETA when available.
- Call screen shows caller name/number when available.
- Accept/Decline controls report success or unavailability honestly.
- Android and CYD use consistent labels, units, colors, and status terms.
- Permissions and unavailable features are visible and actionable.
