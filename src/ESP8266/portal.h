// Configuration portal and captive setup network.
#pragma once
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <DNSServer.h>
#include "config.h"
#include "microphone.h"
#include "notifications.h"

void ring(const char* source);
void restart();

namespace portal {
inline ESP8266WebServer web(80);
inline DNSServer dns;
inline bool isAPActive = false;
inline uint32_t restartAt = 0;
inline char csrfToken[9];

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

inline String jsonString(const String& source) {
  String result = "\"";
  for (char c : source) {
    if (c == '"' || c == '\\') { result += '\\'; result += c; }
    else if ((unsigned char)c < 32) result += ' ';
    else result += c;
  }
  return result + "\"";
}

inline bool fromAP() {
  return isAPActive && web.client().localIP() == WiFi.softAPIP();
}

inline bool authorized(bool command = false) {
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
      "button{font:inherit;border:0;border-radius:8px;padding:10px 14px}"
      ".p{background:#0969da;color:white}.e{border-color:#b42318;color:#b42318}"
      "dl{display:grid;grid-template-columns:auto 1fr;gap:4px 12px}dd{margin:0;text-align:right}"
      ".f{position:fixed;bottom:0;left:0;right:0;background:white;border-top:1px solid #ccd2d9;"
      "padding:12px;text-align:center}.f button{width:100%;max-width:528px}</style>"
      "<main><h1>Intercom</h1>"));

  if (notice.length())
    web.sendContent(String(error ? F("<div class=\"r e\">") : F("<div class=\"r\">")) +
                    notice + F("</div>"));
  if (!strcmp(cfg.portalPassword, "intercom1234"))
    web.sendContent(F("<div class=\"r e\">The factory portal password is still in use. Change it under Network.</div>"));

  web.sendContent(F("<div class=\"r\"><dl>"
    "<dt>Wi-Fi</dt><dd id=\"wifi\">...</dd>"
    "<dt>Last ring</dt><dd id=\"last\">-</dd>"
    "<dt>Microphone level</dt><dd id=\"level\">-</dd>"
    "<dt>Purity</dt><dd id=\"purity\">-</dd>"
    "<dt>Tone changes</dt><dd id=\"changes\">-</dd>"
    "<dt>Connected PCs</dt><dd id=\"pcs\">-</dd>"
    "<dt>Free memory</dt><dd id=\"memory\">-</dd></dl>"
    "<button type=\"button\" onclick=\"command('test')\">Test ring</button>"
    "<button type=\"button\" onclick=\"command('restart')\">Restart</button>"
    "<button type=\"button\" onclick=\"confirm('Erase all settings?')&&command('reset')\">Reset</button>"
    "<div id=\"message\"></div></div>"
    "<form method=\"post\" action=\"/save\"><input type=\"hidden\" name=\"csrfToken\" value=\""));
  web.sendContent(csrfToken);
  web.sendContent(F("\">"));

  bool openDetails = false;
  Field field;
  for (int i = 0; i < FIELD_COUNT; i++) {
    memcpy_P((void*)&field, &FIELDS[i], sizeof(field));
    if (field.type == SECTION) {
      web.sendContent(openDetails ? F("</details>") : F(""));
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
    "async function command(c){const r=await fetch('/'+c,{method:'POST',body:new URLSearchParams({csrfToken:token})});$('message').textContent=await r.text()}"
    "async function update(){try{const s=await(await fetch('/status')).json();"
    "$('wifi').textContent=s.wifi;$('last').textContent=s.last<0?'none':s.last+' s ago';"
    "$('level').textContent=s.level.toFixed(4);$('purity').textContent=s.purity.toFixed(2);"
    "$('changes').textContent=s.changes;$('pcs').textContent=s.pcs;"
    "$('memory').textContent=Math.round(s.memory/1024)+' kB'}catch(e){$('wifi').textContent='device unreachable'}"
    "setTimeout(update,1000)}update();"
    "</script></html>"));
  web.sendContent("");
}

inline void save() {
  if (!authorized(true)) return;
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

inline void startAP() {
  if (isAPActive) return;
  char accessPointName[24];
  snprintf(accessPointName, sizeof(accessPointName),
           "Intercom-%04X", (unsigned)(ESP.getChipId() & 0xFFFF));
  WiFi.mode(cfg.ssid[0] ? WIFI_AP_STA : WIFI_AP);
  WiFi.softAPConfig(IPAddress(192, 168, 4, 1),
                    IPAddress(192, 168, 4, 1),
                    IPAddress(255, 255, 255, 0));
  WiFi.softAP(accessPointName, cfg.portalPassword);
  dns.setErrorReplyCode(DNSReplyCode::NoError);
  dns.start(53, "*", WiFi.softAPIP());
  isAPActive = true;
  Serial.printf("Setup network: %s, http://192.168.4.1\n",
                accessPointName);
}

inline void stopAP() {
  if (!isAPActive) return;
  dns.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  isAPActive = false;
  Serial.println("Setup network stopped");
}

inline void begin() {
  snprintf(csrfToken, sizeof(csrfToken), "%08lx",
           (unsigned long)RANDOM_REG32);
  web.on("/", HTTP_GET, [] {
    if (fromAP() && web.hostHeader() != WiFi.softAPIP().toString()) {
      web.sendHeader("Location", "http://192.168.4.1/");
      web.send(302);
      return;
    }
    if (authorized()) page();
  });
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

inline void cycle() {
  if (isAPActive) dns.processNextRequest();
  web.handleClient();
  if (restartAt && (int32_t)(millis() - restartAt) >= 0) restart();
}
}  // namespace portal
