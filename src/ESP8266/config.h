// Saved settings for the D1 mini, edited through the configuration portal.
#pragma once
#include <Arduino.h>
#include <EEPROM.h>
#include <coredecls.h>
#include <memory>

#define PIN_RELAY D1
#define PIN_LED LED_BUILTIN

struct Config {
  char ssid[33] = "", wifiPassword[65] = "";
  char deviceName[25] = "intercom";
  char fixedIP[16] = "", gateway[16] = "", subnetMask[16] = "255.255.255.0", dns[16] = "";
  char portalPassword[33] = "intercom1234";

  bool pushoverEnabled = true;
  char pushoverToken[41] = "", pushoverUserKey[41] = "";
  char pushoverTitle[41] = "Intercom", pushoverMessage[81] = "Someone is at the intercom", pushoverSound[21] = "persistent";
  int pushoverPriority = 2, pushoverRepeat = 30, pushoverExpire = 120;
  bool verifyCertificate = true;

  bool windowsEnabled = true;
  int tcpPort = 7777;
  char webhook[121] = "";

  int toneA1 = 600, toneA2 = 3000, toneB1 = 1200, toneB2 = 2400;
  int minimumToneMs = 60, maximumToneMs = 160, requiredChanges = 5;
  float minimumPurity = 0.45f, minimumLevel = 0.0005f;
  int microphoneChannel = 0;

  bool relayActiveHigh = true;
  int relayPressMs = 400, ringPauseMs = 10000;
};
inline Config cfg;

struct Block { uint32_t magic; uint32_t crc; Config c; };
constexpr uint32_t MAGIC = 0xC170F002;

inline void loadConfig() {
  auto block = std::unique_ptr<Block>(new Block);
  EEPROM.begin(sizeof(Block));
  EEPROM.get(0, *block);
  EEPROM.end();
  if (block->magic == MAGIC && block->crc == crc32(&block->c, sizeof(Config)))
    memcpy((void*)&cfg, (void*)&block->c, sizeof(Config));
}

inline bool saveConfig() {
  auto block = std::unique_ptr<Block>(new Block);
  memset((void*)block.get(), 0, sizeof(Block));
  memcpy((void*)&block->c, &cfg, sizeof(Config));
  block->magic = MAGIC;
  block->crc = crc32(&block->c, sizeof(Config));
  EEPROM.begin(sizeof(Block));
  EEPROM.put(0, *block);
  bool ok = EEPROM.commit();
  EEPROM.end();
  return ok;
}

inline void eraseConfig() {
  EEPROM.begin(sizeof(Block));
  EEPROM.put(0, (uint32_t)0);
  EEPROM.end();
}

enum FieldType : uint8_t { SECTION, TEXT, SECRET, INTEGER, DECIMAL, YES_NO, CHOICE, ADDRESS };

struct Field {
  FieldType type;
  char id[24];
  char name[48];
  char help[160];
  void* data;
  int size;
  float minimum, maximum;
  bool restartRequired;
};

#define TEXT_FIELD(type, field, name, help, minimum, restart) \
  {type, #field, name, help, cfg.field, sizeof(cfg.field), minimum, 0, restart}
#define NUMBER_FIELD(type, field, name, help, minimum, maximum, restart) \
  {type, #field, name, help, &cfg.field, 0, minimum, maximum, restart}

static const Field FIELDS[] PROGMEM = {
  {SECTION, "", "Network", "", nullptr, 0, 0, 0, false},
  TEXT_FIELD(TEXT, ssid, "Wi-Fi network", "2.4 GHz networks only", 0, true),
  TEXT_FIELD(SECRET, wifiPassword, "Wi-Fi password", "", 0, true),
  TEXT_FIELD(TEXT, deviceName, "Device name", "Available at name.local", 1, true),
  TEXT_FIELD(ADDRESS, fixedIP, "Fixed IP", "Empty = automatic", 0, true),
  TEXT_FIELD(ADDRESS, gateway, "Gateway", "Required with a fixed IP", 0, true),
  TEXT_FIELD(ADDRESS, subnetMask, "Subnet mask", "", 0, true),
  TEXT_FIELD(ADDRESS, dns, "DNS", "Empty = use the gateway", 0, true),
  TEXT_FIELD(SECRET, portalPassword, "Portal password", "At least 8 characters; protects this page on the home network", 8, true),

  {SECTION, "", "iPhone notification", "", nullptr, 0, 0, 0, false},
  NUMBER_FIELD(YES_NO, pushoverEnabled, "Enable Pushover", "", 0, 0, false),
  TEXT_FIELD(SECRET, pushoverToken, "Application token", "Created at pushover.net", 0, false),
  TEXT_FIELD(SECRET, pushoverUserKey, "User key", "Shown in the Pushover app", 0, false),
  TEXT_FIELD(TEXT, pushoverTitle, "Title", "", 0, false),
  TEXT_FIELD(TEXT, pushoverMessage, "Message", "", 1, false),
  NUMBER_FIELD(CHOICE, pushoverPriority, "Priority", "0=Normal|1=High|2=Emergency, repeated", 0, 2, false),
  NUMBER_FIELD(INTEGER, pushoverRepeat, "Repeat every (s)", "Emergency priority only", 30, 3600, false),
  NUMBER_FIELD(INTEGER, pushoverExpire, "Stop after (s)", "Emergency priority only", 30, 10800, false),
  TEXT_FIELD(TEXT, pushoverSound, "Sound", "Pushover sound name", 0, false),
  NUMBER_FIELD(YES_NO, verifyCertificate, "Verify server certificate", "Keep enabled unless Pushover changes its certificate", 0, 0, false),

  {SECTION, "", "PCs and other systems", "", nullptr, 0, 0, 0, false},
  NUMBER_FIELD(YES_NO, windowsEnabled, "Notify Windows PCs", "", 0, 0, true),
  NUMBER_FIELD(INTEGER, tcpPort, "TCP port", "The Windows program uses 7777", 1024, 65535, true),
  TEXT_FIELD(TEXT, webhook, "Webhook", "HTTP address called on each ring; empty = disabled", 0, false),

  {SECTION, "", "Sound detection", "", nullptr, 0, 0, 0, false},
  NUMBER_FIELD(INTEGER, toneA1, "Tone A (Hz)", "", 350, 7000, false),
  NUMBER_FIELD(INTEGER, toneA2, "Tone A, second frequency (Hz)", "0 = unused", 0, 7000, false),
  NUMBER_FIELD(INTEGER, toneB1, "Tone B (Hz)", "", 350, 7000, false),
  NUMBER_FIELD(INTEGER, toneB2, "Tone B, second frequency (Hz)", "0 = unused", 0, 7000, false),
  NUMBER_FIELD(INTEGER, minimumToneMs, "Minimum tone duration (ms)", "", 20, 2000, false),
  NUMBER_FIELD(INTEGER, maximumToneMs, "Maximum tone duration (ms)", "", 40, 3000, false),
  NUMBER_FIELD(INTEGER, requiredChanges, "Required tone changes", "Higher values reduce false alarms but delay detection", 2, 30, false),
  NUMBER_FIELD(DECIMAL, minimumPurity, "Minimum purity", "0.1 to 0.95; lower is more sensitive", 0.1, 0.95, false),
  NUMBER_FIELD(DECIMAL, minimumLevel, "Minimum level", "Sounds below this level are ignored", 0, 0.5, false),
  NUMBER_FIELD(CHOICE, microphoneChannel, "Microphone channel", "0=Automatic|1=First|2=Second", 0, 2, false),

  {SECTION, "", "Remote relay", "", nullptr, 0, 0, 0, false},
  NUMBER_FIELD(YES_NO, relayActiveHigh, "Relay activates with a high signal", "Disable if the relay stays closed", 0, 0, true),
  NUMBER_FIELD(INTEGER, relayPressMs, "Button press duration (ms)", "", 50, 5000, false),
  NUMBER_FIELD(INTEGER, ringPauseMs, "Pause after a ring (ms)", "", 1000, 120000, false),
};
constexpr int FIELD_COUNT = sizeof(FIELDS) / sizeof(FIELDS[0]);
