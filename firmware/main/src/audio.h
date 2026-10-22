// I2S audio: INMP441 microphone in, MAX98357A amplifier out, 16 kHz mono 16-bit.
// On the C5 both share one I2S peripheral (full duplex, shared BCLK/WS); the S3 and
// classic ESP32 use one peripheral each. See hardware/pinout.md.
#pragma once

#include <stddef.h>
#include <stdint.h>

constexpr uint32_t AUDIO_RATE = 16000;  // ESP-SR wake word expects 16 kHz; the backend resamples

namespace audio {
bool begin();
size_t read(int16_t* samples, size_t count);          // blocks until count samples arrive
size_t write(const int16_t* samples, size_t count);   // blocks until queued for playback
}  // namespace audio
