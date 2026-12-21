#include "netservice.h"
#include "config.h"
#include "settings.h"
#include "web_page.h"
#include <ESPmDNS.h>
#include <SD.h>
#include <WebServer.h>
#include <WiFi.h>
#include <Update.h>
#include "ui.h"

#ifndef OTA_PASSWORD
#error "Set OTA_PASSWORD in secrets.ini (see ota_flags)"
#endif

namespace {
WebServer web(80);
Net::Phase ph = Net::Phase::Off;
bool hotspot = false;
bool fallback = false;
uint32_t connectStart = 0;
String activityText;
uint32_t rev = 0;
uint64_t usedBytes = 0, totalBytes = 0;

// Upload in progress (WebServer handles one request at a time)
constexpr size_t UPLOAD_BUF = 32 * 1024;   // batch SD writes: much faster than 1.4 KB chunks
File upFile;
String upName, upError;
uint8_t* upBuf = nullptr;
size_t upFill = 0;
uint32_t upBytes = 0, upLastNote = 0;

void setActivity(const String& s) { activityText = s; rev++; }

// "DecoPlayer-AB12": unique per board, from the chip's MAC address
String hotspotName() {
    char name[32];
    const uint64_t mac = ESP.getEfuseMac();
    snprintf(name, sizeof name, "%s%04X", HOTSPOT_PREFIX, (unsigned)((mac >> 32) & 0xFFFF));
    return name;
}

String human(uint64_t b) {
    char buf[16];
    if (b >= 1073741824ULL)  snprintf(buf, sizeof buf, "%.1f GB", b / 1073741824.0);
    else if (b >= 1048576ULL) snprintf(buf, sizeof buf, "%.1f MB", b / 1048576.0);
    else                      snprintf(buf, sizeof buf, "%u KB", (unsigned)(b / 1024));
    return buf;
}

void refreshUsage() {
    totalBytes = SD.totalBytes();
    usedBytes = SD.usedBytes();
    rev++;
}

String jsonEsc(const String& s) {
    String o;
    o.reserve(s.length() + 8);
    for (char c : s) {
        if (c == '"' || c == '\\') { o += '\\'; o += c; }
        else if ((uint8_t)c < 0x20) o += ' ';
        else o += c;
    }
    return o;
}

// Plain file name in the card root: no paths, no hidden files, sane length
bool validName(const String& n) {
    if (n.length() == 0 || n.length() > 120 || n[0] == '.') return false;
    for (char c : n) if (c == '/' || c == '\\' || c == ':' || (uint8_t)c < 0x20) return false;
    return true;
}

String baseName(const String& n) {
    const int cut = max(n.lastIndexOf('/'), n.lastIndexOf('\\'));
    return cut >= 0 ? n.substring(cut + 1) : n;
}

bool isMp3(const String& n) {
    return n.length() > 4 && n.substring(n.length() - 4).equalsIgnoreCase(".mp3");
}

// ------------------------------------------------------------------ handlers
void handlePage() { web.send_P(200, "text/html", WEB_PAGE); }

void handleFiles() {
    String j = "{\"files\":[";
    File root = SD.open("/");
    bool first = true;
    for (File f = root.openNextFile(); f; f = root.openNextFile()) {
        if (!f.isDirectory()) {
            const String n = baseName(f.name());
            if (!first) j += ',';
            first = false;
            j += "{\"name\":\"" + jsonEsc(n) + "\",\"size\":" + String((uint32_t)f.size()) + "}";
        }
        f.close();
    }
    root.close();
    char tail[224];
    snprintf(tail, sizeof tail, "],\"used\":%llu,\"total\":%llu,\"signal\":\"%s\",\"version\":\"%s\"}",
             (unsigned long long)usedBytes, (unsigned long long)totalBytes, Net::signal().c_str(),
             firmwareVersion().c_str());
    j += tail;
    web.send(200, "application/json", j);
}

void uploadCleanup(bool keep) {
    if (upFile) upFile.close();
    const String part = "/" + upName + ".part";
    if (keep) {
        const String final = "/" + upName;
        if (SD.exists(final)) SD.remove(final);   // replace an existing file
        if (!SD.rename(part, final)) upError = "Could not finish saving the file";
    } else if (upName.length()) {
        SD.remove(part);
    }
}

bool flushUpload() {
    if (!upFill) return true;
    const bool ok = upFile.write(upBuf, upFill) == upFill;
    upFill = 0;
    return ok;
}

void handleUploadChunk() {
    HTTPUpload& up = web.upload();
    if (up.status == UPLOAD_FILE_START) {
        upError = "";
        upName = baseName(up.filename);
        upFill = 0;
        upBytes = 0;
        if (!validName(upName)) { upError = "Invalid file name"; return; }
        if (!isMp3(upName)) { upError = "Only .mp3 files can be uploaded"; return; }
        if (!upBuf) upBuf = (uint8_t*)ps_malloc(UPLOAD_BUF);
        if (!upBuf) { upError = "Out of memory"; return; }
        upFile = SD.open("/" + upName + ".part", FILE_WRITE);
        if (!upFile) { upError = "Cannot create the file on the card"; return; }
        setActivity("Receiving " + upName);
    } else if (up.status == UPLOAD_FILE_WRITE) {
        if (upError.length() || !upFile) return;
        size_t off = 0;
        while (off < up.currentSize) {
            const size_t n = min(UPLOAD_BUF - upFill, up.currentSize - off);
            memcpy(upBuf + upFill, up.buf + off, n);
            upFill += n;
            off += n;
            if (upFill == UPLOAD_BUF && !flushUpload()) { upError = "Card full or write error"; return; }
        }
        upBytes += up.currentSize;
        if (millis() - upLastNote > 500) {
            upLastNote = millis();
            setActivity(human(upBytes) + "  " + upName);
        }
    } else if (up.status == UPLOAD_FILE_END) {
        if (!upError.length() && upFile && !flushUpload()) upError = "Card full or write error";
        uploadCleanup(!upError.length() && upFile);
        if (!upError.length()) setActivity("Received " + upName + " (" + human(upBytes) + ")");
    } else if (up.status == UPLOAD_FILE_ABORTED) {
        upError = "Upload interrupted";
        uploadCleanup(false);
        setActivity("Upload interrupted: " + upName);
    }
}

void handleUploadDone() {
    refreshUsage();
    if (upError.length()) {
        setActivity(upError);
        web.send(400, "text/plain", upError);
    } else {
        web.send(200, "text/plain", "Uploaded " + upName);
    }
}

void handleDelete() {
    const String n = web.arg("name");
    if (!validName(n)) { web.send(400, "text/plain", "Invalid file name"); return; }
    if (!SD.exists("/" + n)) { web.send(404, "text/plain", "File not found"); return; }
    if (!SD.remove("/" + n)) { web.send(500, "text/plain", "Could not delete " + n); return; }
    refreshUsage();
    setActivity("Deleted " + n);
    web.send(200, "text/plain", "Deleted " + n);
}

void handleGetSettings() {
    const SettingsData& d = Settings::data;
    String j = "{\"mode\":\"";
    j += d.wifiHome ? "home" : "hotspot";
    j += "\",\"ssid\":\"" + jsonEsc(d.ssid) + "\",\"hotspot\":\"" + jsonEsc(hotspotName()) +
         "\",\"apPass\":\"" + jsonEsc(d.apPass) + "\",\"activeHotspot\":" + (hotspot ? "true" : "false") + "}";
    web.send(200, "application/json", j);
}

void handleSaveSettings() {
    SettingsData& d = Settings::data;
    if (web.hasArg("mode")) d.wifiHome = web.arg("mode") != "hotspot";
    if (web.hasArg("ssid")) d.ssid = web.arg("ssid");
    if (web.arg("wifiPass").length()) d.wifiPass = web.arg("wifiPass");
    if (web.arg("apPass").length() >= 8) d.apPass = web.arg("apPass");
    Settings::saveNow();
    setActivity("Settings saved");
    web.send(200, "text/plain", "Saved. Changes apply next time WiFi transfer starts.");
}

void handleDownload() {
    const String n = web.arg("name");
    if (!validName(n)) { web.send(400, "text/plain", "Invalid file name"); return; }
    File f = SD.open("/" + n, FILE_READ);
    if (!f || f.isDirectory()) { web.send(404, "text/plain", "File not found"); return; }
    String safe = n;
    safe.replace('"', '_');
    web.sendHeader("Content-Disposition", "attachment; filename=\"" + safe + "\"");
    web.streamFile(f, isMp3(n) ? "audio/mpeg" : "application/octet-stream");
    f.close();
    setActivity("Sent " + n);
}


// ------------------------------------------------- firmware update over WiFi
// PlatformIO env "ota" POSTs firmware.bin here with curl. The PC only makes an
// outgoing connection, so VPNs and firewalls on the PC don't get in the way.
// Writes go to the inactive app slot; the old firmware stays until it's verified.
String fwError;
bool fwStarted = false;
int fwTotal = 0;
uint32_t fwWritten = 0;

void handleFirmwareChunk() {
    HTTPUpload& up = web.upload();
    if (up.status == UPLOAD_FILE_START) {
        fwError = "";
        fwStarted = false;
        fwWritten = 0;
        if (web.arg("key") != OTA_PASSWORD) { fwError = "Wrong update password"; return; }
        fwTotal = web.clientContentLength();   // includes a little multipart overhead
        if (!Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH)) { fwError = Update.errorString(); return; }
        fwStarted = true;
        Serial.printf("OTA: receiving firmware (%d bytes)\n", fwTotal);
        UI::showMessage("Updating", "Do not power off");
        UI::showProgress(0);
    } else if (up.status == UPLOAD_FILE_WRITE) {
        if (!fwStarted || fwError.length()) return;
        if (Update.write(up.buf, up.currentSize) != up.currentSize) { fwError = Update.errorString(); return; }
        fwWritten += up.currentSize;
        if (fwTotal > 0) UI::showProgress((int)min<uint64_t>(99, fwWritten * 100ULL / fwTotal));
    } else if (up.status == UPLOAD_FILE_END) {
        if (fwStarted && !fwError.length() && !Update.end(true)) fwError = Update.errorString();
    } else if (up.status == UPLOAD_FILE_ABORTED) {
        if (fwStarted) Update.abort();
        fwError = "Upload interrupted";
    }
}

void handleFirmwareDone() {
    if (fwError.length() || !fwStarted) {
        if (fwStarted) Update.abort();
        const String msg = fwError.length() ? fwError : String("No firmware received");
        Serial.printf("OTA: failed (%s)\n", msg.c_str());
        if (fwStarted) UI::showMessage("Update failed", msg.c_str());   // old firmware still runs
        setActivity("Update failed: " + msg);
        web.send(fwError == "Wrong update password" ? 403 : 400, "text/plain", "Update failed: " + msg + "\n");
        return;
    }
    Serial.printf("OTA: %u bytes written and verified, restarting\n", (unsigned)fwWritten);
    UI::showProgress(100);
    UI::showMessage("Update done", "Restarting...");
    web.send(200, "text/plain", "Update OK (" + String(fwWritten) + " bytes). Player is restarting.\n");
    delay(500);   // let the response reach the PC
    ESP.restart();
}

// Interrupted uploads leave NAME.mp3.part behind; nothing can resume them.
void removeStaleParts() {
    File root = SD.open("/");
    if (!root) return;
    String stale[16];
    int n = 0;
    for (File f = root.openNextFile(); f && n < 16; f = root.openNextFile()) {
        const String name = baseName(f.name());
        if (!f.isDirectory() && name.endsWith(".part")) stale[n++] = "/" + name;
        f.close();
    }
    root.close();
    for (int i = 0; i < n; i++) {
        Serial.printf("WiFi: removing unfinished upload %s\n", stale[i].c_str());
        SD.remove(stale[i]);
    }
}

void startServer(IPAddress ip) {
    static bool routesAdded = false;   // WebServer keeps handlers across stop()/begin()
    if (!routesAdded) {
        web.on("/", HTTP_GET, handlePage);
        web.on("/api/files", HTTP_GET, handleFiles);
        web.on("/api/upload", HTTP_POST, handleUploadDone, handleUploadChunk);
        web.on("/api/delete", HTTP_POST, handleDelete);
        web.on("/api/download", HTTP_GET, handleDownload);
        web.on("/api/settings", HTTP_GET, handleGetSettings);
        web.on("/api/settings", HTTP_POST, handleSaveSettings);
        web.on("/api/firmware", HTTP_POST, handleFirmwareDone, handleFirmwareChunk);
        web.onNotFound([] { web.send(404, "text/plain", "Not found"); });
        routesAdded = true;
    }
    removeStaleParts();
    web.begin();
    if (MDNS.begin("decoplayer")) MDNS.addService("http", "tcp", 80);
    refreshUsage();
    ph = Net::Phase::Running;
    setActivity("Ready. " + Net::cardUsage());
    Serial.printf("WiFi transfer ready: %s (%s)\n", Net::url().c_str(), hotspot ? "hotspot" : "home network");
    if (!hotspot) Serial.printf("WiFi: signal %s\n", Net::signal().c_str());
}

void startHotspot() {
    WiFi.disconnect(true);
    WiFi.mode(WIFI_AP);
    const String& pass = Settings::data.apPass;
    WiFi.softAP(hotspotName().c_str(), pass.length() >= 8 ? pass.c_str() : nullptr);
    hotspot = true;
    startServer(WiFi.softAPIP());
}
}

namespace Net {
void start() {
    if (ph != Phase::Off) return;
    fallback = false;
    activityText = "";
    WiFi.persistent(false);
    if (Settings::data.wifiHome && Settings::data.ssid.length()) {
        hotspot = false;
        WiFi.mode(WIFI_STA);
        WiFi.setHostname("decoplayer");
        WiFi.begin(Settings::data.ssid.c_str(), Settings::data.wifiPass.c_str());   // DHCP
        WiFi.setSleep(false);   // full speed while transferring (WiFi is off otherwise)
        connectStart = millis();
        ph = Phase::Connecting;
        Serial.printf("WiFi: joining %s\n", Settings::data.ssid.c_str());
    } else {
        fallback = Settings::data.wifiHome;   // home chosen but no network configured
        startHotspot();
    }
    rev++;
}

void stop() {
    if (ph == Phase::Off) return;
    if (ph == Phase::Running) {
        web.stop();
        MDNS.end();
    }
    if (upFile) uploadCleanup(false);
    WiFi.disconnect(true);
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_OFF);
    ph = Phase::Off;
    rev++;
    Serial.println("WiFi: off");
}

void loop() {
    if (ph == Phase::Connecting) {
        if (WiFi.status() == WL_CONNECTED) {
            startServer(WiFi.localIP());
        } else if (millis() - connectStart > WIFI_CONNECT_TIMEOUT_MS) {
            Serial.printf("WiFi: home network failed (status %d), starting hotspot\n", (int)WiFi.status());
            const int found = WiFi.scanNetworks();   // was the network even in range?
            bool seen = false;
            for (int i = 0; i < found; i++) {
                if (WiFi.SSID(i) == Settings::data.ssid) {
                    Serial.printf("WiFi: %s seen at %d dBm, channel %d\n",
                                  WiFi.SSID(i).c_str(), WiFi.RSSI(i), WiFi.channel(i));
                    seen = true;
                }
            }
            if (!seen) Serial.printf("WiFi: %s not found (%d networks in range)\n",
                                     Settings::data.ssid.c_str(), found);
            WiFi.scanDelete();
            fallback = true;
            startHotspot();
        }
    } else if (ph == Phase::Running) {
        web.handleClient();
        static uint32_t lastCheck = 0;
        static int shown = 0;
        if (!hotspot && millis() - lastCheck > 3000) {   // refresh the signal line
            lastCheck = millis();
            const int r = WiFi.RSSI();
            if (abs(r - shown) >= 3) { shown = r; rev++; }
        }
    }
}

// "good (-58 dBm)". Below about -75 dBm uploads slow down and can stall.
String signal() {
    if (ph != Phase::Running || hotspot) return "";
    const int r = WiFi.RSSI();
    const char* q = r >= -60 ? "strong" : r >= -70 ? "good" : r >= -78 ? "weak" : "very weak";
    char b[32];
    snprintf(b, sizeof b, "%s (%d dBm)", q, r);
    return b;
}

bool   active()    { return ph != Phase::Off; }
Phase  phase()     { return ph; }
bool   isHotspot() { return hotspot; }
bool   fellBack()  { return fallback; }
String activity()  { return activityText; }
uint32_t revision() { return rev; }

String networkName() {
    return hotspot ? hotspotName() : Settings::data.ssid;
}

String url() {
    if (ph != Phase::Running) return "";
    return "http://" + (hotspot ? WiFi.softAPIP() : WiFi.localIP()).toString();
}

String cardUsage() {
    return human(usedBytes) + " used of " + human(totalBytes);
}
}
