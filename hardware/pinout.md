# NOVA — Main Board Pinout

Authoritative pin assignments for the Main board, approved by the user on 2026-10-19. Two Main board variants are supported; build and wire one of them. System-level wiring, power rules and the I2C address map are in [wiring.md](wiring.md).

Display: 2" ST7789V module, 240x320, mounted landscape (firmware uses rotation 1).

Vision board (Freenove ESP32-S3-WROOM CAM) pins are at the end of this file. Not tested on hardware.

## Variant A: ESP32-S3 N16R8 (DevKitC-1)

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

## Variant B: classic ESP32 (ESP32-WROOM-32 DevKit)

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

## Vision board: Freenove ESP32-S3-WROOM CAM

The unit on hand reports 8 MB flash, 8 MB octal PSRAM and an OV3660 camera.

Camera and SD pins are fixed by the board; they are taken from Freenove's own sketches (`camera_pins.h`, model `CAMERA_MODEL_ESP32S3_EYE`, and the SDMMC example). The UART link pins were proposed on 2026-10-19 and the user approved the plan; check them against the board's silkscreen before wiring. Not tested on hardware.

| Function | Signal | GPIO | Notes |
|---|---|---|---|
| Camera (fixed) | XCLK / SIOD / SIOC | 15 / 4 / 5 | SCCB (I2C) to the sensor |
| | D0–D7 (Y2–Y9) | 11, 9, 8, 10, 12, 18, 17, 16 | |
| | VSYNC / HREF / PCLK | 6 / 7 / 13 | |
| SD card (fixed, unused) | CMD / CLK / D0 | 38 / 39 / 40 | Not used by the firmware; faces are stored in flash |
| Link to Main | UART1 TX | 42 | To Main RX (Variant A GPIO 40, Variant B GPIO 16) |
| | UART1 RX | 41 | From Main TX (Variant A GPIO 41, Variant B GPIO 17) |
| USB-OTG port | D− / D+ | 19 / 20 | USB webcam (UVC) |
| Onboard RGB LED | WS2812 | 48 | Not used yet |

Common ground between the two boards is required. Reserved: 0, 3, 45, 46 (strapping), 26–37 (flash/PSRAM), 43/44 (UART0 via the CH343 USB-UART port: flashing and logs).
