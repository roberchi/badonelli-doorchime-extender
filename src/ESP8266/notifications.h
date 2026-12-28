// Alerts for PCs, webhook, and iPhone.
#pragma once
#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <WiFiClientSecure.h>
#include <time.h>
#include "config.h"
#include "certificates.h"

inline uint32_t lastRing = 0, ringCount = 0;
inline String pushoverResult = "never sent", webhookResult = "never called";

namespace pc {
inline WiFiServer server(7777);
inline WiFiClient clients[4];
inline uint32_t sessionStart = 0, lastPing = 0;

inline void write(WiFiClient& client, const String& line) {
  // Never wait for a slow or disconnected PC.
  if (client.availableForWrite() < line.length() ||
      client.write(line.c_str(), line.length()) != line.length()) client.abort();
}

inline String ringLine() {
  char buffer[48];
  snprintf(buffer, sizeof(buffer), "RING %08lx-%lu %lu\n",
           (unsigned long)sessionStart, (unsigned long)ringCount,
           (unsigned long)((millis() - lastRing) / 1000));
  return buffer;
}

inline void begin() {
  if (!cfg.windowsEnabled) return;
  sessionStart = RANDOM_REG32;
  server.begin(cfg.tcpPort);
  server.setNoDelay(true);
}

inline void notify() {
  for (auto& client : clients)
    if (client.connected()) write(client, ringLine());
}

inline int connectedCount() {
  int count = 0;
  for (auto& client : clients) count += client.connected();
  return count;
}

inline void cycle() {
  if (!cfg.windowsEnabled) return;
  if (server.hasClient()) {
    WiFiClient newClient = server.accept();
    bool placed = false;
    for (auto& client : clients) {
      if (client.connected()) continue;
      client = newClient;
      write(client, "PING\n");
      if (ringCount && millis() - lastRing < 60000) write(client, ringLine());
      placed = true;
      break;
    }
    if (!placed) newClient.abort();
  }
  if (millis() - lastPing > 5000) {
    lastPing = millis();
    for (auto& client : clients)
      if (client.connected()) write(client, "PING\n");
  }
}
}  // namespace pc

namespace notifications {
inline bool webhookPending = false;
inline int attempts = 0;
inline uint32_t nextAttempt = 0;

inline String encode(const char* source) {
  String result;
  char encoded[4];
  for (; *source; source++) {
    if (isalnum((unsigned char)*source) || strchr("-_.~", *source)) result += *source;
    else {
      snprintf(encoded, sizeof(encoded), "%%%02X", (unsigned char)*source);
      result += encoded;
    }
  }
  return result;
}

inline bool sendPushover() {
  if (cfg.verifyCertificate && time(nullptr) < 1700000000) {
    pushoverResult = "Internet time unavailable";
    return false;
  }
  if (ESP.getMaxFreeBlockSize() < 19000) {
    pushoverResult = "insufficient memory";
    return false;
  }

  BearSSL::WiFiClientSecure tls;
  BearSSL::X509List roots;
  if (cfg.verifyCertificate) {
    roots.append(ROOT_DIGICERT_G2);
    roots.append(ROOT_CERTAINLY_R1);
    roots.append(ROOT_STARFIELD_G2);
    tls.setTrustAnchors(&roots);
  } else {
    tls.setInsecure();
  }

  String body = "token=" + encode(cfg.pushoverToken) +
                "&user=" + encode(cfg.pushoverUserKey) +
                "&title=" + encode(cfg.pushoverTitle) +
                "&message=" + encode(cfg.pushoverMessage) +
                "&priority=" + cfg.pushoverPriority;
  if (cfg.pushoverSound[0])
    body += "&sound=" + encode(cfg.pushoverSound);
  if (cfg.pushoverPriority == 2)
    body += "&retry=" + String(cfg.pushoverRepeat) +
            "&expire=" + String(cfg.pushoverExpire);

  HTTPClient http;
  http.setTimeout(8000);
  if (!http.begin(tls, F("https://api.pushover.net/1/messages.json"))) {
    pushoverResult = "internal error";
    return false;
  }
  http.addHeader(F("Content-Type"), F("application/x-www-form-urlencoded"));
  int status = http.POST(body);
  if (status == 200) pushoverResult = "sent";
  else if (status > 0)
    pushoverResult = "rejected (HTTP " + String(status) + ")";
  else {
    char error[80] = "";
    int errorLength = tls.getLastSSLError(error, sizeof(error));
    pushoverResult = "not sent: " +
      (errorLength ? String(error) : HTTPClient::errorToString(status));
  }
  http.end();
  Serial.println("Pushover: " + pushoverResult);
  return status == 200 || (status >= 400 && status < 500);
}

inline void sendWebhook() {
  WiFiClient client;
  HTTPClient http;
  http.setTimeout(3000);
  if (!http.begin(client, cfg.webhook)) {
    webhookResult = "invalid address";
    return;
  }
  int status = http.GET();
  webhookResult = status > 0 ? "HTTP response " + String(status) :
                  HTTPClient::errorToString(status);
  http.end();
}

inline void prepare() {
  webhookPending = cfg.webhook[0];
  attempts = (cfg.pushoverEnabled && cfg.pushoverToken[0] &&
              cfg.pushoverUserKey[0]) ? 3 : 0;
  nextAttempt = millis() + 200;
}

inline void cycle() {
  if ((!webhookPending && !attempts) ||
      (int32_t)(millis() - nextAttempt) < 0) return;
  if (WiFi.status() != WL_CONNECTED) {
    if (attempts) {
      attempts--;
      pushoverResult = "Wi-Fi disconnected";
    }
  } else if (webhookPending) {
    webhookPending = false;
    sendWebhook();
    return;
  } else {
    attempts = sendPushover() ? 0 : attempts - 1;
  }
  nextAttempt = millis() + 3000;
}
}  // namespace notifications
