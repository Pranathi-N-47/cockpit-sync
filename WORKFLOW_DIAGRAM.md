# CockpitSync Workflow

## Overall architecture

```mermaid
flowchart LR
  User[User] --> App[Android Compose App]
  App <-->|BLE| Main[Main ESP32]
  Main <-->|UART JSON| CYD[CYD ESP32 + LVGL]
  Pots[Five potentiometers] --> Main
  Maps[Google Maps notifications] --> App
  Phone[Android Telecom / calls] --> App
  CYD -->|Touch events| Main
```

## Simulated ignition workflow

```mermaid
flowchart TD
  Start[Android app starts] --> Off[Ignition OFF]
  Off --> Standby[CYD off or standby]
  Standby --> TurnOn{User taps TURN ON}
  TurnOn -->|BLE connected| CmdOn[Android sends ignition_on]
  TurnOn -->|BLE disconnected| NoOn[Show connect-phone message]
  CmdOn --> Validate[Main ESP32 validates command]
  Validate --> Ack[ACK + ignition state]
  Ack --> Wake[Main sends ignition_on over UART]
  Wake --> Dashboard[CYD wakes LVGL dashboard]
  Dashboard --> Running[Simulation running]
  Running --> TurnOff[User taps TURN OFF]
  TurnOff --> CmdOff[Android sends ignition_off]
  CmdOff --> Sleep[Main sends ignition_off over UART]
  Sleep --> Standby
```

## Normal telemetry workflow

```mermaid
sequenceDiagram
  participant App as Android App
  participant Main as Main ESP32
  participant CYD as CYD + LVGL
  loop While ignition is ON
    Main->>Main: Read/filter five ADC channels
    Main->>Main: Convert values and evaluate warnings
    Main->>CYD: UART telemetry JSON
    Main-->>App: BLE telemetry notification
    CYD->>CYD: Update gauges, bars, and warnings
    App->>App: Update dashboard and notifications
  end
```

Signals and warning thresholds:

```text
Fuel               0–100%, warning <= 10%
Battery voltage    0–18 V, warning outside 9.6–14.7 V
Speed              0–200 km/h, warning > 140 km/h
RPM                0–8000 RPM, warning > 7000 RPM
Engine temperature 0–130 °C, warning > 105 °C
```

## Navigation workflow

```mermaid
flowchart LR
  Maps[Google Maps notification] --> Listener[Android NotificationListenerService]
  Listener --> Parse[Extract direction, instruction, distance, ETA]
  Parse --> Nav[NavigationState]
  Nav -->|BLE| Main[Main ESP32]
  Main -->|UART| CYD[CYD navigation screen]
  Nav --> App[Android navigation screen]
  Listener -->|Denied or unrecognized| Unavailable[NAVIGATION DATA UNAVAILABLE]
  Unavailable --> App
  Unavailable --> CYD
```

## Phone-call workflow

```mermaid
flowchart TD
  Call[Incoming / outgoing / missed call] --> Telecom[Android Telecom / Telephony]
  Telecom --> State[CallState + caller data when permitted]
  State -->|BLE| Main[Main ESP32]
  Main -->|UART| CYD[CYD call screen]
  State --> App[Android calls screen]
  CYD -->|Accept / Decline touch| Main
  Main -->|BLE command| InCall[Android InCallService]
  InCall --> Result[ACK/NACK result]
  Result --> Main
  Result --> App
```

Accept/Decline is available only when Android grants the required permissions and the app meets the required default-dialer/InCallService capability. Otherwise both interfaces show `PHONE CONTROL UNAVAILABLE`. No call audio is routed through the cluster.

## Fault and recovery workflow

```mermaid
flowchart TD
  Lost[BLE or UART loss] --> Detect[Detect missing heartbeat or telemetry]
  Detect --> Stale[Show STALE DATA / connection fault]
  Stale --> Reconnect{Connection restored?}
  Reconnect -->|No| Stale
  Reconnect -->|Yes| Valid[Receive valid telemetry and ignition state]
  Valid --> Normal[Resume normal updates]
```

```mermaid
flowchart TD
  Frame[Received frame] --> JSON{Valid JSON and schema?}
  JSON -->|No| Reject[Reject and log]
  JSON -->|Yes| Seq{Fresh sequence?}
  Seq -->|No| Ignore[Ignore stale/duplicate]
  Seq -->|Yes| Apply[Apply state and update both UIs]
```

## Complete scenarios

### Start

1. Android connects to the main ESP32.
2. CYD remains in standby.
3. User taps `TURN ON`.
4. Main ESP32 validates and acknowledges the command.
5. Main ESP32 sends ignition-on to the CYD.
6. CYD wakes and renders the LVGL dashboard.

### Signal monitoring

1. User turns a potentiometer.
2. Main ESP32 filters and converts the ADC value.
3. Main ESP32 evaluates the warning threshold.
4. The updated value and warning state go to Android over BLE and CYD over UART.
5. Both UIs update consistently.

### Navigation

Google Maps notification -> Android parser -> BLE -> main ESP32 -> UART -> CYD. Android also retains the same navigation state and notification.

### Phone call

Android call event -> BLE -> main ESP32 -> UART -> CYD. CYD touch action -> UART -> main ESP32 -> BLE -> Android call service -> ACK/NACK to both UIs.

### Shutdown

User taps `TURN OFF` -> Android BLE command -> main ESP32 ACK -> UART ignition-off -> CYD standby.

## Acceptance criteria

- CYD cannot show the active dashboard until ignition-on is accepted.
- Android clearly shows ignition state and command result.
- All five values and warnings reach both UIs.
- Navigation and call data follow the documented paths.
- BLE/UART failures produce visible fault states.
- Invalid, stale, or unavailable data is never displayed as current valid data.
