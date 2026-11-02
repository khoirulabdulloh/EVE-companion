# EVE — Wiring Diagram (DRAFT)

Current Main board (Waveshare ESP32-C5-WIFI6-KIT, pin map approved 2026-10-21, diagram redrawn 2026-11-02 from `firmware/main/src/pins.h`): [wiring-main-c5.svg](wiring-main-c5.svg) (PNG: [wiring-main-c5.png](wiring-main-c5.png)). Quick pin table: [wiring-main-c5-pins.md](wiring-main-c5-pins.md); full notes in [pinout.md](pinout.md).
Previous S3 Main board (Variant A): [wiring-main.svg](wiring-main.svg) (PNG: [wiring-main.png](wiring-main.png)). The overview and the pin tables below are the S3 / classic ESP32 maps.

Status: pin maps approved by the user on 2026-10-19 and recorded in [pinout.md](pinout.md), which is the authoritative source if the two ever differ. Nothing here has been tested on hardware. Vision board pins are in pinout.md (UART1: Vision TX 42 → Main RX, Vision RX 41 ← Main TX).

Constraints applied (from CLAUDE.md): no GPIO 26–37 (flash/octal PSRAM), no GPIO 19/20 (USB), avoid strapping pins 0/3/45/46, ADC1 only (GPIO 1–10) if analog is needed. All ESP32 signals are 3.3 V.

## 1. System overview

```mermaid
flowchart LR
  subgraph PWR["Power (Phase 4; USB powered in Phase 1)"]
    BAT["2S Li-ion<br/>6.0-8.4 V"] --> BMS["2S BMS"]
    CHG["IP2326 charger<br/>8.4 V, charge only when OFF"] --> BMS
    BMS --> FUSE["Fuse 3 A"] --> SW["Switch"] --> INA["INA219<br/>high-side, 0x41"]
    INA --> BUCKL["Buck 5 V<br/>LOGIC rail"]
    INA --> BUCKS["Buck 5 V<br/>SERVO rail"]
  end

  subgraph MAIN["ESP32-S3 Main (DevKitC-1 N16R8)"]
    I2C["I2C GPIO8 SDA / GPIO9 SCL"]
    SPI["SPI GPIO10-14,16"]
    I2SIN["I2S in GPIO4,5,6"]
    I2SOUT["I2S out GPIO7,17,18"]
    TOUCH["GPIO1, 2, 42"]
    LED["GPIO47"]
    OE["GPIO38"]
    UART["UART1 GPIO40 RX / 41 TX"]
  end

  VISION["ESP32-S3 Vision<br/>Freenove CAM"]

  BUCKL -->|5 V| MAIN
  BUCKL -->|5 V| VISION
  BUCKS -->|5 V| PCA
  BUCKS -->|5 V + 1000 uF| LEDS

  I2C --- VL["VL53L0X 0x29"]
  I2C --- PCA["PCA9685 0x40"]
  I2C --- INA
  I2C --- IMU["MPU6050 0x68"]
  PCA --> SY["Servo yaw"]
  PCA --> SP["Servo pitch"]
  OE --> PCA
  SPI --> LCD["ST7789 display"]
  I2SIN --- MIC["INMP441"]
  I2SOUT --- AMP["MAX98357A"] --> SPK["3 W speaker"]
  TOUCH --- TT["3x TTP223"]
  LED --> SHIFT["Level shifter<br/>or 330 ohm"] --> LEDS["2x WS2812B ring"]
  VISION -->|"UART TX -> Main RX"| UART
```

## 2. Proposed Main board pin map: ESP32-S3 N16R8 variant

| Function | Signal | GPIO | Notes |
|---|---|---|---|
| I2C bus | SDA | 8 | Shared by VL53L0X, PCA9685, INA219, MPU6050. 3.3 V, pull-ups on modules (check not stacked too strongly) |
| | SCL | 9 | |
| Display ST7789 (SPI) | CS | 10 | |
| | MOSI (SDA/DIN) | 11 | |
| | SCLK | 12 | |
| | DC | 13 | |
| | RST | 14 | |
| | BL | 16 | Backlight, can be tied to 3.3 V instead |
| Mic INMP441 (I2S in) | SCK | 4 | L/R pin to GND (left channel) |
| | WS | 5 | |
| | SD | 6 | |
| Amp MAX98357A (I2S out) | BCLK | 7 | Amp powered from 5 V logic rail |
| | LRC | 17 | |
| | DIN | 18 | |
| Touch TTP223 | pad 1, 2, 3 | 1, 2, 42 | Digital outputs, 3.3 V supply |
| LED rings WS2812B | DIN | 47 | Via level shifter, or 330 ohm series and short wire |
| Servo driver | PCA9685 OE | 38 | Pull high to disable outputs (kill pin) |
| Vision link | UART1 RX | 40 | From Vision TX |
| | UART1 TX | 41 | To Vision RX |

Unused and reserved: GPIO 0, 3, 45, 46 (strapping), 19, 20 (USB), 26–37 (flash/PSRAM), 43/44 (UART0 console), 48 (onboard RGB LED). Battery voltage is read over I2C by the INA219, so no ADC pin is used; the optional divider backup (100 kΩ + 33 kΩ) would take one of GPIO 1–10, which are all allocated above, so it needs a re-plan if wanted.

## 2b. Proposed Main board pin map: classic ESP32 variant (ESP32-WROOM-32 DevKit)

Alternative Main board for builds that use the plain ESP32 module (30/38-pin DevKit, pinout as in the user's photo). Everything else in this file (power, I2C addresses, peripherals, Vision link) is identical; only the GPIO numbers differ, and the overview diagram's GPIO labels are the S3 ones.

Constraints applied: no GPIO 6–11 (internal flash), GPIO 34/35/36/39 are input-only and have no internal pull-up, avoid GPIO 12 (strapping, must be low at boot), avoid 0/2 (strapping and boot LED), GPIO 1/3 stay on the USB console. No ADC2 while WiFi is active; no analog pin is used.

| Function | Signal | GPIO | Notes |
|---|---|---|---|
| I2C bus | SDA | 21 | Default I2C pins |
| | SCL | 22 | |
| Display ST7789 (SPI, VSPI) | SCLK | 18 | |
| | MOSI (SDA/DIN) | 23 | |
| | CS | 5 | Strapping pin, but only affects boot while held low; OK for CS |
| | DC | 4 | |
| | RST | 15 | Strapping pin, pulled high at boot; OK for a reset line |
| | BL | n/a | Tie to 3.3 V (no pin left; add a pin or transistor later if dimming is wanted) |
| Mic INMP441 (I2S0 in) | SCK | 26 | L/R pin to GND |
| | WS | 25 | |
| | SD | 33 | |
| Amp MAX98357A (I2S1 out) | BCLK | 27 | |
| | LRC | 14 | Outputs a PWM burst at boot; amp SD pin should not be tied to a boot-time load (keep amp enabled by its own pull-up) |
| | DIN | 13 | |
| Touch TTP223 | pad 1, 2, 3 | 34, 35, 39 | Input-only pins suit the TTP223's push-pull output; no pull-up needed |
| LED rings WS2812B | DIN | 32 | Via level shifter, or 330 ohm series and short wire |
| Servo driver | PCA9685 OE | 19 | Pull high to disable outputs |
| Vision link | UART2 RX | 16 | From Vision TX |
| | UART2 TX | 17 | To Vision RX (fine on WROOM-32; GPIO 16/17 are PSRAM pins only on WROVER modules, so do not use a WROVER board with this map) |

Spare: GPIO 36 (input-only). Reserved: 0, 2, 12 (strapping), 1, 3 (console), 6–11 (flash).

Differences from the S3 build that affect the plan:
- **No PSRAM, less RAM.** Audio buffering and WebSocket streaming should still fit, but this has not been checked.
- **Wake word (decision D5).** ESP-SR wake-word support is built around the S3; on the classic ESP32 it may be unavailable or weaker. This is a risk for Phase 1 on this board. I have not changed D5; options are a push-to-talk/touch trigger or detecting the wake word on the backend.
- **Eye animation (30 fps target)** has not been measured on either board.
- Power is the same: 5 V from the logic rail into VIN. The Vision board stays an ESP32-S3.

## 3. Power wiring rules

- Battery path: cells → BMS (B−, BM, B+) → 3 A fuse → switch → INA219 (high side) → both bucks. Charger connects to the BMS charge input only; charge while the robot is switched off (decision D11).
- **Two separate 5 V rails:** logic (ESP32 Main, Vision, mic, amp, display, sensors, 3.3 V from the board regulator) and servo/LED (PCA9685 V+, servos, WS2812B). Tie **all grounds together at one point**.
- Capacitors: 1000 µF on the servo/LED rail near the PCA9685, 470 µF on the logic rail, 100 nF bypass at each module.
- PCA9685: VCC (logic) on 3.3 V, V+ (servo power) on the servo 5 V rail.
- Firmware safe-shutdown at 6.4 V battery. Do not use MAX17048 or BQ24074 (1S only).
- Before connecting cells, verify the IP2326 outputs 8.4 V with a multimeter.

## 4. I2C address map

| Device | Address |
|---|---|
| VL53L0X | 0x29 |
| PCA9685 | 0x40 (all-call 0x70) |
| INA219 | 0x41 (A0 jumper soldered) |
| MPU6050 | 0x68 (AD0 to GND) |

## 5. Not yet decided

- **Exact display model** (open question in PLAN.md); the SPI pins above assume a standard 7-pin ST7789 module.
- IMU interrupt, ToF XSHUT/INT, and touch-pad pin changes can be added once the user approves the base map.
