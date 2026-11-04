// I2S audio: INMP441 microphone in, MAX98357A amplifier out, 24 kHz mono 16-bit.
// On the C5 both share one I2S peripheral (full duplex, shared BCLK/WS); the S3 and
// classic ESP32 use one peripheral each. See hardware/pinout.md.
#pragma once

#include <stddef.h>
#include <stdint.h>

constexpr uint32_t AUDIO_RATE = 24000;  // OpenAI Realtime PCM rate; ESP-SR wake word (16 kHz) will need resampling

namespace audio {
bool begin();
size_t read(int16_t* samples, size_t count);          // blocks until count samples arrive
size_t write(const int16_t* samples, size_t count);   // blocks until queued for playback
// Speaker volume 0..100 % (100 = the samples as they are, the loudest without clipping; 0 = mute).
// Scaled on a square curve, so the slider steps sound even. Not saved here: main.cpp keeps it in flash.
void setVolume(int percent);
int volume();
}  // namespace audio
