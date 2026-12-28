// INMP441 I2S input and live measurements shown by the portal.
#pragma once
#include <Arduino.h>
#include <core_esp8266_i2s.h>
#include <memory>
#include "config.h"
#include "detector.h"

inline IntercomDetector detector;
inline float maximumLevel = 0, maximumPurity = 0;
inline int maximumChanges = 0;
inline float channelLevels[2] = {0, 0};

namespace microphone {
constexpr int N = IntercomDetector::N;
inline int16_t raw[2][N];
inline std::unique_ptr<int16_t[]> strongest;
inline float strongestLevel = 0;
inline int position = 0;
inline bool secondChannel = false;

inline void apply() {
  detector.configure(cfg.toneA1, cfg.toneA2, cfg.toneB1, cfg.toneB2,
                     cfg.minimumToneMs, cfg.maximumToneMs, cfg.requiredChanges,
                     cfg.minimumPurity, cfg.minimumLevel);
}

inline bool start() {
  apply();
  i2s_set_bits(24);
  if (!i2s_rxtx_begin(true, false)) return false;
  i2s_set_rate(IntercomDetector::FS);
  return true;
}

inline float energy(const int16_t* samples) {
  int32_t mean = 0;
  for (int i = 0; i < N; i++) mean += samples[i];
  mean /= N;
  uint64_t sum = 0;
  for (int i = 0; i < N; i++) {
    int32_t value = samples[i] - mean;
    sum += (uint32_t)(value * value);
  }
  return sqrtf((float)sum / N) / 32768.0f;
}

// Call continuously and without blocking. Returns true when a ringtone is detected.
inline bool read() {
  int16_t lowChannel, highChannel;
  while (i2s_read_sample(&lowChannel, &highChannel, false)) {
    raw[secondChannel][position] = highChannel;
    if (secondChannel) position++;
    secondChannel = !secondChannel;
    if (position < N) continue;
    position = 0;

    channelLevels[0] = energy(raw[0]);
    channelLevels[1] = energy(raw[1]);
    int channel = cfg.microphoneChannel ? cfg.microphoneChannel - 1 :
                  (channelLevels[1] > channelLevels[0]);
    bool detected = detector.process(raw[channel]);

    if (strongest && channelLevels[channel] > strongestLevel) {
      strongestLevel = channelLevels[channel];
      memcpy(strongest.get(), raw[channel], N * sizeof(int16_t));
    }
    maximumLevel = max(maximumLevel, detector.level);
    maximumPurity = max(maximumPurity, detector.purity);
    maximumChanges = max(maximumChanges, detected ? cfg.requiredChanges : detector.changes);
    return detected;
  }
  return false;
}

// Strongest frequency in the loudest block; 50 Hz step with interpolation.
inline int dominantFrequency() {
  if (strongestLevel < cfg.minimumLevel) return 0;
  constexpr int MIN_BIN = 7, MAX_BIN = 100;
  float power[MAX_BIN + 1];
  int peak = MIN_BIN;
  for (int k = MIN_BIN; k <= MAX_BIN; k++) {
    float c = 2 * cosf(2 * 3.14159265f * k / N), sum1 = 0, sum2 = 0;
    for (int i = 0; i < N; i++) {
      float sum0 = strongest[i] + c * sum1 - sum2;
      sum2 = sum1;
      sum1 = sum0;
    }
    power[k] = sqrtf(max(0.0f, sum1 * sum1 + sum2 * sum2 - c * sum1 * sum2));
    if (power[k] > power[peak]) peak = k;
    if (k % 16 == 0) yield();
  }
  float delta = 0;
  if (peak > MIN_BIN && peak < MAX_BIN && power[peak] > 0) {
    bool upper = power[peak + 1] > power[peak - 1];
    float neighbor = upper ? power[peak + 1] : power[peak - 1];
    delta = neighbor / (power[peak] + neighbor) * (upper ? 1 : -1);
  }
  return lroundf((peak + delta) * IntercomDetector::FS / N);
}

inline int analysis(bool enabled) {
  if (!enabled) { strongest.reset(); return 0; }
  if (!strongest) {
    strongest.reset(new int16_t[N]());
    strongestLevel = 0;
    return 0;
  }
  return dominantFrequency();
}

inline void resetMaximums() {
  maximumLevel = maximumPurity = strongestLevel = 0;
  maximumChanges = 0;
}
}  // namespace microphone
