// I2C bring-up: bus scan plus raw readings from MPU6050, VL53L0X and INA219 (Phase 2 bench test).
#pragma once

namespace sensors {
struct Readings {
  bool imu = false;  // MPU6050 answered
  float accG[3] = {0, 0, 0};
  float gyroDps[3] = {0, 0, 0};
  bool tof = false;  // VL53L0X answered
  int distanceMm = -1;  // -1 = nothing in range (or timeout)
  bool power = false;  // INA219 answered
  float busVolts = 0;
  float currentMa = 0;
};

void begin();  // scans the bus and initializes whatever answers
Readings read();
void print();  // one line of readings to Serial
}  // namespace sensors
