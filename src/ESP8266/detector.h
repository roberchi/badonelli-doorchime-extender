// Detects a two-tone alternating ringtone (A-B-A-B...). Independent of Arduino.
#pragma once
#include <math.h>
#include <stdint.h>

class IntercomDetector {
 public:
  static constexpr int FS = 16000;
  static constexpr int N = 320;             // Each block is 20 ms

  float purity = 0, level = 0;             // Values from the latest block
  int changes = 0;

  IntercomDetector() {
    for (int i = 0; i < N; i++) window[i] = 0.5f - 0.5f * cosf(2 * kPi * i / N);
  }

  void configure(int a1, int a2, int b1, int b2, int minMs, int maxMs,
                 int requiredChanges, float minimumPurityValue, float minimumLevelValue) {
    const int f[4] = {a1, a2, b1, b2};
    for (int k = 0; k < 4; k++) {
      enabled[k] = f[k] > 0;
      coefficient[k] = 2 * cosf(2 * kPi * f[k] / FS);
    }
    minimumBlocks = (minMs + 10) / 20; if (minimumBlocks < 1) minimumBlocks = 1;
    maximumBlocks = (maxMs + 10) / 20; if (maximumBlocks < minimumBlocks) maximumBlocks = minimumBlocks;
    required = requiredChanges;
    minimumPurity = minimumPurityValue;
    minimumLevel = minimumLevelValue;
    reset();
  }

  // Process N 16-bit samples. Returns true when the ringtone is detected.
  bool process(const int16_t* x) {
    char t = classify(x);
    if (t == 0) {                           // Unrecognised block
      if (++gaps > 2) reset();
      return false;
    }
    if (t == tone) {
      duration += 1 + gaps;
      gaps = 0;
      if (duration > maximumBlocks) changes = 0;   // Fixed tone held too long
      return false;
    }
    int d = duration + gaps;
    bool ok = tone != 0 && d >= minimumBlocks && d <= maximumBlocks;
    changes = ok ? changes + 1 : 0;
    tone = t; duration = 1; gaps = 0;
    if (changes >= required) { reset(); return true; }
    return false;
  }

  void reset() { tone = 0; duration = 0; gaps = 0; changes = 0; }

 private:
  static constexpr float kPi = 3.14159265f;
  float coefficient[4] = {}, window[N], previousInput = 0, previousOutput = 0, minimumPurity = 0.45f, minimumLevel = 0.0005f;
  bool enabled[4] = {};
  int minimumBlocks = 3, maximumBlocks = 8, required = 5, duration = 0, gaps = 0;
  char tone = 0;

  char classify(const int16_t* x) {
    float sum1[4] = {0}, sum2[4] = {0}, e = 0;
    for (int i = 0; i < N; i++) {
      float c = x[i] * (1 / 32768.0f);
      previousOutput = 0.89f * (previousOutput + c - previousInput); // High-pass around 300 Hz
      previousInput = c;
      float v = previousOutput * window[i];
      e += v * v;
      for (int k = 0; k < 4; k++) {         // Goertzel filters
        if (!enabled[k]) continue;
        float s0 = v + coefficient[k] * sum1[k] - sum2[k];
        sum2[k] = sum1[k]; sum1[k] = s0;
      }
    }
    level = sqrtf(e / N);
    if (level < minimumLevel || e <= 0) { purity = 0; return 0; }
    float p[4] = {0};
    for (int k = 0; k < 4; k++)
      if (enabled[k]) p[k] = 3 * (sum1[k]*sum1[k] + sum2[k]*sum2[k] - coefficient[k]*sum1[k]*sum2[k]) / (N * e);
    float a = p[0] + p[1], b = p[2] + p[3];
    purity = a + b;
    if (purity < minimumPurity) return 0;
    return a > b ? 'A' : 'B';
  }
};
