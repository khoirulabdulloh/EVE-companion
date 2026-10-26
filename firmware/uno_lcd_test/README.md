# Uno LCD test

Checks the eye display (2" ST7789V, 240x320) on its own with an Arduino Uno, to separate display or wiring faults from the ESP32-C5 Main board. Not part of the robot firmware.

## Wiring

Pin names as printed on the Waveshare 2inch LCD module. That module has its own 3.3 V regulator and level shifting, so it runs from the Uno's 5 V and 5 V logic.

```
LCD module        Arduino Uno
----------        -----------
VCC  ───────────  5V
GND  ───────────  GND
DIN  ───────────  D11  (MOSI)
CLK  ───────────  D13  (SCK)
CS   ───────────  D10
DC   ───────────  D7
RST  ───────────  D8
BL   ───────────  D9   (backlight, driven high)
```

Env `uno_no_rst_bl` wires the display like the C5 Main board, where neither RST nor BL is driven: unplug RST from D8 and connect it to VCC through a 10 kΩ resistor (the driver then sends only a software reset), and move BL from D9 to VCC. Flash it with `pio run -e uno_no_rst_bl -t upload --upload-port COM16`.

A bare ST7789 board without a regulator and level shifter (often labelled SCL/SDA instead of CLK/DIN) is 3.3 V only: power it from the Uno's 3.3V pin and put a divider on each signal line (DIN, CLK, CS, DC, RST), for example 1 kΩ from the Uno pin to the LCD pin and 2 kΩ from the LCD pin to GND. Connecting 5 V signals straight to such a board can damage it.

## Build, flash, test

```powershell
$env:PLATFORMIO_CORE_DIR='C:\pio'; $env:PLATFORMIO_LIBDEPS_DIR='C:\pio\libdeps'; $env:PLATFORMIO_BUILD_DIR='C:\pio\build'
pio run -e uno -t upload --upload-port COM16
pio device monitor -p COM16 -b 115200
```

At boot the screen shows solid red, green, blue, white and black (1 s each), then a text screen with a magenta border around the full 320x240 area and red, green and blue circles. Serial keys: `c` repeats the test, `p` answers `pong`, `r` re-initializes the display.

The module has no data line back to the Uno, so the test cannot read the display: the Uno's serial replies show the Uno side works, and the colors on the screen show the display side works.

| What you see | Likely cause |
|---|---|
| Colors and text as described | Display and wiring are fine |
| Backlight on, screen stays black or white | DIN, CLK, CS or DC swapped or loose; RST not connected |
| Colors inverted (red shows cyan) | Panel variant; the colors are still a pass for wiring |
| Image shifted or partly garbage | Wrong panel size; the test assumes 240x320 |
| No backlight | VCC, GND or BL |
