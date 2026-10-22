// Head servos (SG90/MG90S) on the PCA9685 at 0x40, 50 Hz. Channel 0 = yaw, 1 = pitch.
// Angles are degrees from center and are clamped to +-kServoLimitDeg until the head's real
// mechanical range is known.
#pragma once

constexpr int kServoYaw = 0;
constexpr int kServoPitch = 1;
constexpr float kServoLimitDeg = 60;

namespace servos {
bool begin();                          // PCA9685 setup; outputs stay disabled (OE high)
void enable(bool on);                  // drives the OE pin (active low)
bool enabled();
void setAngle(int channel, float deg);  // clamped; 0 = center (1500 us)
float angle(int channel);
}  // namespace servos
