// Configuration portal and captive setup network.
#pragma once
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <DNSServer.h>
#include <Updater.h>
#include "version.h"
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
//  - Home network (http://intercom.local): needs user "admin" and the portal password.
// Commands that change something (save, test, restart, reset) also need `csrfToken`, a random
// value embedded in the page, so that another website cannot trigger them.
namespace portal {
inline ESP8266WebServer web(80);
inline DNSServer dns;
inline bool isAPActive = false;   // The setup network is on
inline uint32_t restartAt = 0;    // When not 0, restart the device at this time (millis)
inline char csrfToken[9];         // Random per boot

// Escapes a text so it can be placed inside HTML (also inside an attribute value).
inline String escapeHTML(const char* source) {
  String result;
  for (; *source; source++) {
    switch (*source) {
      case '&': result += F("&amp;"); break;
      case '<': result += F("&lt;"); break;
      case '>': result += F("&gt;"); break;
      case '"': result += F("&quot;"); break;
      default: result += *source;
    }
  }
  return result;
}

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

// Checks the login (not needed on the setup network) and, for commands, the page token.
// When it returns false the response has already been sent.
inline bool authorized(bool command = false) {
#ifdef DEBUG_AUDIO
  Serial.printf("HTTP %s %s from %s\n", web.method() == HTTP_POST ? "POST" : "GET",
                web.uri().c_str(), web.client().remoteIP().toString().c_str());
#endif
  if (!fromAP() &&
      !web.authenticate("admin", cfg.portalPassword)) {
    web.requestAuthentication();
    return false;
  }
  if (command && web.arg("csrfToken") != csrfToken) {
    web.send(403, "text/plain", "Page expired; reload it");
    return false;
  }
  return true;
}

// Sends the HTML of one settings field. Saved secrets are never written into the page:
// the browser only sees whether a value is set.
inline void fieldHTML(const Field& field) {
  String html;
  html.reserve(512);
  if (field.type == YES_NO) {
    html = F("<label class=\"k\"><input type=\"checkbox\" value=\"1\" name=\"");
    html += field.id;
    html += '"';
    if (*(bool*)field.data) html += F(" checked");
    html += F("><span>");
    html += field.name;
    if (field.help[0]) html += String(F("<small>")) + field.help + F("</small>");
    html += F("</span></label>");
  } else if (field.type == CHOICE) {
    html = String(F("<label>")) + field.name +
           F("<select name=\"") + String(field.id) + F("\">");
    String options = field.help;
    for (int start = 0; start <= (int)options.length();) {
      int separator = options.indexOf('|', start);
      if (separator < 0) separator = options.length();
      String option = options.substring(start, separator);
      int equals = option.indexOf('=');
      String value = option.substring(0, equals);
      html += F("<option value=\"");
      html += value;
      html += '"';
      if (value.toInt() == *(int*)field.data) html += F(" selected");
      html += '>';
      html += option.substring(equals + 1);
      html += F("</option>");
      start = separator + 1;
    }
    html += F("</select></label>");
  } else {
    html = String(F("<label>")) + field.name;
    html += F("<input name=\"");
    html += field.id;
    html += '"';
    switch (field.type) {
      case TEXT:
      case ADDRESS:
        html += F(" autocapitalize=\"off\" autocorrect=\"off\" maxlength=\"");
        html += field.size - 1;
        html += F("\" value=\"");
        html += escapeHTML((char*)field.data);
        html += '"';
        break;
      case SECRET:
        html += F(" type=\"password\" autocomplete=\"new-password\" maxlength=\"");
        html += field.size - 1;
        html += F("\" placeholder=\"");
        html += ((char*)field.data)[0] ? F("Saved: leave blank to keep") :
                                          F("Not set");
        html += '"';
        break;
      case INTEGER:
      case DECIMAL:
        html += F(" type=\"number\" min=\"");
        html += field.type == INTEGER ? String((int)field.minimum) :
                                         String(field.minimum, 2);
        html += F("\" max=\"");
        html += field.type == INTEGER ? String((int)field.maximum) :
                                         String(field.maximum, 2);
        html += F("\" step=\"");
        html += field.type == INTEGER ? F("1") : F("any");
        html += F("\" value=\"");
        html += field.type == INTEGER ? String(*(int*)field.data) :
                                         String(*(float*)field.data, 4);
        html += '"';
        break;
      default:
        break;
    }
    html += F(">");
    if (field.help[0])
      html += String(F("<small>")) + field.help + F("</small>");
    html += F("</label>");
  }
  web.sendContent(html);
}

// The main page: live status, buttons and the settings form. It is sent in chunks because it is
// too large to build in RAM. Never send an empty chunk before the end: it would close the page.
// `notice` is an optional message shown at the top (error = red).
inline void page(const String& notice = "", bool error = false) {
  web.sendHeader("Cache-Control", "no-store");
  web.sendHeader("X-Frame-Options", "DENY");
  web.setContentLength(CONTENT_LENGTH_UNKNOWN);
  web.send(200, "text/html",
    F("<!doctype html><html lang=\"en\"><meta charset=\"utf-8\">"
      "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
      "<title>Intercom</title><style>"
      "body{font:16px system-ui;margin:0;background:#eef1f4;color:#20242a}"
      "main{max-width:560px;margin:auto;padding:16px 16px 96px}"
      "h1{font-size:1.5rem}details,.r{background:#fff;border:1px solid #ccd2d9;"
      "border-radius:10px;margin-bottom:12px;padding:12px 16px}summary{font-weight:600}"
      "label{display:block;margin:12px 0}label.k{display:flex;gap:10px}"
      "input,select{width:100%;font:inherit;padding:9px;margin-top:4px}"
      "input[type=checkbox]{width:22px}small{display:block;color:#69717c}"
      "button{font:inherit;border:1px solid #ccd2d9;background:#f6f8fa;color:#20242a;border-radius:8px;padding:10px 14px;margin:4px 6px 4px 0}"
      "summary{padding:4px 0;cursor:pointer}details[open] summary{margin-bottom:4px}"
      ".p{background:#0969da;color:white;border-color:#0969da}.e{border-color:#b42318;color:#b42318}"
      "dl{display:grid;grid-template-columns:auto 1fr;gap:4px 12px}dd{margin:0;text-align:right}"
      ".f{position:fixed;bottom:0;left:0;right:0;background:white;border-top:1px solid #ccd2d9;"
      "padding:12px;text-align:center}.f button{width:100%;max-width:528px}</style>"
      "<main><h1>Intercom</h1>"));

  if (notice.length())
    web.sendContent(String(error ? F("<div class=\"r e\">") : F("<div class=\"r\">")) +
                    notice + F("</div>"));
  if (!fromAP() && !strcmp(cfg.portalPassword, "intercom1234"))
    web.sendContent(F("<div class=\"r e\">The factory portal password is still in use. Change it under Network.</div>"));

  web.sendContent(F("<div class=\"r\"><dl>"
    "<dt>Wi-Fi</dt><dd id=\"wifi\">...</dd>"
    "<dt>Last ring</dt><dd id=\"last\">-</dd>"
    "<dt>Microphone level</dt><dd id=\"level\">-</dd>"
    "<dt>Purity</dt><dd id=\"purity\">-</dd>"
    "<dt>Tone changes</dt><dd id=\"changes\">-</dd>"
    "<dt>Connected PCs</dt><dd id=\"pcs\">-</dd>"
    "<dt>Free memory</dt><dd id=\"memory\">-</dd>"
    "<dt>Firmware</dt><dd>" FIRMWARE_VERSION "</dd></dl>"
    "<button type=\"button\" class=\"p\" onclick=\"runAction('test')\">Test ring</button>"
    "<button type=\"button\" onclick=\"runAction('restart')\">Restart</button>"
    "<button type=\"button\" onclick=\"confirm('Erase all settings?')&&runAction('reset')\">Reset</button>"
    "<p><a href=\"/update\">Update firmware</a></p>"
    "<div id=\"message\"></div></div>"
    "<form method=\"post\" action=\"/save\"><input type=\"hidden\" name=\"csrfToken\" value=\""));
  web.sendContent(csrfToken);
  web.sendContent(F("\">"));

  // One collapsible block per SECTION; the first is open when no Wi-Fi is saved yet.
  bool openDetails = false;
  Field field;
  for (int i = 0; i < FIELD_COUNT; i++) {
    memcpy_P((void*)&field, &FIELDS[i], sizeof(field));   // Field table is in flash
    if (field.type == SECTION) {
      if (openDetails) web.sendContent(F("</details>"));
      web.sendContent((!openDetails && !cfg.ssid[0]) ?
                      F("<details open><summary>") : F("<details><summary>"));
      web.sendContent(field.name);
      web.sendContent(F("</summary>"));
      openDetails = true;
    } else {
      fieldHTML(field);
    }
  }
  web.sendContent(F("</details><div class=\"f\"><button class=\"p\">Save</button></div>"
    "</form></main><script>"
    "const $=i=>document.getElementById(i),token=document.querySelector('[name=csrfToken]').value;"
    "async function runAction(c){const m=$('message');m.textContent='Sending...';try{const r=await fetch('/'+c,{method:'POST',body:new URLSearchParams({csrfToken:token})});m.textContent=r.status+': '+await r.text()}catch(e){m.textContent='Error: '+e}}"
    "async function update(){try{const s=await(await fetch('/status')).json();"
    "$('wifi').textContent=s.wifi;$('last').textContent=s.last<0?'none':s.last+' s ago';"
    "$('level').textContent=s.level.toFixed(4);$('purity').textContent=s.purity.toFixed(2);"
    "$('changes').textContent=s.changes;$('pcs').textContent=s.pcs;"
    "$('memory').textContent=Math.round(s.memory/1024)+' kB'}catch(e){$('wifi').textContent='device unreachable'}"
    "setTimeout(update,1000)}update();"
    "</script></html>"));
  web.sendContent("");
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
    "async function scan(){try{const r=await(await fetch('/networks')).json();"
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
  if (!authorized(true)) return;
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
inline bool updateOk = false;
inline String updateError;

// The login and the page token are both required; the setup network gets no exception.
inline bool updateAllowed() {
  return web.authenticate("admin", cfg.portalPassword) &&
         web.arg("csrfToken") == csrfToken;
}

inline void updatePage() {
  if (!web.authenticate("admin", cfg.portalPassword)) {
    web.requestAuthentication();
    return;
  }
  web.sendHeader("Cache-Control", "no-store");
  String html = F("<!doctype html><html lang=\"en\"><meta charset=\"utf-8\">"
    "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
    "<title>Firmware update</title><body style=\"font:17px system-ui;margin:0;background:#eef1f4\">"
    "<main style=\"max-width:480px;margin:auto;padding:16px\"><h1>Firmware update</h1>"
    "<p>Installed version: <b>" FIRMWARE_VERSION "</b></p>"
    "<p>Choose the <code>.bin</code> file from the GitHub release. The device restarts when done; "
    "settings are kept. Do not unplug it during the update.</p>"
    "<form method=\"post\" enctype=\"multipart/form-data\" action=\"/update?csrfToken=");
  html += csrfToken;
  html += F("\"><p><input type=\"file\" name=\"firmware\" accept=\".bin\" required></p>"
    "<p><button style=\"font:inherit;padding:10px 16px\">Upload and install</button></p></form>"
    "<p><a href=\"/settings\">Back</a></p></main></html>");
  web.send(200, "text/html", html);
}

inline void updateUpload() {
  HTTPUpload& upload = web.upload();
  if (upload.status == UPLOAD_FILE_START) {
    updateOk = false;
    updateError = "";
    if (!updateAllowed()) { updateError = F("not authorized"); return; }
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

inline void updateDone() {
  if (!updateOk && updateError == F("not authorized")) {
    web.send(403, "text/plain", F("Not authorized or page expired; reload it"));
    return;
  }
  web.send(updateOk ? 200 : 500, "text/plain",
           updateOk ? String(F("Update installed. Restarting; reload the page in 20 seconds.")) :
                      String(F("Update failed: ")) + updateError);
  if (updateOk) restartAt = millis() + 1500;
}

// Saves the settings form. Every field is validated; if one is not valid nothing is saved and
// the page shows which ones. Settings that need a restart schedule it.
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
    page(String(F("Nothing was saved. Check: ")) + error, true);
    return;
  }
  if (!saveConfig()) {
    page(F("Flash write failed"), true);
    return;
  }
  microphone::apply();
  if (restartRequired) restartAt = millis() + 2500;
  page(restartRequired ?
       F("Saved. Restarting; reconnect to the home network.") :
       F("Saved and active."));
}

// Live status as JSON, polled by the page every second. Reading it resets the maximums.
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
  json += '}';
  microphone::resetMaximums();
  web.sendHeader("Cache-Control", "no-store");
  web.send(200, "application/json", json);
}

// Nearby Wi-Fi networks as JSON. The scan runs in the background: {"ready":false} until done.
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
  web.on("/", HTTP_GET, [] {
    if (fromAP() && web.hostHeader() != WiFi.softAPIP().toString()) {
      web.sendHeader("Location", "http://192.168.4.1/");
      web.send(302);
      return;
    }
    if (fromAP()) setupPage();
    else if (authorized()) page();
  });
  web.on("/settings", HTTP_GET, [] { if (authorized()) page(); });
  web.on("/wifi", HTTP_POST, saveWifi);
  web.on("/update", HTTP_GET, updatePage);
  web.on("/update", HTTP_POST, updateDone, updateUpload);
  web.on("/save", HTTP_POST, save);
  web.on("/save", HTTP_GET, [] {
    web.sendHeader("Location", "/");
    web.send(302);
  });
  web.on("/status", HTTP_GET, status);
  web.on("/networks", HTTP_GET, networks);
  web.on("/test", HTTP_POST, [] {
    if (authorized(true)) {
      ring("test");
      web.send(200, "text/plain", "Test ring sent");
    }
  });
  web.on("/restart", HTTP_POST, [] {
    if (authorized(true)) {
      restartAt = millis() + 500;
      web.send(200, "text/plain", "Restarting");
    }
  });
  web.on("/reset", HTTP_POST, [] {
    if (authorized(true)) {
      eraseConfig();
      restartAt = millis() + 500;
      web.send(200, "text/plain", "Settings erased; restarting");
    }
  });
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
