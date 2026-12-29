// Runs the ringtone detector of the firmware (src/ESP8266/detector.h) on recordings.
//
// A file whose name starts with "ring_" must trigger the detector; one that starts with
// "noring_" must not. The detector is fed exactly as the firmware does: blocks of 320 samples
// (20 ms) at 16 kHz, 16 bits, with the default settings of config.h.
//
// Build and run:  test/run_tests.sh      (or see that script for the g++ command)
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../src/ESP8266/detector.h"

// Same values as the defaults in Config (src/ESP8266/config.h).
constexpr int TONE_A1 = 600, TONE_A2 = 3000, TONE_B1 = 1200, TONE_B2 = 2400;
constexpr int MIN_TONE_MS = 60, MAX_TONE_MS = 160, REQUIRED_CHANGES = 5;
constexpr float MIN_PURITY = 0.45f, MIN_LEVEL = 0.0005f;

// Reads a mono 16-bit 16 kHz WAV file. Returns false if the file is not in that format.
static bool readWav(const char* path, std::vector<int16_t>& samples) {
  FILE* f = fopen(path, "rb");
  if (!f) return false;
  uint8_t header[12];
  if (fread(header, 1, 12, f) != 12 || memcmp(header, "RIFF", 4) || memcmp(header + 8, "WAVE", 4)) {
    fclose(f);
    return false;
  }
  bool formatOk = false;
  for (;;) {                                   // Walk through the chunks
    uint8_t chunk[8];
    if (fread(chunk, 1, 8, f) != 8) break;
    uint32_t size = chunk[4] | chunk[5] << 8 | chunk[6] << 16 | (uint32_t)chunk[7] << 24;
    if (!memcmp(chunk, "fmt ", 4)) {
      uint8_t fmt[16];
      if (size < 16 || fread(fmt, 1, 16, f) != 16) break;
      int channels = fmt[2] | fmt[3] << 8;
      int rate = fmt[4] | fmt[5] << 8 | fmt[6] << 16 | fmt[7] << 24;
      int bits = fmt[14] | fmt[15] << 8;
      formatOk = channels == 1 && rate == IntercomDetector::FS && bits == 16;
      fseek(f, size - 16 + (size & 1), SEEK_CUR);
    } else if (!memcmp(chunk, "data", 4)) {
      if (!formatOk) break;
      samples.resize(size / 2);
      size_t got = fread(samples.data(), 2, samples.size(), f);
      samples.resize(got);
      fclose(f);
      return true;
    } else {
      fseek(f, size + (size & 1), SEEK_CUR);
    }
  }
  fclose(f);
  return false;
}

int main(int argc, char** argv) {
  if (argc < 2) {
    fprintf(stderr, "usage: %s file.wav...\n", argv[0]);
    return 2;
  }
  int failures = 0, total = 0;
  printf("%-40s %-9s %-10s %s\n", "recording", "expected", "result", "first ring at");
  for (int a = 1; a < argc; a++) {
    std::string path = argv[a];
    std::string name = path.substr(path.find_last_of('/') + 1);
    bool expectRing = name.rfind("ring_", 0) == 0;
    if (!expectRing && name.rfind("noring_", 0) != 0) continue;   // Not a test recording

    std::vector<int16_t> samples;
    if (!readWav(path.c_str(), samples)) {
      printf("%-40s cannot read (need mono, 16-bit, 16 kHz)\n", name.c_str());
      failures++;
      continue;
    }
    IntercomDetector detector;
    detector.configure(TONE_A1, TONE_A2, TONE_B1, TONE_B2, MIN_TONE_MS, MAX_TONE_MS,
                       REQUIRED_CHANGES, MIN_PURITY, MIN_LEVEL);
    int detections = 0;
    double firstAt = -1;
    for (size_t i = 0; i + IntercomDetector::N <= samples.size(); i += IntercomDetector::N) {
      if (detector.process(&samples[i])) {
        if (!detections) firstAt = (double)(i + IntercomDetector::N) / IntercomDetector::FS;
        detections++;
      }
    }
    bool ok = (detections > 0) == expectRing;
    total++;
    failures += !ok;
    char when[32] = "-";
    if (detections) snprintf(when, sizeof(when), "%.2f s", firstAt);
    printf("%-40s %-9s %-10s %s%s\n", name.c_str(), expectRing ? "ring" : "no ring",
           detections ? "ring" : "no ring", when, ok ? "" : "   <-- FAIL");
  }
  printf("\n%d of %d correct\n", total - failures, total);
  return failures ? 1 : 0;
}
