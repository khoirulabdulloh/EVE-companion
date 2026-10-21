# EVE — Parts List (Bill of Materials)

Prices are rough estimates in AED (UAE retailers/AliExpress) and will vary. Status: ☐ to buy · ☑ owned.

## 1. Controllers

| Status | Part | Model / Spec | Qty | ~AED | Phase |
|---|---|---|---|---|---|
| ☐ | Main controller | Waveshare ESP32-C5-WIFI6-KIT-**N16R8** (16 MB flash, 8 MB PSRAM, dual-band WiFi 6) | 1 | 45 | 1 |
| ☐ | Vision controller | Freenove ESP32-S3-WROOM CAM, N16R8, OV2640 | 1 | 70 | 3 |

## 2. Display, audio, lighting

| Status | Part | Model / Spec | Qty | ~AED | Phase |
|---|---|---|---|---|---|
| ☐ | Eye display | Waveshare ST7789 SPI LCD (2" 240×320 recommended; confirm model) | 1 | 50 | 1 |
| ☐ | Microphone | INMP441 (I2S MEMS) | 1 | 15 | 1 |
| ☐ | Audio amplifier | MAX98357A (I2S, 3 W) | 1 | 15 | 1 |
| ☐ | Speaker | 3 W, 4 Ω, 28–40 mm | 1 | 15 | 1 |
| ☐ | LED rings | WS2812B ring, 8–12 LEDs | 2 | 20 | 2 |
| ☐ | Level shifter | 74AHCT125 / 74HCT245 (or 330 Ω series resistor + short wire) | 1 | 10 | 2 |

## 3. Sensors and actuators

| Status | Part | Model / Spec | Qty | ~AED | Phase |
|---|---|---|---|---|---|
| ☐ | Servo controller | PCA9685, 16-channel, I2C | 1 | 15 | 2 |
| ☐ | Servos | SG90 / MG90S **metal gear** (head yaw, pitch) | 2 | 30 | 2 |
| ☐ | Touch sensors | TTP223 capacitive | 3 | 10 | 2 |
| ☐ | Proximity | VL53L0X ToF (I2C) | 1 | 20 | 2 |
| ☐ | IMU | MPU6050 / GY-521 (shake, pick-up, fall) | 1 | 12 | 2 |
| ☐ | Power monitor | INA219 (I2C, 26 V bus, ±3.2 A with 0.1 Ω shunt) | 1 | 15 | 4 |
| ☐ | Neck bearing | Small turntable / bearing for yaw axis | 1 | 15 | 2 |

## 4. Power (2S Li-ion)

| Status | Part | Model / Spec | Qty | ~AED | Phase |
|---|---|---|---|---|---|
| ☐ | Cells | 18650 **protected**, ~3000 mAh, matched pair (2S1P). Alternative: 2S LiPo 2500–3000 mAh | 2 | 60 | 4 |
| ☐ | Cell holder | 2× 18650, series | 1 | 10 | 4 |
| ☐ | BMS | 2S with B+/B−/BM/P+/P− terminals; check current rating and balancing | 1 | 15 | 4 |
| ☐ | Charger | IP2326 Type-C 2/3S module (set 2S; verify 8.4 V output) | 1 | 25 | 4 |
| ☐ | Buck converter (logic) | 5 V, 3 A, input range must cover 6–8.4 V | 1 | 25 | 4 |
| ☐ | Buck converter (servos) | 5 V, 3 A, separate rail | 1 | 25 | 4 |
| ☐ | Switch + fuse | Slide/rocker switch, 3 A fuse or PTC | 1 | 10 | 4 |
| ☐ | Capacitors | 1000 µF (servo and LED rails), 470 µF (logic), 100 nF bypass | set | 10 | 2 |
| ☐ | Voltage divider | 100 kΩ + 33 kΩ + 100 nF (ADC backup reading) | set | 2 | 4 |

## 5. Misc and enclosure

| Status | Part | Model / Spec | Qty | ~AED | Phase |
|---|---|---|---|---|---|
| ☐ | Prototyping | Breadboard, perfboard/PCB, headers, JST connectors, wires | set | 40 | 1 |
| ☐ | Hardware | M2/M3 screws, standoffs, flexible neck wiring | set | 20 | 2 |
| ☐ | Filament | PLA/PETG, ~500 g for shells (if you own a printer) | 1 | 50–100 | 4 |

## Cost summary

| Scope | ~AED |
|---|---|
| Parts total (excluding filament) | ~600 |
| With filament | ~650–700 |
| **Phase 1 only** (Main, display, mic, amp, speaker, breadboard/wires) | ~160 |

Estimates are rounded; actual prices differ by supplier and shipping.

## I2C address map (Main board)

| Device | Address | Note |
|---|---|---|
| VL53L0X | 0x29 | |
| PCA9685 | 0x40 | Also responds to all-call 0x70 |
| INA219 | 0x41 | Solder the A0 jumper (default 0x40 conflicts with PCA9685) |
| MPU6050 | 0x68 | AD0 to GND |

## Purchase notes

- **Vision board (ESP32-S3):** confirm **N16R8** (octal PSRAM). Lower PSRAM variants are not suitable for face recognition.
- **Main board (ESP32-C5):** take the N16R8 (16 MB flash) or N32R8; expression images need the 16 MB flash (D12). Price is the old S3 estimate; update when bought.
- **Do not buy:** MAX17048 and BQ24074 (1S only), MG996R servos (too large/noisy), MT3608 boost modules.
- **BMS:** if the listing does not explicitly say "balance", assume there is none. Use matched cells.
- **INA219 vs INA226:** INA226 with a 0.1 Ω shunt saturates at about 0.8 A; use INA219 or change the shunt.
- **IP2326 charger:** the 2S/3S jumper pad should be **left open** for 2S (the 3S pad is bridged in the product photo). Verify with a multimeter before connecting cells. Use a 5 V / 3 A capable USB-C source.
- **MPU6050:** some GY-521 modules carry clone chips with a different WHO_AM_I; the driver may need adjusting.
- **Li-ion safety:** buy protected cells from reputable sellers; never mix old and new cells.
