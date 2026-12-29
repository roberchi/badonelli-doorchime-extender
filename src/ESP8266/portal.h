// Configuration portal and captive setup network.
#pragma once
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <DNSServer.h>
#include <Updater.h>
#include "version.h"
#include "app_page.h"
#include "config.h"
#include "microphone.h"
#include "notifications.h"

void ring(const char* source);
void restart();


// Web portal (settings, status, Wi-Fi setup, firmware update) and the setup network.
//
// Two ways to reach it:
//  - Setup network "Intercom-XXXX": open, no password. It exists only after a double RESET or
//    while no Wi-Fi is saved, and shows a simple Wi-Fi setup page. A DNS server answers every
//    name with 192.168.4.1 so that phones open the page by themselves (captive portal).
//    Requests coming from it need no login (except the firmware update).
//  - Home network (http://intercom.local): a login page asks for the portal password.
//
// The portal is one static page (app_page.h) that talks to the device through a JSON API:
//   POST /api/login      password -> {"token": ...}   (a random token kept in RAM)
//   everything else      sends the token in the header "Authorization: Bearer <token>"
// A token is forgotten after 30 minutes without use, at logout and at restart. Five wrong
// passwords block the login for 30 seconds. The connection is plain HTTP, so on the home
// network anyone able to sniff the traffic could read the password and the token: this keeps
// out casual users, not an attacker on the same network.
// Requests that change something must also carry the header "X-Intercom". A browser cannot add
// custom headers to a request sent by another website without the device's permission, which
// stops other sites from triggering commands.
namespace portal {
inline ESP8266WebServer web(80);
inline DNSServer dns;
inline bool isAPActive = false;   // The setup network is on
inline uint32_t restartAt = 0;    // When not 0, restart the device at this time (millis)
inline char csrfToken[9];         // Random per boot; used only by the setup network page

constexpr int MAX_SESSIONS = 4;                   // Browsers logged in at the same time
constexpr uint32_t SESSION_IDLE_MS = 30UL * 60 * 1000;
constexpr uint32_t LOCKOUT_MS = 30000;
struct Session { char token[33] = ""; uint32_t lastUsed = 0; };
inline Session sessions[MAX_SESSIONS];
inline int failedLogins = 0;
inline uint32_t lockedUntil = 0;

// Returns a text as a quoted JSON string.
inline String jsonString(const String& source) {
  String result = "\"";
  for (char c : source) {
    if (c == '"' || c == '\\') { result += '\\'; result += c; }
    else if ((unsigned char)c < 32) result += ' ';
    else result += c;
  }
  return result + "\"";
}

// True when the request comes from a phone connected to the setup network.
inline bool fromAP() {
  return isAPActive && web.client().localIP() == WiFi.softAPIP();
}


// Compares two texts without stopping at the first difference.
inline bool sameText(const char* a, const char* b) {
  size_t la = strlen(a), lb = strlen(b);
  uint8_t difference = la != lb;
  for (size_t i = 0; i < la; i++) difference |= a[i] ^ b[i % (lb ? lb : 1)];
  return !difference;
}

// Creates a session and returns its token (32 hex digits from the hardware random generator).
// A free or expired slot is reused; if all are in use, the least recently used one is replaced.
inline const char* newSession() {
  uint32_t now = millis();
  int slot = 0;
  for (int i = 0; i < MAX_SESSIONS; i++) {
    if (!sessions[i].token[0] || now - sessions[i].lastUsed > SESSION_IDLE_MS) { slot = i; break; }
    if (now - sessions[i].lastUsed > now - sessions[slot].lastUsed) slot = i;
  }
  snprintf(sessions[slot].token, sizeof(sessions[slot].token), "%08lx%08lx%08lx%08lx",
           (unsigned long)RANDOM_REG32, (unsigned long)RANDOM_REG32,
           (unsigned long)RANDOM_REG32, (unsigned long)RANDOM_REG32);
  sessions[slot].lastUsed = now;
  return sessions[slot].token;
}

// Finds the session of the request from its "Authorization: Bearer" header; returns its index
// or -1. A valid session is renewed.
inline int findSession() {
  String header = web.header("Authorization");
  if (!header.startsWith("Bearer ") || header.length() != 7 + 32) return -1;
  uint32_t now = millis();
  for (int i = 0; i < MAX_SESSIONS; i++) {
    if (sessions[i].token[0] && now - sessions[i].lastUsed <= SESSION_IDLE_MS &&
        sameText(sessions[i].token, header.c_str() + 7)) {
      sessions[i].lastUsed = now;
      return i;
    }
  }
  return -1;
}

inline void replyError(int code, const String& message) {
  web.send(code, "application/json", String(F("{\"ok\":false,\"error\":")) + jsonString(message) + '}');
}

// JSON answer used by the commands: {"ok":..., "message":...} plus "restart" when needed.
inline void reply(int code, bool ok, const String& message, bool restart = false) {
  web.send(code, "application/json",
           String(F("{\"ok\":")) + (ok ? F("true") : F("false")) +
           (ok ? F(",\"message\":") : F(",\"error\":")) + jsonString(message) +
           (restart ? F(",\"restart\":true}") : F("}")));
}

// Checks that the request may use the API. `write` is true for anything that changes
// something. On the setup network no login is needed; on the home network a valid token is.
// When it returns false the response has already been sent.
inline bool authorized(bool write = false) {
#ifdef DEBUG_AUDIO
  Serial.printf("HTTP %s %s from %s\n", web.method() == HTTP_POST ? "POST" : "GET",
                web.uri().c_str(), web.client().remoteIP().toString().c_str());
#endif
  if (fromAP()) {
    if (write && !web.hasHeader("X-Intercom")) { replyError(403, F("Missing header")); return false; }
    return true;
  }
  if (findSession() < 0) { replyError(401, F("Login required")); return false; }
  if (write && !web.hasHeader("X-Intercom")) { replyError(403, F("Missing header")); return false; }
  return true;
}

// POST /api/login: exchanges the portal password for a token.
inline void login() {
  uint32_t now = millis();
  if (lockedUntil && (int32_t)(now - lockedUntil) < 0) {
    replyError(429, F("Too many attempts: wait 30 seconds"));
    return;
  }
  if (!web.hasHeader("X-Intercom")) { replyError(403, F("Missing header")); return; }
  if (!sameText(web.arg("password").c_str(), cfg.portalPassword)) {
    if (++failedLogins >= 5) { failedLogins = 0; lockedUntil = now + LOCKOUT_MS; }
    replyError(401, F("Wrong password"));
    return;
  }
  failedLogins = 0;
  lockedUntil = 0;
  web.sendHeader("Cache-Control", "no-store");
  web.send(200, "application/json", String(F("{\"token\":\"")) + newSession() + F("\"}"));
}

// POST /api/logout: forgets the token of this request.
inline void logout() {
  int slot = findSession();
  if (slot >= 0) sessions[slot].token[0] = 0;
  reply(200, true, F("Logged out"));
}


// One settings field as a JSON object for the page. Secrets are never included: only whether a
// value is set. The type names are the ones the page script knows.
inline String fieldJSON(const Field& f) {
  // Same order as the FieldType enum; addresses are plain texts for the page.
  static const char* const names[] = {"section", "text", "secret", "int", "dec", "bool", "choice", "text"};
  String j = F("{\"t\":\"");
  j += names[f.type];
  j += F("\",\"n\":");
  j += jsonString(f.name);
  if (f.type == SECTION) return j + '}';
  j += F(",\"id\":\"");
  j += f.id;
  j += '"';
  if (f.help[0] && f.type != CHOICE) { j += F(",\"h\":"); j += jsonString(f.help); }
  switch (f.type) {
    case TEXT:
    case ADDRESS:
      j += F(",\"len\":"); j += f.size - 1;
      j += F(",\"v\":"); j += jsonString((char*)f.data);
      break;
    case SECRET:
      j += F(",\"len\":"); j += f.size - 1;
      j += F(",\"set\":"); j += ((char*)f.data)[0] ? F("true") : F("false");
      break;
    case INTEGER:
      j += F(",\"v\":"); j += *(int*)f.data;
      j += F(",\"min\":"); j += (int)f.minimum;
      j += F(",\"max\":"); j += (int)f.maximum;
      break;
    case DECIMAL:
      j += F(",\"v\":"); j += String(*(float*)f.data, 4);
      j += F(",\"min\":"); j += String(f.minimum, 2);
      j += F(",\"max\":"); j += String(f.maximum, 2);
      break;
    case YES_NO:
      j += F(",\"v\":"); j += *(bool*)f.data ? F("true") : F("false");
      break;
    case CHOICE: {
      // The options are written as "value=label|value=label" in the field help.
      j += F(",\"v\":"); j += *(int*)f.data;
      j += F(",\"o\":[");
      String options = f.help;
      for (int start = 0; start <= (int)options.length();) {
        int separator = options.indexOf('|', start);
        if (separator < 0) separator = options.length();
        String option = options.substring(start, separator);
        int equals = option.indexOf('=');
        if (start) j += ',';
        j += F("[\""); j += option.substring(0, equals); j += F("\","); 
        j += jsonString(option.substring(equals + 1)); j += ']';
        start = separator + 1;
      }
      j += ']';
      break;
    }
    default:
      break;
  }
  return j + '}';
}

// GET /api/form: all settings with their current values. Sent in pieces because the whole
// text would be too large to build in RAM.
inline void sendForm() {
  if (!authorized()) return;
  web.sendHeader("Cache-Control", "no-store");
  web.setContentLength(CONTENT_LENGTH_UNKNOWN);
  String start = F("{\"version\":\"" FIRMWARE_VERSION "\",\"factoryPassword\":");
  start += !strcmp(cfg.portalPassword, "intercom1234") ? F("true") : F("false");
  start += F(",\"openFirst\":");
  start += cfg.ssid[0] ? F("false") : F("true");   // No Wi-Fi saved yet: open the Network section
  start += F(",\"fields\":[");
  web.send(200, "application/json", start);
  Field field;
  for (int i = 0; i < FIELD_COUNT; i++) {
    memcpy_P((void*)&field, &FIELDS[i], sizeof(field));   // Field table is in flash
    web.sendContent((i ? "," : "") + fieldJSON(field));
  }
  web.sendContent("]}");
  web.sendContent("");   // Ends the response
}

// Serves the portal page itself. It needs no login: it contains no data.
inline void serveApp() {
  web.sendHeader("Cache-Control", "no-store");
  web.send_P(200, "text/html", APP_HTML);
}

// Page shown on the setup network: pick a Wi-Fi network from the scan, enter the password.
inline void setupPage() {
  web.sendHeader("Cache-Control", "no-store");
  String html = F("<!doctype html><html lang=\"en\"><meta charset=\"utf-8\">"
    "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
    "<title>Intercom Wi-Fi</title><style>"
    "body{font:17px system-ui;margin:0;background:#eef1f4;color:#20242a}"
    "main{max-width:480px;margin:auto;padding:16px}h1{font-size:1.5rem}"
    ".c{background:#fff;border:1px solid #ccd2d9;border-radius:10px;padding:8px 16px;margin-bottom:12px}"
    "#list button{display:flex;justify-content:space-between;width:100%;background:none;"
    "border:0;border-bottom:1px solid #eef1f4;padding:14px 0;font:inherit;text-align:left}"
    "#list button.s{font-weight:700;color:#0969da}"
    "input{width:100%;box-sizing:border-box;font:inherit;padding:10px;margin:6px 0 12px}"
    ".p{width:100%;font:inherit;border:0;border-radius:8px;padding:12px;background:#0969da;color:#fff}"
    "small{color:#69717c}a{color:#0969da}</style><main><h1>Connect to Wi-Fi</h1>"
    "<div class=\"c\"><div id=\"list\"><p><small>Searching for networks...</small></p></div>"
    "<p><small>Only 2.4 GHz networks work. <a href=\"#\" id=\"rescan\">Search again</a></small></p></div>"
    "<form class=\"c\" method=\"post\" action=\"/wifi\">"
    "<input type=\"hidden\" name=\"csrfToken\" value=\"");
  html += csrfToken;
  html += F("\"><label>Network<input name=\"ssid\" id=\"ssid\" maxlength=\"32\" "
    "autocapitalize=\"off\" autocorrect=\"off\" required></label>"
    "<label>Password<input name=\"password\" type=\"password\" maxlength=\"64\" "
    "autocomplete=\"off\"></label><button class=\"p\">Connect</button></form>"
    "<p><small><a href=\"/settings\">Advanced settings</a></small></p></main><script>"
    "const $=i=>document.getElementById(i);let live=true;"
    "async function scan(){try{const r=await(await fetch('/api/networks')).json();"
    "if(!r.ready){setTimeout(scan,1500);return}"
    "r.networks.sort((a,b)=>b.signal-a.signal);const l=$('list');l.textContent='';"
    "if(!r.networks.length)l.innerHTML='<p><small>No networks found.</small></p>';"
    "r.networks.forEach(n=>{const b=document.createElement('button');b.type='button';"
    "const a=document.createElement('span'),g=document.createElement('small');"
    "a.textContent=n.name;g.textContent=n.signal+' dBm';b.append(a,g);"
    "b.onclick=()=>{$('ssid').value=n.name;[...l.children].forEach(x=>x.className='');b.className='s';"
    "document.querySelector('[name=password]').focus()};l.append(b)})}"
    "catch(e){setTimeout(scan,3000)}}"
    "$('rescan').onclick=e=>{e.preventDefault();$('list').innerHTML='<p><small>Searching...</small></p>';scan()};"
    "scan();</script></html>");
  web.send(200, "text/html", html);
}

// Saves the home Wi-Fi chosen on the setup page and restarts to join it.
inline void saveWifi() {
  // Same protection as the rest of the setup network: the request must come from it and carry
  // the token that was embedded in the setup page.
  if (!fromAP() || web.arg("csrfToken") != csrfToken) {
    web.send(403, "text/plain", F("Page expired; reload it"));
    return;
  }
  String ssid = web.arg("ssid"), password = web.arg("password");
  ssid.trim();
  if (!ssid.length() || ssid.length() >= sizeof(cfg.ssid) ||
      password.length() >= sizeof(cfg.wifiPassword)) {
    web.send(400, "text/plain", "Invalid network name or password");
    return;
  }
  strlcpy(cfg.ssid, ssid.c_str(), sizeof(cfg.ssid));
  strlcpy(cfg.wifiPassword, password.c_str(), sizeof(cfg.wifiPassword));
  if (!saveConfig()) {
    web.send(500, "text/plain", "Flash write failed");
    return;
  }
  restartAt = millis() + 2500;
  web.send(200, "text/html",
    F("<!doctype html><meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
      "<body style=\"font:17px system-ui;padding:24px\"><h2>Saved</h2>"
      "<p>The device is restarting and joining the network. This setup network will close; "
      "reconnect your phone to your home Wi-Fi. The device will be at "
      "<b>http://intercom.local</b></p>"));
}

// Firmware update over Wi-Fi: upload a .bin built by PlatformIO or taken from a GitHub release.
// A valid token is always required, even on the setup network.
inline bool updateOk = false;
inline String updateError;

inline void updateUpload() {
  HTTPUpload& upload = web.upload();
  if (upload.status == UPLOAD_FILE_START) {
    updateOk = false;
    updateError = "";
    if (findSession() < 0 || !web.hasHeader("X-Intercom")) { updateError = F("not authorized"); return; }
    uint32_t space = (ESP.getFreeSketchSpace() - 0x1000) & 0xFFFFF000;
    if (!Update.begin(space)) updateError = Update.getErrorString();
  } else if (upload.status == UPLOAD_FILE_WRITE && !updateError.length()) {
    if (Update.write(upload.buf, upload.currentSize) != upload.currentSize)
      updateError = Update.getErrorString();
  } else if (upload.status == UPLOAD_FILE_END && !updateError.length()) {
    if (Update.end(true)) updateOk = true;
    else updateError = Update.getErrorString();
  } else if (upload.status == UPLOAD_FILE_ABORTED) {
    Update.end();
  }
}

// POST /api/update, after the upload: restarts into the new firmware if it was installed.
inline void updateDone() {
  if (!updateOk && updateError == F("not authorized")) {
    replyError(401, F("Login required"));
    return;
  }
  if (!updateOk) {
    reply(500, false, String(F("Update failed: ")) + updateError);
    return;
  }
  reply(200, true, F("Update installed. The device is restarting: log in again in 20 seconds."));
  restartAt = millis() + 1500;
}


// REST call: saves the settings sent by the page (form-encoded fields). Every field is validated;
// if one is not valid nothing is saved and the reply names them. Settings that need a restart
// schedule it. The page stays where it is, so a refresh never sends the form again.
inline void save() {
  if (!authorized(true)) return;
  // Copy of the old settings, restored if validation fails.
  auto previous = std::unique_ptr<Config>(new Config(cfg));
  bool restartRequired = false;
  String error;
  Field field;
  for (int i = 0; i < FIELD_COUNT; i++) {
    memcpy_P((void*)&field, &FIELDS[i], sizeof(field));
    if (field.type == SECTION) continue;
    String value = web.arg(field.id);
    bool changed = false, valid = true;
    switch (field.type) {
      case YES_NO: {
        bool newValue = value == "1";
        changed = newValue != *(bool*)field.data;
        *(bool*)field.data = newValue;
        break;
      }
      case INTEGER:
      case CHOICE:
      case DECIMAL: {
        value.trim();
        value.replace(',', '.');
        char* end;
        double number = strtod(value.c_str(), &end);
        valid = value.length() && !*end &&
                number >= (double)field.minimum - 1e-6 &&
                number <= (double)field.maximum + 1e-6;
        if (!valid) break;
        if (field.type == DECIMAL) {
          changed = fabs(number - *(float*)field.data) > 1e-6;
          *(float*)field.data = number;
        } else {
          changed = (int)number != *(int*)field.data;
          *(int*)field.data = (int)number;
        }
        break;
      }
      case SECRET:
        if (!value.length()) break;
        [[fallthrough]];
      default: {
        if (field.type == ADDRESS) {
          value.trim();
          IPAddress address;
          valid = !value.length() || address.fromString(value);
        }
        if ((int)value.length() >= field.size || value.length() < field.minimum)
          valid = false;
        if (!strcmp(field.id, "deviceName"))
          for (char c : value)
            if (!isalnum((unsigned char)c) && c != '-') valid = false;
        if (!strcmp(field.id, "webhook") && value.length() &&
            !value.startsWith("http://")) valid = false;
        if (!valid) break;
        changed = value != (char*)field.data;
        strlcpy((char*)field.data, value.c_str(), field.size);
        break;
      }
    }
    if (!valid) {
      if (error.length()) error += F(", ");
      error += field.name;
    }
    restartRequired |= changed && field.restartRequired;
  }
  if (!error.length() &&
      cfg.maximumToneMs < cfg.minimumToneMs)
    error = F("Maximum tone duration is shorter than minimum duration");
  if (!error.length() && cfg.fixedIP[0] &&
      (!cfg.gateway[0] || !cfg.subnetMask[0]))
    error = F("A fixed IP requires gateway and subnet mask");
  if (error.length()) {
    cfg = *previous;
    reply(400, false, String(F("Nothing was saved. Check: ")) + error);
    return;
  }
  if (!saveConfig()) {
    reply(500, false, F("Flash write failed"));
    return;
  }
  microphone::apply();
  if (restartRequired) restartAt = millis() + 2500;
  reply(200, true, restartRequired ? String(F("Saved. Restarting: log in again in a few seconds.")) :
                                     String(F("Saved and active.")), restartRequired);
}


// GET /api/status: live status as JSON, polled by the page every second. Reading it resets the maximums.
inline void status() {
  if (!authorized()) return;
  String json = F("{\"wifi\":");
  json += jsonString(WiFi.status() == WL_CONNECTED ?
    WiFi.SSID() + ", " + WiFi.localIP().toString() + ", " +
    WiFi.RSSI() + " dBm" : String(F("not connected")));
  json += F(",\"last\":");
  json += ringCount ? String((millis() - lastRing) / 1000) : String(-1);
  json += F(",\"level\":"); json += String(maximumLevel, 5);
  json += F(",\"purity\":"); json += String(maximumPurity, 3);
  json += F(",\"changes\":"); json += maximumChanges;
  json += F(",\"pcs\":"); json += pc::connectedCount();
  json += F(",\"memory\":"); json += ESP.getFreeHeap();
  // Result of the last call to each external service ("never sent" until the first ring).
  json += F(",\"pushover\":"); json += jsonString(pushoverResult);
  json += F(",\"webhook\":"); json += jsonString(webhookResult);
  json += '}';
  microphone::resetMaximums();
  web.sendHeader("Cache-Control", "no-store");
  web.send(200, "application/json", json);
}


// GET /api/networks: nearby Wi-Fi networks as JSON. The scan runs in the background: {"ready":false} until done.
inline void networks() {
  if (!authorized()) return;
  int count = WiFi.scanComplete();
  if (count < 0) {
    if (count == WIFI_SCAN_FAILED) WiFi.scanNetworks(true);
    web.send(200, "application/json", F("{\"ready\":false}"));
    return;
  }
  String json = F("{\"ready\":true,\"networks\":[");
  bool first = true;
  for (int i = 0; i < count && i < 20; i++) {
    if (!WiFi.SSID(i).length()) continue;
    if (!first) json += ',';
    first = false;
    json += F("{\"name\":");
    json += jsonString(WiFi.SSID(i));
    json += F(",\"signal\":");
    json += WiFi.RSSI(i);
    json += '}';
  }
  WiFi.scanDelete();
  web.send(200, "application/json", json + "]}");
}


// Turns on the open setup network "Intercom-XXXX" (XXXX from the chip id) and its DNS.
inline void startAP() {
  if (isAPActive) return;
  char accessPointName[24];
  snprintf(accessPointName, sizeof(accessPointName),
           "Intercom-%04X", (unsigned)(ESP.getChipId() & 0xFFFF));
  WiFi.mode(cfg.ssid[0] ? WIFI_AP_STA : WIFI_AP);
  WiFi.softAPConfig(IPAddress(192, 168, 4, 1),
                    IPAddress(192, 168, 4, 1),
                    IPAddress(255, 255, 255, 0));
  WiFi.softAP(accessPointName);  // open: only reachable in setup mode
  dns.setErrorReplyCode(DNSReplyCode::NoError);
  dns.start(53, "*", WiFi.softAPIP());
  isAPActive = true;
  Serial.printf("Setup network: %s, http://192.168.4.1\n",
                accessPointName);
}

// Turns the setup network off and keeps only the home Wi-Fi connection.
inline void stopAP() {
  if (!isAPActive) return;
  dns.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  isAPActive = false;
  Serial.println("Setup network stopped");
}


// Registers the web routes and starts the server. Unknown paths are redirected to the portal
// on the setup network (captive portal behaviour) and answered with 404 elsewhere.
inline void begin() {
  snprintf(csrfToken, sizeof(csrfToken), "%08lx",
           (unsigned long)RANDOM_REG32);
  // The server only keeps the request headers that are listed here.
  web.collectHeaders("Authorization", "X-Intercom");

  // Pages
  web.on("/", HTTP_GET, [] {
    if (fromAP() && web.hostHeader() != WiFi.softAPIP().toString()) {
      web.sendHeader("Location", "http://192.168.4.1/");
      web.send(302);
      return;
    }
    if (fromAP()) setupPage();   // Simple Wi-Fi setup
    else serveApp();
  });
  web.on("/settings", HTTP_GET, serveApp);   // Full portal, also reachable from the setup network
  web.on("/wifi", HTTP_POST, saveWifi);      // Form of the setup page

  // JSON API
  web.on("/api/login", HTTP_POST, login);
  web.on("/api/logout", HTTP_POST, [] { if (authorized(true)) logout(); });
  web.on("/api/form", HTTP_GET, sendForm);
  web.on("/api/save", HTTP_POST, save);
  web.on("/api/status", HTTP_GET, status);
  web.on("/api/networks", HTTP_GET, networks);
  web.on("/api/test", HTTP_POST, [] {
    if (authorized(true)) {
      ring("test");
      web.send(200, "text/plain", "Test ring sent");
    }
  });
  web.on("/api/restart", HTTP_POST, [] {
    if (authorized(true)) {
      restartAt = millis() + 500;
      web.send(200, "text/plain", "Restarting");
    }
  });
  web.on("/api/reset", HTTP_POST, [] {
    if (authorized(true)) {
      eraseConfig();
      restartAt = millis() + 500;
      web.send(200, "text/plain", "Settings erased; restarting");
    }
  });
  web.on("/api/update", HTTP_POST, updateDone, updateUpload);

  web.onNotFound([] {
    if (fromAP()) {
      web.sendHeader("Location", "http://192.168.4.1/");
      web.send(302);
    } else {
      web.send(404, "text/plain", "Not found");
    }
  });
  web.begin();
}

// Call from loop(): serves web and DNS requests and performs a scheduled restart.
inline void cycle() {
  if (isAPActive) dns.processNextRequest();
  web.handleClient();
  if (restartAt && (int32_t)(millis() - restartAt) >= 0) restart();
}
}  // namespace portal
