// 1.3" SH1106 OLED (128x64, monochrome) over a bit-banged (software) I2C on any two GPIOs.
// The C5 has one hardware I2C controller and the sensors use it, so the OLED gets its own two pins
// (the old LCD DIN and CLK wires). Drawing goes into a 1 KB frame buffer through Adafruit GFX;
// display() sends the whole buffer (about 30 ms).
#pragma once

#include <Adafruit_GFX.h>
#include <Wire.h>

constexpr uint16_t OLED_BLACK = 0;
constexpr uint16_t OLED_WHITE = 1;

class SoftOled : public Adafruit_GFX {
 public:
  // sdaPin/sclPin: the software I2C pins. wire: a hardware I2C bus (already started) that is tried
  // first, so the OLED can also sit on the sensor bus; nullptr = software I2C only.
  SoftOled(int sdaPin, int sclPin, uint8_t addr = 0x3C, TwoWire* wire = nullptr);
  // Looks for the panel at 0x3C and 0x3D: first on the hardware bus, then on the software pins in both
  // orders (a swapped SDA/SCL pair is a common wiring slip), skipping an order whose lines idle low.
  // Then initializes the panel. False if nothing answers.
  bool begin();
  bool onHardwareBus() const { return useWire_; }
  // Bus check for the serial `o` command: line levels while released (1 = pull-up present) and every
  // address that answers, for one pin order. Fills up to maxFound addresses, returns how many answered.
  int scan(int sdaPin, int sclPin, bool& sdaHigh, bool& sclHigh, uint8_t* found, int maxFound);
  int sdaPin() const { return sda_; }
  int sclPin() const { return scl_; }
  uint8_t address() const { return addr_; }
  // Sends the panel init for an SH1106 (default) or an SSD1306 controller. begin() uses SH1106.
  bool initPanel(bool ssd1306);
  bool isSsd1306() const { return ssd1306_; }
  void display() { sendFrame(); }  // sends the frame buffer
  bool sendFrame();               // same, false if the panel did not answer
  void clearDisplay();            // clears the frame buffer (call display() to show it)
  void setContrast(uint8_t level);
  void drawPixel(int16_t x, int16_t y, uint16_t color) override;
  void fillScreen(uint16_t color) override;

 private:
  void usePins(int sdaPin, int sclPin);
  bool probe(uint8_t addr);       // true if a device ACKs its address
  void sda(bool high);
  void scl(bool high);
  void start();
  void stop();
  bool writeByte(uint8_t b);      // true on ACK
  bool commands(const uint8_t* cmds, int len);
  void clearRam();                // all 132 columns, including the ones the panel does not show

  TwoWire* wire_;
  bool useWire_ = false;
  int sda_, scl_;
  uint8_t addr_;
  bool ssd1306_ = false;
  int columnOffset_ = 2;
  uint8_t buffer_[128 * 64 / 8] = {};
};
