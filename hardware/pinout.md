# EVE — Main Board Pinout

Authoritative pin assignments for the Main board. The current Main board is the Waveshare ESP32-C5-WIFI6-KIT (first section). The ESP32-S3 and classic ESP32 maps approved on 2026-10-19 follow for reference. System-level wiring, power rules and the I2C address map are in [wiring.md](wiring.md).

Display: one 1.3" OLED, 128x64, address 0x3C, on the shared sensor I2C bus (SDA GPIO10, SCL GPIO26; working 2026-11-03, firmware 0.6.3). Software I2C on the old LCD wires GPIO6/7 is still a firmware fallback but did not work on the robot (GPIO6 idled low). Both eyes on the one screen (user decision 2026-11-03, firmware env `eve_c5`). The old 2" ST7789V LCD (240x320, landscape) is still supported by env `eve_c5_lcd`.

LCD display board (added 2026-11-19, firmware 0.8.8): the 2" ST7789V LCD now sits on its own ESP32-WROOM-32 (firmware/display), wired directly at 3.3 V with no level shifter. Main drives it over one transmit-only wire, GPIO8 to the WROOM's GPIO16 (UART2 RX), plus GND. See "Display board" below. The OLED stays on the sensor bus beside it.

Vision board (Freenove ESP32-S3-WROOM CAM) pins are at the end of this file. Not tested on hardware.

## Current Main board: Waveshare ESP32-C5-WIFI6-KIT (N16R8)

The Main board is the Waveshare ESP32-C5-WIFI6-KIT (PLAN.md D14, user decision 2026-10-21). Pin map approved by the user on 2026-10-21 (firmware env `eve_c5`), last revised 2026-11-02 to match `firmware/main/src/pins.h`. Tested on hardware: I2S speaker and mic (2026-10-23), WS2812 ring and Vision link (2026-10-26). The SPI LCD is on hold since 2026-10-27 (OLED planned). Diagram: [wiring-main-c5.svg](wiring-main-c5.svg) (PNG: [wiring-main-c5.png](wiring-main-c5.png)). Header order is from Waveshare's pinout image; check the silkscreen before wiring.

Constraints applied: GPIO 16–22 are flash/PSRAM (not on the header); GPIO15 is on the header but is the PSRAM chip select on N16R8 modules, so it is unusable; 13/14 are USB (native port); 11/12 are UART0 (USB-UART port: flashing and logs); 28 is BOOT (strapping, must be high at boot) and is left free. Strapping pins 2, 3, 7, 25, 26, 27 only matter at reset (only GPIO28 sets the boot mode), so they carry ESP outputs or pulled-up lines only, never a sensor output. The C5 has one I2S peripheral, so mic and amp share BCLK and WS in full-duplex mode. SPI SCLK/MOSI use the IO MUX pins (6/7) so the display can run above 40 MHz.

| Function | Signal | GPIO | Notes |
|---|---|---|---|
| I2S (shared) | BCLK | 3 | Strapping; to INMP441 SCK and MAX98357A BCLK |
| | WS | 0 | To INMP441 WS and MAX98357A LRC |
| | DOUT | 2 | Strapping; to MAX98357A DIN |
| | DIN | 1 | From INMP441 SD. INMP441 L/R to GND |
| Display OLED 1.3" | SDA / SCL | 10 / 26 | On the sensor I2C bus at 0x3C (working 2026-11-03, firmware 0.6.3). Fallback below not used |
| Display OLED fallback (software I2C) | SDA / SCL | 6 / 7 | The old LCD wires, bit-banged open drain; did not work on the robot (2026-11-03: GPIO6 idled low, which looked like an ACK at every address), the firmware tries both orders (user request 2026-11-03: no rewiring). Address 0x3C, not on the sensor bus. VCC to 3V3, GND. No level shifter (bypass the HW-221). Env `eve_c5` (firmware 0.6.0) |
| Display ST7789 (SPI), REPLACED by the OLED | SCLK | 6 | Env `eve_c5_lcd` only. 2026-11-03: the module was wired through an HW-221 (TXS0108E) level shifter, which explains why only slow bit-bang (~41 kHz) drew; without it the module did not draw at all. Pins 6, 7, 8, 9, 14 are free with the OLED build |
| | MOSI (SDA/DIN) | 7 | Strapping; output only |
| | CS | 8 | |
| | DC | 9 | |
| | RST | 14 | Firmware pulses it low at init, then holds it HIGH as an output (a released line picked up SPI crosstalk, 2026-10-27); the 10 kΩ pull-up to 3V3 is optional. User decision 2026-11-02: moved from GPIO24 to GPIO14 (native USB D+), so the C5 USB port can no longer be used; flash and log via the USB-UART port. GPIO24 is spare again |
| | BL | n/a | Tie to 3V3 (must not float) |
| I2C bus | SDA | 10 | VL53L0X 0x29, OLED 0x3C, PCA9685 0x40, INA219 0x41, MPU6050 0x68 |
| | SCL | 26 | Strapping; pulled up, which is safe |
| Touch TTP223 | pad 1, 2, 3 | 23, (none), (none) | Digital outputs, 3.3 V supply. Pad 3 was on GPIO15, which is the in-package PSRAM chip select (MSPI CS1) on the N16R8: driving it crashed the board on 2026-10-22. User decision 2026-10-22: two pads for now. User decision 2026-10-26: one pad (GPIO23, starts/ends a conversation), GPIO24 moved to display RST; the WiFi setup page opens from serial `n` or by itself when WiFi is not up. More pads can come later via an I2C GPIO expander |
| LED ring WS2812B | DIN | 27 | 24-LED ring, tested 2026-10-26. Shared with the onboard RGB LED, which mirrors the first pixel. Via level shifter, or 330 Ω series. Powered from the 5 V servo/LED rail; firmware caps brightness at 50% |
| Servo driver | PCA9685 OE | 4 | Add 10 kΩ pull-up to 3V3 so servos stay off during boot |
| | PCA9685 channels | n/a | CH0 = head yaw, CH1 = head pitch (firmware `servos.h`) |
| Vision link | UART1 RX | 5 | From Vision TX (GPIO42) |
| | UART1 TX | 25 | Strapping; to Vision RX (GPIO41) |
| Display board link | TX (RMT, 115200 8N1) | 8 | To the WROOM display board GPIO16 (UART2 RX); common GND required. Transmit only: the C5 has just two UARTs (UART0 console, UART1 Vision), so the bytes are generated by the RMT peripheral (the LED ring uses the other RMT channel). Env `eve_c5` only; `eve_c5_lcd` keeps GPIO8 as LCD CS. Added 2026-11-19 |

Spare: 24 (touch pad 2 candidate), 6, 7, 9, 14 (old LCD pins; GPIO6 idled low on the robot, so check it before use). Never use: 15 (PSRAM chip select). Reserved: 11, 12 (console), 13 (USB D−; 14 is now LCD RST, so the native USB port is out of use). 28 (BOOT). Power: 5 V logic rail into the 5V pin; leave VBAT open (onboard charger is 1S only). No ADC pin is used.

## Display board: ESP32-WROOM-32 DevKit + Waveshare 2" LCD (ST7789V)

Added 2026-11-19 (firmware `firmware/display`, env `eve_display`, version 0.1.0). The LCD (240x320, used landscape 320x240) is wired straight to the WROOM at 3.3 V: no HW-221 or other level shifter (that shifter caused the corrupt SPI on the old Main wiring). Not tested on hardware yet. Diagram: [wiring-display.svg](wiring-display.svg) (PNG: [wiring-display.png](wiring-display.png)).

Constraints applied: no GPIO 6-11 (module flash), no strapping pins 0, 2, 5, 12, 15, no input-only 34-39. SCLK 18 and MOSI 23 are the VSPI IO_MUX pins, so 40 MHz SPI works. Do not use a WROVER board (GPIO 16/17 are its PSRAM pins).

| Function | Signal | WROOM GPIO | Notes |
|---|---|---|---|
| LCD | VCC | 3V3 | Module logic at 3.3 V |
| | GND | GND | |
| | DIN (MOSI) | 23 | |
| | CLK (SCLK) | 18 | |
| | CS | 22 | |
| | DC | 21 | |
| | RST | 4 | |
| | BL | 19 | PWM backlight (dims to 12 % while EVE sleeps) |
| Link from Main | UART2 RX | 16 | From Main C5 GPIO8 |
| | UART2 TX | 17 | Not connected (reserved for a reply channel) |
| | GND | GND | Common ground with Main |
| Power | 5V / VIN | 5V | From the 5 V logic buck |

Protocol (115200 8N1, one ASCII command per line, see `firmware/display/src/protocol.h`): `FACE:<neutral|happy|sad|sleepy|confused|cool|crying|tasty|curious>`, `TALK:1|0`, `TEXT:<caption>`, `SLEEP`, `WAKE`, `LOOK:x,y`, `BRIGHT:0..100`, `PING`. Main resends its state every second as a heartbeat; after 5 s without a line the display shows a red dot in the top right corner. Test from the dashboard with `#lcd FACE:happy` (Main pauses its own updates for 10 s), or type the same lines into the WROOM's USB serial monitor (plus `demo`, `bars`, `rot 0..3`, `bgr 0|1`, `inv 0|1`, `spi <MHz>`, `info`).

## Previous Main board options

The two maps below were approved on 2026-10-19 for the ESP32-S3 DevKitC-1 and the classic ESP32. They are kept for reference; the Vision link pins on the Vision side are unchanged.

### Variant A: ESP32-S3 N16R8 (DevKitC-1)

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

### Variant B: classic ESP32 (ESP32-WROOM-32 DevKit)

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
| SD card (fixed) | CMD / CLK / D0 | 38 / 39 / 40 | SDMMC 1-bit. Face store since firmware 0.5.0 (`/sd/eve/faces.bin`, card must be FAT32); without a card the faces stay in the flash `storage` partition |
| Link to Main | UART1 TX | 42 | To Main RX (C5 GPIO 5; Variant A GPIO 40, Variant B GPIO 16) |
| | UART1 RX | 41 | From Main TX (C5 GPIO 25; Variant A GPIO 41, Variant B GPIO 17) |
| USB-OTG port | D− / D+ | 19 / 20 | USB webcam (UVC) |
| Onboard RGB LED | WS2812 | 48 | Not used yet |

Common ground between the two boards is required. Reserved: 0, 3, 45, 46 (strapping), 26–37 (flash/PSRAM), 43/44 (UART0 via the CH343 USB-UART port: flashing and logs).
