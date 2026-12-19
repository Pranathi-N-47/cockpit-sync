# Pinout and Wiring Baseline

> **Safety Constraint:** Use 3.3 V logic and 3.3 V potentiometer excitation only. Never connect 5 V, VIN, or real vehicle electrical signals to any ESP32 GPIO or ADC input.

## 1. Main ESP32 (`esp32:esp32:esp32`, COM5)

### Potentiometers (ADC1 Only — BLE/Wi-Fi Safe)

Each ~10 kΩ potentiometer is wired between Main ESP32 `3.3V` and `GND`, with the middle wiper routed to its assigned ADC1 GPIO:

| Signal | Main ESP32 GPIO | ADC1 Channel | Engineering Range | Warning Condition | Fault Code |
|---|---:|---|---|---|
| Fuel level | `GPIO33` | `ADC1_CH5` | `0.0–100.0 %` | `<= 10.0 %` | `FUEL_LOW` |
| Battery voltage | `GPIO34` *(input-only)* | `ADC1_CH6` | `0.0–18.0 V` | `< 9.6 V` or `> 14.7 V` | `BATTERY_LOW` / `BATTERY_HIGH` |
| Speedometer | `GPIO35` *(input-only)* | `ADC1_CH7` | `0.0–200.0 km/h` | `> 140.0 km/h` | `SPEED_HIGH` |
| Engine RPM | `GPIO36` *(input-only)* | `ADC1_CH0` | `0–8000 RPM` | `> 7000 RPM` | `RPM_HIGH` |
| Engine temperature | `GPIO32` | `ADC1_CH4` | `0.0–130.0 °C` | `> 105.0 °C` | `ENGINE_TEMP_HIGH` |

### Cluster UART (`Serial2` — 115200 8N1)

| Main ESP32 | Direction | CYD ESP32-035 (`P3`) | Notes |
|---|---|---|---|
| `GPIO17` (UART2 TX) | `--->` | `GPIO35` (UART2 RX, input-only) | 3.3 V logic |
| `GPIO16` (UART2 RX) | `<---` | `GPIO22` (UART2 TX) | 3.3 V logic |
| `GND` | `<--->` | `GND` | Mandatory common ground; do **not** tie 5 V / VIN |

### Diagnostics UART (`Serial` / UART0)

- USB Serial (`115200` baud) is reserved strictly for diagnostics and bench commands (`ignition_on`, `ignition_off`, `status`, `raw`, `help`).

---

## 2. CYD Display Board (`ESP32-035 HW-951`, `esp32:esp32:esp32`, COM13)

Managed via `chipguy_ESP32-CYD-Resistive_display` v2.6.0 + `lvgl` v9.6.1 in landscape orientation (`CYD_ROTATION = 1`, `480x320`):

| Function | CYD GPIO | Notes |
|---|---:|---|
| TFT SPI SCLK | `GPIO14` | Shared HSPI (`SPI2_HOST`) |
| TFT SPI MOSI | `GPIO13` | Shared HSPI |
| TFT SPI MISO | `GPIO12` | Panel SDO + shared XPT2046 DOUT |
| TFT CS | `GPIO15` | ST7796 chip select |
| TFT DC | `GPIO2` | Data/command |
| TFT Reset | `EN` (-1) | Tied to board reset; software reset in driver |
| Backlight | `GPIO27` | Active HIGH (`0%` in Ignition OFF standby, `100%` when ON) |
| XPT2046 Touch CS | `GPIO33` | Shared SPI bus |
| XPT2046 Touch IRQ | `GPIO36` | Pen interrupt |
| Cluster UART RX | `GPIO35` | Connector `P3` (from Main `GPIO17` TX) |
| Cluster UART TX | `GPIO22` | Connector `P3` (to Main `GPIO16` RX) |
| Reserved / Avoid | `GPIO21`, `GPIO27`, `P1` | Do not repurpose backlight or USB UART0 pins |
