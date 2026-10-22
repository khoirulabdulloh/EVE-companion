// I2C bring-up: bus scan plus raw readings from MPU6050, VL53L0X and INA219 (Phase 2 bench test).
#pragma once

namespace sensors {
void begin();  // scans the bus and initializes whatever answers
void print();  // one line of readings to Serial
}  // namespace sensors
