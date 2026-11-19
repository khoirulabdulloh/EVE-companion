// Main board pin map. Source of truth: hardware/pinout.md. Keep the two in sync.
#pragma once

#if defined(EVE_BOARD_C5)  // Waveshare ESP32-C5-WIFI6-KIT N16R8 (current Main board)
// One I2S peripheral: mic and amp share BCLK and WS (full duplex).
constexpr int PIN_I2C_SDA = 10;
constexpr int PIN_I2C_SCL = 26;
constexpr int PIN_TFT_CS = 8;
constexpr int PIN_TFT_MOSI = 7;
constexpr int PIN_TFT_SCLK = 6;
constexpr int PIN_TFT_DC = 9;
constexpr int PIN_TFT_RST = 14;  // native USB D+ (2026-11-02); flash and log via the USB-UART port only
constexpr int PIN_TFT_BL = -1;   // tied to 3.3 V
// OLED eyes (env eve_c5): software I2C on the old LCD DIN and CLK wires, so no rewiring is needed.
// As found on the robot 2026-11-03 (firmware tries both orders anyway): SDA on GPIO6, SCL on GPIO7.
constexpr int PIN_OLED_SDA = 6;
constexpr int PIN_OLED_SCL = 7;
constexpr int PIN_MIC_SCK = 3;
constexpr int PIN_MIC_WS = 0;
constexpr int PIN_MIC_SD = 1;
constexpr int PIN_AMP_BCLK = 3;
constexpr int PIN_AMP_LRC = 0;
constexpr int PIN_AMP_DIN = 2;
constexpr int PIN_TOUCH_1 = 23;
constexpr int PIN_TOUCH_2 = -1;  // GPIO24 is free again (display RST moved to 14); one pad for now
constexpr int PIN_TOUCH_3 = -1;  // GPIO15 is the in-package PSRAM chip select (MSPI CS1)
constexpr int PIN_LED_DATA = 27;  // also drives the onboard RGB LED
constexpr int PIN_SERVO_OE = 4;
constexpr int PIN_VISION_RX = 5;
constexpr int PIN_VISION_TX = 25;
// Display board (ESP32-WROOM + 2inch ST7789V LCD, firmware/display): one transmit-only wire to its RX2
// (GPIO16) plus GND, generated with RMT (display_link.cpp). GPIO8 was the old LCD CS, so the eve_c5_lcd build
// keeps it for the LCD and has no display link.
#if defined(EVE_DISPLAY_OLED)
constexpr int PIN_DISPLAY_TX = 8;
#else
constexpr int PIN_DISPLAY_TX = -1;
#endif

#elif defined(EVE_BOARD_S3)  // Variant A: ESP32-S3 N16R8
constexpr int PIN_I2C_SDA = 8;
constexpr int PIN_I2C_SCL = 9;
constexpr int PIN_TFT_CS = 10;
constexpr int PIN_TFT_MOSI = 11;
constexpr int PIN_TFT_SCLK = 12;
constexpr int PIN_TFT_DC = 13;
constexpr int PIN_TFT_RST = 14;
constexpr int PIN_TFT_BL = 16;
constexpr int PIN_MIC_SCK = 4;
constexpr int PIN_MIC_WS = 5;
constexpr int PIN_MIC_SD = 6;
constexpr int PIN_AMP_BCLK = 7;
constexpr int PIN_AMP_LRC = 17;
constexpr int PIN_AMP_DIN = 18;
constexpr int PIN_TOUCH_1 = 1;
constexpr int PIN_TOUCH_2 = 2;
constexpr int PIN_TOUCH_3 = 42;
constexpr int PIN_LED_DATA = 47;
constexpr int PIN_SERVO_OE = 38;
constexpr int PIN_VISION_RX = 40;
constexpr int PIN_VISION_TX = 41;
constexpr int PIN_DISPLAY_TX = -1;

#elif defined(EVE_BOARD_ESP32)  // Variant B: classic ESP32-WROOM-32
constexpr int PIN_I2C_SDA = 21;
constexpr int PIN_I2C_SCL = 22;
constexpr int PIN_TFT_CS = 5;
constexpr int PIN_TFT_MOSI = 23;
constexpr int PIN_TFT_SCLK = 18;
constexpr int PIN_TFT_DC = 4;
constexpr int PIN_TFT_RST = 15;
constexpr int PIN_TFT_BL = -1;  // tied to 3.3 V
constexpr int PIN_MIC_SCK = 26;
constexpr int PIN_MIC_WS = 25;
constexpr int PIN_MIC_SD = 33;
constexpr int PIN_AMP_BCLK = 27;
constexpr int PIN_AMP_LRC = 14;
constexpr int PIN_AMP_DIN = 13;
constexpr int PIN_TOUCH_1 = 34;
constexpr int PIN_TOUCH_2 = 35;
constexpr int PIN_TOUCH_3 = 39;
constexpr int PIN_LED_DATA = 32;
constexpr int PIN_SERVO_OE = 19;
constexpr int PIN_VISION_RX = 16;
constexpr int PIN_VISION_TX = 17;
constexpr int PIN_DISPLAY_TX = -1;

#else
#error "Select a board environment: eve_c5, eve_s3 or eve_esp32"
#endif
