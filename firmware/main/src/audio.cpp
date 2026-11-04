#include "audio.h"

#include <ESP_I2S.h>

#include "pins.h"

// Slots are 32 bits on both sides: the INMP441 sends 24-bit samples left-aligned in a
// 32-bit slot, and in full duplex the TX side must use the same slot width.
namespace {
constexpr size_t CHUNK = 256;  // samples per I2S transfer
int32_t rxBuf[CHUNK];  // separate buffers so mic and speaker can later run in different tasks
int32_t txBuf[CHUNK];
// Mic gain on the 24-bit sample. 1/256 (top 16 bits only) was far too quiet for speech on the
// C5 bench (2026-10-23); 1/16 (+24 dB) was audible but quiet, 1/8 (+30 dB) hissed. 0.09 is about +27 dB.
constexpr float kMicGain = 0.09f;
float dcX = 0, dcY = 0;  // DC blocker state
int volumePct = 100;
int32_t volumeQ15 = 32768;  // output scale, 1.0 = 32768

#if defined(EVE_BOARD_C5)
I2SClass i2s;
I2SClass& mic = i2s;
I2SClass& amp = i2s;
#else
I2SClass mic;
I2SClass amp;
#endif
}  // namespace

namespace audio {

bool begin() {
#if defined(EVE_BOARD_C5)
  i2s.setPins(PIN_AMP_BCLK, PIN_AMP_LRC, PIN_AMP_DIN, PIN_MIC_SD);
  return i2s.begin(I2S_MODE_STD, AUDIO_RATE, I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_MONO);
#else
  mic.setPins(PIN_MIC_SCK, PIN_MIC_WS, -1, PIN_MIC_SD);
  amp.setPins(PIN_AMP_BCLK, PIN_AMP_LRC, PIN_AMP_DIN);
  return mic.begin(I2S_MODE_STD, AUDIO_RATE, I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_MONO) &&
         amp.begin(I2S_MODE_STD, AUDIO_RATE, I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_MONO);
#endif
}

size_t read(int16_t* samples, size_t count) {
  size_t done = 0;
  while (done < count) {
    const size_t n = min(count - done, CHUNK);
    const size_t got = mic.readBytes(reinterpret_cast<char*>(rxBuf), n * sizeof(int32_t)) / sizeof(int32_t);
    if (got == 0) break;
    for (size_t i = 0; i < got; i++) {
      // DC blocker (one-pole high-pass, about 10 Hz), then gain and clamp to 16 bits.
      const float x = float(rxBuf[i] >> 8);  // 24-bit sample
      dcY = x - dcX + 0.996f * dcY;
      dcX = x;
      samples[done + i] = int16_t(constrain(int32_t(dcY * kMicGain), -32768, 32767));
    }
    done += got;
  }
  return done;
}

size_t write(const int16_t* samples, size_t count) {
  size_t done = 0;
  while (done < count) {
    const size_t n = min(count - done, CHUNK);
    for (size_t i = 0; i < n; i++) txBuf[i] = ((int32_t(samples[done + i]) * volumeQ15) >> 15) << 16;
    const size_t put = amp.write(reinterpret_cast<const uint8_t*>(txBuf), n * sizeof(int32_t)) / sizeof(int32_t);
    if (put == 0) break;
    done += put;
  }
  return done;
}

void setVolume(int percent) {
  volumePct = constrain(percent, 0, 100);
  volumeQ15 = volumePct * volumePct * 32768 / 10000;
}

int volume() { return volumePct; }

}  // namespace audio
