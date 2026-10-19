// Main board pin map. Source of truth: hardware/pinout.md. Keep the two in sync.
#pragma once

#if defined(NOVA_BOARD_S3)  // Variant A: ESP32-S3 N16R8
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

#elif defined(NOVA_BOARD_ESP32)  // Variant B: classic ESP32-WROOM-32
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

#else
#error "Select a board environment: nova_s3 or nova_esp32"
#endif
