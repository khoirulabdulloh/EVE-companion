// ST7789V display test on an Arduino Uno: checks the module and its wiring on their own.
// At boot and on serial key c: solid red, green, blue, white, black, then a text screen.
// Serial key p = ping (the Uno answers "pong"), r = re-initialize the display.
// The ST7789 module has no MISO line, so "communication" is checked by eye (colors appear)
// plus the Uno's serial replies.
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <SPI.h>

// Hardware SPI: MOSI (DIN) = D11, SCK (CLK) = D13.
constexpr int kPinCs = 10;
constexpr int kPinDc = 7;
// Build env uno_no_rst_bl wires the display like the C5 Main board: RST pulled up (software reset only)
// and BL tied to VCC, so the Uno drives neither.
#ifdef NO_RST_BL
constexpr int kPinRst = -1;
constexpr int kPinBl = -1;
#else
constexpr int kPinRst = 8;
constexpr int kPinBl = 9;
#endif

Adafruit_ST7789 tft(kPinCs, kPinDc, kPinRst);

void initDisplay() {
  if (kPinBl >= 0) {
    pinMode(kPinBl, OUTPUT);
    digitalWrite(kPinBl, HIGH);  // backlight on
  }
  tft.init(240, 320);
  tft.setSPISpeed(8000000);    // Uno maximum (16 MHz / 2)
  tft.setRotation(1);          // landscape, as on the robot
  Serial.println(kPinRst < 0 ? F("lcd: init done (240x320, rotation 1, no RST/BL control)")
                             : F("lcd: init done (240x320, rotation 1)"));
}

void colorTest() {
  const uint16_t colors[] = {ST77XX_RED, ST77XX_GREEN, ST77XX_BLUE, ST77XX_WHITE, ST77XX_BLACK};
  const char* const names[] = {"red", "green", "blue", "white", "black"};
  for (int i = 0; i < 5; i++) {
    const uint32_t t0 = millis();
    tft.fillScreen(colors[i]);
    Serial.print(F("lcd: "));
    Serial.print(names[i]);
    Serial.print(F(" ("));
    Serial.print(millis() - t0);
    Serial.println(F(" ms)"));
    delay(1000);
  }
  tft.setTextColor(ST77XX_YELLOW);
  tft.setTextSize(3);
  tft.setCursor(20, 40);
  tft.println(F("EVE LCD test"));
  tft.setTextSize(2);
  tft.setTextColor(ST77XX_CYAN);
  tft.setCursor(20, 100);
  tft.println(F("Arduino Uno + ST7789"));
  tft.drawRect(0, 0, 320, 240, ST77XX_MAGENTA);  // a border shows the full 320x240 area
  tft.fillCircle(80, 180, 30, ST77XX_RED);
  tft.fillCircle(160, 180, 30, ST77XX_GREEN);
  tft.fillCircle(240, 180, 30, ST77XX_BLUE);
  Serial.println(F("lcd: text screen, test done"));
}

void setup() {
  Serial.begin(115200);
  Serial.println(F("EVE Uno LCD test | keys: c colors, p ping, r re-init"));
  initDisplay();
  colorTest();
}

void loop() {
  if (!Serial.available()) return;
  switch (Serial.read()) {
    case 'c': colorTest(); break;
    case 'p': Serial.println(F("pong")); break;
    case 'r': initDisplay(); break;
    default: break;
  }
}
