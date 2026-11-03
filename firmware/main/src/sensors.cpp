#include "sensors.h"

#include <Arduino.h>
#include <VL53L0X.h>
#include <Wire.h>

#include "console.h"
#include "pins.h"

namespace {
constexpr uint8_t kMpuAddr = 0x68;
constexpr uint8_t kTofAddr = 0x29;
constexpr uint8_t kInaAddr = 0x41;  // A0 jumper soldered; 0x40 is the PCA9685
constexpr float kShuntOhms = 0.1f;

VL53L0X tof;
bool mpuOk = false, tofOk = false;
int inaAddr = -1;

bool present(uint8_t addr) {
  Wire.beginTransmission(addr);
  return Wire.endTransmission() == 0;
}

void writeReg8(uint8_t addr, uint8_t reg, uint8_t value) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  Wire.write(value);
  Wire.endTransmission();
}

bool readRegs(uint8_t addr, uint8_t reg, uint8_t* out, size_t len) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(addr, len) != len) return false;
  for (size_t i = 0; i < len; i++) out[i] = Wire.read();
  return true;
}

int readReg16(uint8_t addr, uint8_t reg) {  // big-endian; -1 on error
  uint8_t b[2];
  return readRegs(addr, reg, b, 2) ? (b[0] << 8) | b[1] : -1;
}

// INA219 config register reads 0x399F after power-up; tells it apart from a PCA9685 at 0x40.
bool isIna219(uint8_t addr) { return present(addr) && readReg16(addr, 0x00) == 0x399F; }
}  // namespace

namespace sensors {

void begin() {
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, 100000);
  mpuOk = tofOk = false;  // begin() may run again as a rescan
  inaAddr = -1;
  Console.print("I2C scan:");
  int found = 0;
  for (uint8_t a = 1; a < 127; a++) {
    if (present(a)) {
      Console.printf(" 0x%02X", a);
      found++;
    }
  }
  Console.printf(" (%d device%s)\n", found, found == 1 ? "" : "s");

  if (present(kMpuAddr)) {
    uint8_t who = 0;
    readRegs(kMpuAddr, 0x75, &who, 1);
    writeReg8(kMpuAddr, 0x6B, 0x00);  // wake up, internal clock
    mpuOk = true;
    Console.printf("MPU6050: WHO_AM_I 0x%02X%s\n", who, who == 0x68 ? "" : " (not 0x68: clone chip?)");
  } else {
    Console.println("MPU6050: not found at 0x68");
  }

  tof.setTimeout(100);
  tofOk = present(kTofAddr) && tof.init();
  if (tofOk) {
    tof.startContinuous();
    Console.println("VL53L0X: ok");
  } else {
    Console.println("VL53L0X: not found or init failed at 0x29");
  }

  if (isIna219(kInaAddr)) {
    inaAddr = kInaAddr;
  } else if (isIna219(0x40)) {
    inaAddr = 0x40;
    Console.println("INA219: found at 0x40, expected 0x41 (solder A0 before adding the PCA9685)");
  }
  Console.println(inaAddr >= 0 ? "INA219: ok" : "INA219: not found at 0x41 or 0x40");
}

Readings read() {
  Readings r;
  uint8_t b[14];
  if (mpuOk && readRegs(kMpuAddr, 0x3B, b, 14)) {
    auto v = [&](int i) { return int16_t((b[i] << 8) | b[i + 1]); };
    // Default ranges: +-2 g (16384 LSB/g), +-250 dps (131 LSB/dps).
    for (int i = 0; i < 3; i++) {
      r.accG[i] = v(2 * i) / 16384.0f;
      r.gyroDps[i] = v(8 + 2 * i) / 131.0f;
    }
    r.imu = true;
  }
  if (tofOk) {
    const uint16_t mm = tof.readRangeContinuousMillimeters();
    r.tof = true;
    r.distanceMm = (tof.timeoutOccurred() || mm >= 8190) ? -1 : mm;
  }
  if (inaAddr >= 0) {
    const int bus = readReg16(inaAddr, 0x02);
    const int shunt = readReg16(inaAddr, 0x01);
    if (bus >= 0 && shunt >= 0) {
      r.busVolts = (bus >> 3) * 0.004f;                       // 4 mV per bit
      r.currentMa = int16_t(shunt) * 0.01f / kShuntOhms;      // 10 uV per bit
      r.power = true;
    }
  }
  return r;
}

void print() {
  const Readings r = read();
  if (r.imu) {
    Console.printf("acc g %.2f %.2f %.2f | gyro dps %.1f %.1f %.1f | ", r.accG[0], r.accG[1], r.accG[2], r.gyroDps[0],
                  r.gyroDps[1], r.gyroDps[2]);
  }
  if (r.tof) {
    if (r.distanceMm < 0) {
      Console.print("tof out of range | ");
    } else {
      Console.printf("tof %d mm | ", r.distanceMm);
    }
  }
  if (r.power) Console.printf("bus %.2f V, current %.0f mA", r.busVolts, r.currentMa);
  Console.println();
}

}  // namespace sensors
