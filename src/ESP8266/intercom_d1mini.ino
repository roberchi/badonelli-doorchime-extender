// Intercom detection, wireless chime, iPhone, Windows PCs, and configuration portal.
#include <ESP8266WiFi.h>
#include <ESP8266mDNS.h>
#include <ArduinoOTA.h>
#include <Ticker.h>
#include <user_interface.h>
#include "version.h"
#include "config.h"
#include "detector.h"
#include "microphone.h"
#include "notifications.h"
#include "portal.h"

Ticker relayTimer;                  // Opens the relay after the button-press time
volatile bool relayClosed = false;  // Read by the LED logic and written from the timer
bool mdnsActive = false;            // intercom.local is being announced
bool doubleResetCleared = false;    // The double-RESET marker was cleared after 5 s
bool networkStopped = false;        // Wi-Fi retries are paused while someone uses the setup network
uint32_t lastRetry = 0, lastAPUser = 0;
constexpr uint32_t WIFI_RETRY_MS = 60000;       // Retry the home Wi-Fi once a minute, forever
constexpr uint32_t PORTAL_DURATION_MS = 600000; // Setup network closes after 10 minutes unused

// A marker kept in the RTC memory (it survives a RESET) is used to recognise two RESET presses.
constexpr uint32_t RTC_POSITION = 100, RESET_MARKER = 0xD0B1E5E7;

// Stores a value in the RTC memory (kept across a RESET, lost on power loss).
void writeResetMarker(uint32_t value) {
  ESP.rtcUserMemoryWrite(RTC_POSITION, &value, sizeof(value));
}

// True when the RESET button was pressed twice in a row (within a few seconds).
bool doubleReset() {
  uint32_t value = 0;
  ESP.rtcUserMemoryRead(RTC_POSITION, &value, sizeof(value));
  // Count only an external reset: repeated power loss must not open the portal.
  bool fromButton = ESP.getResetInfoPtr()->reason == REASON_EXT_SYS_RST;
  bool isDoubleReset = fromButton && value == RESET_MARKER;
  writeResetMarker(isDoubleReset ? 0 : RESET_MARKER);
  return isDoubleReset;
}

// Closes or opens the relay, taking the configured polarity into account.
void moveRelay(bool closed) {
  digitalWrite(PIN_RELAY, closed == cfg.relayActiveHigh ? HIGH : LOW);
  relayClosed = closed;
}

// Timer callback that releases the button after the press time.
void openRelay() { moveRelay(false); }

// Restarts the device safely: relay released and double-RESET marker cleared.
void restart() {
  writeResetMarker(0);
  moveRelay(false);
  delay(100);
  ESP.restart();
}

// Handles a ring: presses the button through the relay, alerts the PCs and schedules the
// webhook and Pushover. `source` is "intercom" (detected) or "test" (portal button).
// Rings within the pause after the previous one are ignored, except manual tests.
// Order matters: the relay and the PCs come first because the webhook and Pushover block.
void ring(const char* source) {
  uint32_t now = millis();
  // A manual test from the portal is never suppressed by the pause.
  if (strcmp(source, "test") && ringCount &&
      now - lastRing < (uint32_t)cfg.ringPauseMs) return;
  lastRing = now;
  ringCount++;
  moveRelay(true);
  relayTimer.once_ms(cfg.relayPressMs, openRelay);
  pc::notify();
  notifications::prepare();
  Serial.printf("*** RING (%s) ***\n", source);
}

// Starts joining the saved home Wi-Fi, with a fixed IP if one is configured.
void connectWiFi() {
  if (!cfg.ssid[0]) return;
  if (cfg.fixedIP[0]) {
    IPAddress ip, gateway, subnet, dnsAddress;
    ip.fromString(cfg.fixedIP);
    gateway.fromString(cfg.gateway);
    subnet.fromString(cfg.subnetMask);
    if (!cfg.dns[0] || !dnsAddress.fromString(cfg.dns)) dnsAddress = gateway;
    WiFi.config(ip, gateway, subnet, dnsAddress);
  }
  WiFi.begin(cfg.ssid, cfg.wifiPassword);
  lastRetry = millis();
}

// Every 500 ms: announces the .local name once connected, retries a lost Wi-Fi once a minute
// and closes the setup network after 10 idle minutes.
void manageNetwork() {
  static uint32_t lastCheck = 0;
  if (millis() - lastCheck < 500) return;
  lastCheck = millis();
  bool connected = WiFi.status() == WL_CONNECTED;

  if (connected) {
    lastRetry = millis();
    if (!mdnsActive) {
      Serial.printf("Wi-Fi: http://%s or http://%s.local\n",
                    WiFi.localIP().toString().c_str(), cfg.deviceName);
      mdnsActive = MDNS.begin(cfg.deviceName, WiFi.localIP());
      if (mdnsActive) {
        MDNS.addService("http", "tcp", 80);
        if (cfg.windowsEnabled) MDNS.addService("intercom", "tcp", cfg.tcpPort);
      }
    }
  }

  bool portalUserConnected = portal::isAPActive &&
                             WiFi.softAPgetStationNum() > 0;
  if (portalUserConnected) lastAPUser = millis();

  if (cfg.ssid[0] && !connected) {
    if (portalUserConnected && !networkStopped) {
      WiFi.disconnect();
      networkStopped = true;
    } else if (!portalUserConnected &&
               (networkStopped || millis() - lastRetry > WIFI_RETRY_MS)) {
      networkStopped = false;
      Serial.println("Wi-Fi unavailable; retrying");
      connectWiFi();
    }
  }

  if (portal::isAPActive && cfg.ssid[0] &&
      millis() - lastAPUser > PORTAL_DURATION_MS)
    portal::stopAP();
}

// Start-up: relay off first, then settings, Wi-Fi, setup network if needed, portal, PC server,
// OTA and microphone.
void setup() {
  system_update_cpu_freq(160);
  Serial.begin(115200);
  Serial.println();
  Serial.println("Intercom firmware " FIRMWARE_VERSION);
  loadConfig();
  // Set the output level before enabling the pin, so the relay does not click at start-up.
  digitalWrite(PIN_RELAY, cfg.relayActiveHigh ? LOW : HIGH);
  pinMode(PIN_RELAY, OUTPUT);
  moveRelay(false);
  pinMode(PIN_LED, OUTPUT);

  bool openSetupPortal = doubleReset();   // Double RESET: open the setup network on purpose
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.hostname(cfg.deviceName);
  WiFi.setAutoReconnect(true);
  WiFi.setSleepMode(WIFI_NONE_SLEEP);
  // Internet time is needed to check the Pushover certificate.
  configTime("UTC0", "pool.ntp.org", "time.google.com");
  if (openSetupPortal || !cfg.ssid[0]) portal::startAP();
  connectWiFi();

  portal::begin();
  pc::begin();
  // Network upload from PlatformIO (espota); the password is the portal password.
  ArduinoOTA.setHostname(cfg.deviceName);
  ArduinoOTA.setPassword(cfg.portalPassword);
  ArduinoOTA.onStart([] { moveRelay(false); Serial.println("OTA update started"); });
  ArduinoOTA.onEnd([] { Serial.println("OTA update finished"); });
  ArduinoOTA.begin(false);
  if (!microphone::start())
    Serial.println("Error: audio input was not started");
}

// Main loop: never blocks, except while a webhook or Pushover call is in progress.
void loop() {
  if (microphone::read()) ring("intercom");
  portal::cycle();
  ArduinoOTA.handle();
  pc::cycle();
  notifications::cycle();
  manageNetwork();
#ifdef DEBUG_AUDIO
  static uint32_t lastDebug = 0;
  if (millis() - lastDebug > 500) {
    lastDebug = millis();
    Serial.printf("mic L=%.4f R=%.4f | max level=%.4f purity=%.2f changes=%d\n",
                  channelLevels[0], channelLevels[1], maximumLevel,
                  maximumPurity, maximumChanges);
    microphone::resetMaximums();
  }
#endif
  if (mdnsActive) MDNS.update();
  // LED is active low: lit while the setup network is on or the relay is closed.
  digitalWrite(PIN_LED,
               portal::isAPActive || relayClosed ? LOW : HIGH);
  // After 5 s of normal running the next RESET is no longer counted as a double press.
  if (!doubleResetCleared && millis() > 5000) {
    writeResetMarker(0);
    doubleResetCleared = true;
  }
}
