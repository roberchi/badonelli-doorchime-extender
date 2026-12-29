// Detects a two-tone alternating ringtone (A-B-A-B...). Independent of Arduino.
#pragma once
#include <math.h>
#include <stdint.h>

// Ringtone detector.
//
// The intercom rings with two tones that alternate every ~100 ms. Each tone is a pair of
// frequencies (A = 600 + 3000 Hz, B = 1200 + 2400 Hz). Audio arrives in blocks of N samples;
// every block is classified as tone A, tone B or "unknown" using four Goertzel filters (one per
// frequency). A ring is reported after `required` valid A<->B changes in a row, so loud noise,
// speech or a fixed beep do not match: only the alternating pattern does.
// The class has no Arduino dependency, so it can be tested on a PC.
class IntercomDetector {
 public:
  static constexpr int FS = 16000;
  static constexpr int N = 320;             // Each block is 20 ms

  // Measurements of the latest block, shown live in the portal.
  // purity: share of the block energy found at the four tone frequencies (0..1).
  // level: RMS amplitude after filtering (0..1).
  float purity = 0, level = 0;
  int changes = 0;                         // Valid tone changes counted so far

  IntercomDetector() {
    // Hann window: reduces spectral leakage between the Goertzel bins. Computed once.
    for (int i = 0; i < N; i++) window[i] = 0.5f - 0.5f * cosf(2 * kPi * i / N);
  }

  // Sets the tone frequencies (Hz, 0 = unused) and the detection thresholds.
  // Tone durations are given in ms and converted to a number of 20 ms blocks.
  void configure(int a1, int a2, int b1, int b2, int minMs, int maxMs,
                 int requiredChanges, float minimumPurityValue, float minimumLevelValue) {
    const int f[4] = {a1, a2, b1, b2};
    for (int k = 0; k < 4; k++) {
      enabled[k] = f[k] > 0;
      coefficient[k] = 2 * cosf(2 * kPi * f[k] / FS);   // Goertzel coefficient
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
    if (t == 0) {                           // Unrecognised block: tolerate up to two in a row
      if (++gaps > 2) reset();
      return false;
    }
    if (t == tone) {                        // Same tone continues (gap blocks count as part of it)
      duration += 1 + gaps;
      gaps = 0;
      if (duration > maximumBlocks) changes = 0;   // Fixed tone held too long
      return false;
    }
    // The tone changed: the previous tone is valid only if its length is within the limits.
    int d = duration + gaps;
    bool ok = tone != 0 && d >= minimumBlocks && d <= maximumBlocks;
    changes = ok ? changes + 1 : 0;
    tone = t; duration = 1; gaps = 0;
    if (changes >= required) { reset(); return true; }   // Enough alternations: ring detected
    return false;
  }

  // Forgets the current tone and the count of changes.
  void reset() { tone = 0; duration = 0; gaps = 0; changes = 0; }

 private:
  // Not called PI: Arduino defines a macro with that name.
  static constexpr float kPi = 3.14159265f;
  // coefficient: Goertzel coefficients; window: Hann window; previousInput/Output: state of the
  // high-pass filter that is carried from one block to the next.
  float coefficient[4] = {}, window[N], previousInput = 0, previousOutput = 0, minimumPurity = 0.45f, minimumLevel = 0.0005f;
  bool enabled[4] = {};      // Which of the four frequencies are in use
  // Limits in blocks of 20 ms; `required` = changes needed; duration/gaps describe the current tone.
  int minimumBlocks = 3, maximumBlocks = 8, required = 5, duration = 0, gaps = 0;
  char tone = 0;             // Current tone: 'A', 'B' or 0 (none)

  // Returns 'A', 'B' or 0 for a block of N samples, and updates `level` and `purity`.
  char classify(const int16_t* x) {
    float sum1[4] = {0}, sum2[4] = {0}, e = 0;
    for (int i = 0; i < N; i++) {
      float c = x[i] * (1 / 32768.0f);
      // One-pole high-pass around 300 Hz: removes hum and the microphone's DC offset.
      previousOutput = 0.89f * (previousOutput + c - previousInput);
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
    // Too quiet: ignore the block instead of classifying noise.
    if (level < minimumLevel || e <= 0) { purity = 0; return 0; }
    // Energy of each frequency as a share of the total block energy (the factor 3 compensates
    // for the Hann window). Purity is the share captured by the four tones together.
    float p[4] = {0};
    for (int k = 0; k < 4; k++)
      if (enabled[k]) p[k] = 3 * (sum1[k]*sum1[k] + sum2[k]*sum2[k] - coefficient[k]*sum1[k]*sum2[k]) / (N * e);
    float a = p[0] + p[1], b = p[2] + p[3];
    purity = a + b;
    if (purity < minimumPurity) return 0;     // Not a clean two-tone sound
    return a > b ? 'A' : 'B';
  }
};
