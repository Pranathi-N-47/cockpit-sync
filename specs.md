# CockpitSync — Signal and Warning Specifications

## 1. Purpose

These specifications define the display ranges, simulated input ranges, normal operating bands, and warning thresholds for the five potentiometer-driven vehicle signals.

The potentiometers are simulation controls. They are not connected directly to vehicle electrical signals.

## 2. Signal specifications

| Signal | Display / simulation range | Normal operating band | Warning condition |
|---|---:|---:|---|
| Speedometer | 0–200 km/h | 0–140 km/h | Warning when speed > 140 km/h |
| Battery voltage | 0–18.0 V | 9.6–14.7 V | Warning when voltage < 9.6 V or > 14.7 V |
| Fuel level | 0–100% | 11–100% | Warning when fuel ≤ 10% |
| Engine RPM | 0–8000 RPM | 850–7000 RPM | Warning when RPM > 7000 |
| Engine temperature | 0–130 °C | 75–105 °C | Warning when temperature > 105 °C |

The selected simulation ranges provide room to demonstrate both normal operation and warning behavior:

- Speed has 60 km/h above the warning threshold.
- Battery voltage has 9.6 V of low-side simulation room and 3.3 V of high-side room beyond the valid range.
- Fuel has a complete 0–10% low-fuel region.
- RPM has 1000 RPM above the warning threshold.
- Engine temperature has 25 °C above the warning threshold.

## 3. Detailed signal behavior

### 3.1 Speedometer

- Potentiometer minimum: 0 km/h.
- Potentiometer maximum: 200 km/h.
- Warning threshold: strictly greater than 140 km/h.
- Warning region: 140–200 km/h, with the warning active above 140 km/h.
- Suggested visual behavior:
  - 0–140 km/h: normal cyan/blue gauge.
  - Above 140 km/h: amber or red gauge zone and text warning.

Boundary behavior:

```text
140 km/h -> no speed warning
140.1 km/h or higher -> speed warning active
200 km/h -> maximum simulated reading and warning active
```

### 3.2 Battery voltage

The battery potentiometer is converted to a simulated voltage rather than displayed as a percentage.

- Simulated minimum: 0.0 V.
- Simulated maximum: 18.0 V.
- Valid/normal range: 9.6–14.7 V inclusive.
- Low-voltage warning: voltage < 9.6 V.
- High-voltage warning: voltage > 14.7 V.

Suggested test points:

```text
0.0 V   -> severe low-voltage warning
9.5 V   -> low-voltage warning
9.6 V   -> valid boundary, no warning
12.0 V  -> normal nominal battery value
14.7 V  -> valid upper boundary, no warning
14.8 V  -> high-voltage warning
18.0 V  -> severe high-voltage warning
```

The battery display should show voltage with one decimal place, for example `12.4 V`.

### 3.3 Fuel level

- Potentiometer minimum: 0%.
- Potentiometer maximum: 100%.
- Low-fuel warning threshold: 10% or less.
- Normal region: greater than 10%.

Boundary behavior:

```text
0–10%  -> low-fuel warning active
10%    -> low-fuel warning active
10.1%+ -> no low-fuel warning
100%   -> full tank simulation
```

Suggested visual behavior:

- 11–100%: green fuel indication.
- 10% or lower: amber/red fuel indication plus `LOW FUEL` text.

### 3.4 Engine RPM

- Simulated minimum: 0 RPM.
- Simulated maximum: 8000 RPM.
- Normal operating band: 850–7000 RPM.
- Warning threshold: strictly greater than 7000 RPM.
- Warning region: 7000–8000 RPM, with the warning active above 7000 RPM.

The 8000 RPM maximum provides a 1000 RPM test region above the warning threshold. The lower range also allows testing engine-off and low-idle behavior.

Boundary behavior:

```text
0 RPM       -> engine-off simulation
850 RPM     -> lower normal operating boundary
7000 RPM    -> no overspeed warning
7000.1 RPM+ -> overspeed warning active
8000 RPM    -> maximum simulated reading and warning active
```

Suggested visual behavior:

- 0–6000 RPM: normal gauge.
- 6000–7000 RPM: amber caution zone.
- Above 7000 RPM: red zone and `HIGH RPM` warning.

### 3.5 Engine temperature

- Simulated minimum: 0 °C.
- Simulated maximum: 130 °C.
- Normal operating band: 75–105 °C.
- Warning threshold: strictly greater than 105 °C.
- Warning region: 105–130 °C, with the warning active above 105 °C.

The 0–130 °C range allows testing cold-start behavior, normal temperature, and over-temperature behavior. The 25 °C region above the warning threshold is sufficient to verify the warning indicator and maximum-range behavior.

Boundary behavior:

```text
0 °C        -> cold-engine simulation
75 °C       -> lower normal operating boundary
105 °C      -> no over-temperature warning
105.1 °C+   -> over-temperature warning active
130 °C      -> maximum simulated reading and warning active
```

Suggested visual behavior:

- 0–74 °C: cool/blue or neutral state.
- 75–100 °C: normal green state.
- 100–105 °C: amber caution state.
- Above 105 °C: red state and `HIGH ENGINE TEMP` warning.

## 4. Potentiometer conversion formulas

Assume a 12-bit ADC reading from 0 to 4095.

```cpp
float normalized = raw_adc / 4095.0f;

float speed_kmh = normalized * 200.0f;
float battery_voltage = normalized * 18.0f;
float fuel_percent = normalized * 100.0f;
float rpm = normalized * 8000.0f;
float engine_temp_c = normalized * 130.0f;
```

The implementation should use filtered ADC values for display and warning decisions. Raw ADC values should remain available on the diagnostics screen.

## 5. Warning logic

Use explicit comparisons so the boundary behavior is predictable:

```cpp
bool speedWarning = speedKmh > 140.0f;

bool batteryLowWarning = batteryVoltage < 9.6f;
bool batteryHighWarning = batteryVoltage > 14.7f;
bool batteryWarning = batteryLowWarning || batteryHighWarning;

bool lowFuelWarning = fuelPercent <= 10.0f;

bool highRpmWarning = rpm > 7000.0f;

bool highTemperatureWarning = engineTempC > 105.0f;
```

Warnings should be represented in the state sent over UART and BLE, not recalculated independently by every UI layer.

Recommended machine-readable fault names:

```text
SPEED_HIGH
BATTERY_LOW
BATTERY_HIGH
FUEL_LOW
RPM_HIGH
ENGINE_TEMP_HIGH
```

## 6. Warning presentation requirements

Every warning must include:

- A visible text label.
- A clear icon or symbol where practical.
- A color change.
- The current value and unit.

The CYD may show a compact warning banner on the dashboard and a detailed warning list on the diagnostics screen. The Android app should show the active fault name, measured value, threshold, and timestamp.

## 7. Required boundary tests

The implementation is not complete until these values have been tested:

| Signal | Below/normal test | Exact boundary test | Above-warning test | Maximum test |
|---|---:|---:|---:|---:|
| Speed | 100 km/h | 140 km/h | 141 km/h | 200 km/h |
| Battery | 9.5 V | 9.6 V and 14.7 V | 9.5 V and 14.8 V | 0 V and 18 V |
| Fuel | 50% | 10% | 10.1% | 0% and 100% |
| RPM | 3000 RPM | 7000 RPM | 7001 RPM | 8000 RPM |
| Temperature | 90 °C | 105 °C | 106 °C | 0 °C and 130 °C |

For each test, record:

- Raw ADC value.
- Converted engineering value.
- Warning flags.
- CYD display behavior.
- Android display behavior when BLE is connected.

## 8. Important prototype note

These are simulation and UI-test ranges, not automotive safety limits. A production vehicle implementation would require validated sensors, signal conditioning, protection, calibration, diagnostics, and a separate safety review.
