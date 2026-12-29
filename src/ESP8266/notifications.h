// Alerts for PCs, webhook, and iPhone.
#pragma once
#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <WiFiClientSecure.h>
#include <time.h>
#include "config.h"
#include "certificates.h"

inline uint32_t lastRing = 0, ringCount = 0;   // Time of the last ring (millis) and rings since boot
// Last result of each external call, shown in the portal.
inline String pushoverResult = "never sent", webhookResult = "never called";

// Alerts for Windows PCs: a TCP server that sends plain text lines (see docs/specs.md):
//   PING                    on connection and every 5 s, to show the link is alive
//   RING <id> <age seconds> when the intercom rings
// Nothing is read from the PCs. Up to four can be connected at once.
namespace pc {
inline WiFiServer server(7777);
inline WiFiClient clients[4];
// sessionStart makes ring IDs unique across reboots; lastPing is the time of the last PING.
inline uint32_t sessionStart = 0, lastPing = 0;

// Sends one line to a PC. If the PC cannot take it at once, the connection is dropped
// (the program reconnects), so a slow PC never blocks the main loop.
inline void write(WiFiClient& client, const String& line) {
  if (client.availableForWrite() < line.length() ||
      client.write(line.c_str(), line.length()) != line.length()) client.abort();
}

// Builds the RING line: unique id (session-count) and how many seconds ago the ring happened.
inline String ringLine() {
  char buffer[48];
  snprintf(buffer, sizeof(buffer), "RING %08lx-%lu %lu\n",
           (unsigned long)sessionStart, (unsigned long)ringCount,
           (unsigned long)((millis() - lastRing) / 1000));
  return buffer;
}

// Starts the TCP server (does nothing when PC alerts are disabled).
inline void begin() {
  if (!cfg.windowsEnabled) return;
  sessionStart = RANDOM_REG32;
  server.begin(cfg.tcpPort);
  server.setNoDelay(true);
}

// Sends the ring to every connected PC.
inline void notify() {
  for (auto& client : clients)
    if (client.connected()) write(client, ringLine());
}

// Number of PCs currently connected.
inline int connectedCount() {
  int count = 0;
  for (auto& client : clients) count += client.connected();
  return count;
}

// Call from loop(): accepts new PCs and sends the periodic PING.
inline void cycle() {
  if (!cfg.windowsEnabled) return;
  if (server.hasClient()) {
    WiFiClient newClient = server.accept();
    bool placed = false;
    for (auto& client : clients) {
      if (client.connected()) continue;
      client = newClient;
      write(client, "PING\n");
      // A PC that connects within 60 s of a ring still receives it (the id prevents duplicates).
      if (ringCount && millis() - lastRing < 60000) write(client, ringLine());
      placed = true;
      break;
    }
    if (!placed) newClient.abort();   // Already four PCs connected
  }
  if (millis() - lastPing > 5000) {
    lastPing = millis();
    for (auto& client : clients)
      if (client.connected()) write(client, "PING\n");
  }
}
}  // namespace pc

// Webhook and Pushover alerts. They are sent from cycle(), one step at a time, after the relay
// and the PCs have already been served, because these calls block the main loop.
namespace notifications {
inline bool webhookPending = false;   // The webhook still has to be called for the last ring
inline int attempts = 0;              // Pushover attempts left for the last ring
inline uint32_t nextAttempt = 0;      // Earliest time (millis) of the next step

// Percent-encodes a text for an application/x-www-form-urlencoded body.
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

// Posts the notification to the Pushover API over HTTPS.
// Returns true when the attempt is finished: sent, or rejected with a 4xx error that a retry
// cannot fix (wrong token or user key). Returns false when a retry makes sense.
inline bool sendPushover() {
  // Certificate validity needs the real time, which comes from the Internet time servers.
  // 1700000000 is November 2023: any smaller value means the clock is not set yet.
  if (cfg.verifyCertificate && time(nullptr) < 1700000000) {
    pushoverResult = "Internet time unavailable";
    return false;
  }
  // The TLS connection needs one free block of about 19 kB; skip instead of crashing.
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

  // Priority 2 (emergency) repeats the notification every `retry` seconds until `expire`.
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

// One HTTP GET (plain HTTP only) with a 3 s timeout and no retry.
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

// Called when a ring is detected: schedules the webhook and up to three Pushover attempts.
inline void prepare() {
  webhookPending = cfg.webhook[0];
  attempts = (cfg.pushoverEnabled && cfg.pushoverToken[0] &&
              cfg.pushoverUserKey[0]) ? 3 : 0;
  nextAttempt = millis() + 200;
}

// Call from loop(): performs the next pending step, with 3 s between steps.
inline void cycle() {
  if ((!webhookPending && !attempts) ||
      (int32_t)(millis() - nextAttempt) < 0) return;
  if (WiFi.status() != WL_CONNECTED) {   // No Wi-Fi: use up an attempt, the iPhone alert is lost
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
