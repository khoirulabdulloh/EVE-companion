// Display board pin map (ESP32-WROOM-32 DevKit). Keep in sync with
// hardware/pinout.md, section "Display board".
//
// Avoided: GPIO 6-11 (module flash), strapping pins 0, 2, 5, 12, 15,
// input-only 34-39. SCLK 18 and MOSI 23 are the VSPI native (IO_MUX) pins,
// so 40 MHz SPI works without the GPIO matrix limit.
// LCD wired directly at 3.3 V: no level shifter (the HW-221 caused the
// corruption on the old Main wiring).
#pragma once

constexpr int PIN_LCD_SCLK = 18;  // LCD CLK
constexpr int PIN_LCD_MOSI = 23;  // LCD DIN
constexpr int PIN_LCD_CS = 22;
constexpr int PIN_LCD_DC = 21;
constexpr int PIN_LCD_RST = 4;
constexpr int PIN_LCD_BL = 19;    // backlight, PWM

// Link from Main: UART2. RX is the only wire needed (plus GND).
constexpr int PIN_LINK_RX = 16;   // <- Main GPIO8
constexpr int PIN_LINK_TX = 17;   // -> not connected (reserved for a reply channel)
