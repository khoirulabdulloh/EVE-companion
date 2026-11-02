# EVE Main board pin table (ESP32-C5-WIFI6-KIT N16R8)

Revision 2026-11-02. Taken from `firmware/main/src/pins.h` (env `eve_c5`); details and history are in [pinout.md](pinout.md). Diagram: [wiring-main-c5.png](wiring-main-c5.png).

Status key: **OK** = tested on hardware, **HOLD** = wired but parked, **not confirmed** = not checked on the C5 yet.

| GPIO | Connects to | Module pin | Status | Notes |
|---|---|---|---|---|
| 3 (S) | MAX98357A + INMP441 | BCLK / SCK | OK 2026-10-23 | One I2S bus shared by amp and mic |
| 0 | MAX98357A + INMP441 | LRC / WS | OK 2026-10-23 | |
| 2 (S) | MAX98357A | DIN | OK 2026-10-23 | Amp VIN on 5 V logic rail; SD, GAIN open |
| 1 | INMP441 | SD | OK 2026-10-23 | Mic VDD 3V3, L/R to GND |
| 6 | LCD ST7789V | SCLK (CLK) | HOLD | LCD parked 2026-10-27, OLED planned |
| 7 (S) | LCD ST7789V | MOSI (DIN) | HOLD | |
| 8 | LCD ST7789V | CS | HOLD | |
| 9 | LCD ST7789V | DC | HOLD | |
| 14 | LCD ST7789V | RST | HOLD | Moved from GPIO24 on 2026-11-02. Native USB D+, so the C5 USB port is unused; flash via USB-UART. Firmware holds it HIGH after reset pulse |
| 3V3 | LCD ST7789V | BL, VCC | HOLD | BL must not float |
| 10 | I2C bus | SDA | not confirmed | VL53L0X 0x29, PCA9685 0x40, INA219 0x41, MPU6050 0x68 |
| 26 (S) | I2C bus | SCL | not confirmed | |
| 23 | TTP223 touch | OUT | in use | Only touch pad; tap starts/ends a conversation |
| 27 (S) | WS2812B ring (24 LEDs) | DIN | OK 2026-10-26 | Via 330 Ω or level shifter; 5 V servo/LED rail; also drives onboard RGB |
| 4 | PCA9685 | OE | not confirmed | 10 kΩ pull-up to 3V3 (servos off at boot). CH0 yaw, CH1 pitch; servo direction not checked |
| 5 | Vision board | ← TX (GPIO42) | OK 2026-10-26 | UART1 RX |
| 25 (S) | Vision board | → RX (GPIO41) | OK 2026-10-26 | UART1 TX; common GND required |
| 24 | (spare) | | | Free again; candidate for touch pad 2 |
| 5V | 5 V logic buck | | | Main, Vision, amp |
| GND | star ground | | | |

Do not use: **GPIO15** (PSRAM chip select, crashes the board), 11/12 (USB-UART console), 13 (native USB D−), 28 (BOOT), VBAT (1S charger only). (S) = strapping pin. Spare: GPIO24. More inputs after that need an I2C expander.
