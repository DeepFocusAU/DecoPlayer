#include "ui.h"
#include "battery.h"
#include "config.h"
#include "display.h"
#include "library.h"
#include "netservice.h"
#include "player.h"
#include "power.h"
#include "settings.h"
#include <WiFi.h>

using Display::W;
using Display::H;

namespace {
// High-contrast palette for viewing through a housing window underwater
namespace Col {
constexpr uint16_t BG     = 0x0000;
constexpr uint16_t FG     = 0xFFFF;
constexpr uint16_t DIM    = 0x8410;
constexpr uint16_t PANEL  = 0x2945;
constexpr uint16_t ACCENT = 0xFFE0;   // yellow highlight
constexpr uint16_t BAR    = 0x07FF;   // cyan
constexpr uint16_t WARN   = 0xF800;
constexpr uint16_t GOOD   = 0x07E0;
}

constexpr int CHARS = 26;        // text size 2 = 12 px per char across 320 px
constexpr int ROW_H = 22;
constexpr int LIST_Y = 30;

enum class Screen : uint8_t { NowPlaying, Files, Settings, Transfer };
Screen screen = Screen::NowPlaying;
bool fullRedraw = true;
bool screenOn = true;
uint32_t lastInput = 0;
uint32_t lastFrame = 0;

// ------------------------------------------------------------- drawing helpers
void text(int x, int y, const String& s, uint8_t size, uint16_t fg, uint16_t bg, int padTo = 0) {
    String t = s;
    while ((int)t.length() < padTo) t += ' ';
    tft.setTextSize(size);
    tft.setTextColor(fg, bg);
    tft.setCursor(x, y);
    tft.print(t);
}

void centered(int y, const String& s, uint8_t size, uint16_t fg, uint16_t bg) {
    tft.fillRect(0, y, W, 8 * size, bg);
    const int w = s.length() * 6 * size;
    text(max(0, (W - w) / 2), y, s, size, fg, bg);
}

String fit(const String& s, int maxChars) {
    if ((int)s.length() <= maxChars) return s;
    return s.substring(0, maxChars - 2) + "..";
}

String clock(uint32_t ms) {
    const uint32_t t = ms / 1000;
    char buf[12];
    if (t >= 3600) snprintf(buf, sizeof buf, "%u:%02u:%02u", (unsigned)(t / 3600), (unsigned)(t / 60 % 60), (unsigned)(t % 60));
    else           snprintf(buf, sizeof buf, "%02u:%02u", (unsigned)(t / 60), (unsigned)(t % 60));
    return buf;
}

void header(const String& title) {
    tft.fillRect(0, 0, W, 24, Col::BG);
    text(6, 4, title, 2, Col::FG, Col::BG);
    tft.drawFastHLine(0, 25, W, Col::PANEL);
}

void drawBattery(int pct) {
    const uint16_t c = pct <= 10 ? Col::WARN : (pct <= 25 ? Col::ACCENT : Col::GOOD);
    char buf[6];
    snprintf(buf, sizeof buf, "%3d%%", pct);
    text(230, 4, buf, 2, Col::FG, Col::BG);
    const int x = 284, y = 5;
    tft.drawRect(x, y, 28, 14, Col::FG);
    tft.fillRect(x + 28, y + 4, 3, 6, Col::FG);
    tft.fillRect(x + 2, y + 2, 24, 10, Col::BG);
    tft.fillRect(x + 2, y + 2, max(1, pct * 24 / 100), 10, c);
}

void footer(const char* hint) {
    tft.fillRect(0, 214, W, 26, Col::PANEL);
    text(6, 220, hint, 2, Col::FG, Col::PANEL);
}

// Generic list row: highlighted rows are inverted (yellow bar)
void listRow(int slot, const String& label, bool selected) {
    const int y = LIST_Y + slot * ROW_H;
    const uint16_t bg = selected ? Col::ACCENT : Col::BG;
    const uint16_t fg = selected ? Col::BG : Col::FG;
    tft.fillRect(0, y, W, ROW_H, bg);
    text(8, y + 3, fit(label, CHARS - 1), 2, fg, bg);
}

// =============================================================== NOW PLAYING
enum Ctrl : uint8_t { VolDown, VolUp, Prev, PlayStop, Next, Speed, Files, Menu, CTRL_COUNT };
int ctrl = PlayStop;

struct NpCache {
    int track = -2, count = -1, state = -1, elapsed = -1, total = -1, prog = -1;
    int vol = -1, speed = -1, batt = -1, ctrl = -1, err = -1;
} np;

constexpr int CTRL_Y = 196;
constexpr int CTRL_W = W / CTRL_COUNT;   // 40 px

void iconSpeaker(int cx, int cy, uint16_t c) {
    tft.fillRect(cx - 11, cy - 4, 6, 9, c);
    tft.fillTriangle(cx - 5, cy - 4, cx + 1, cy - 10, cx + 1, cy + 10, c);
    tft.fillTriangle(cx - 5, cy - 4, cx - 5, cy + 4, cx + 1, cy + 10, c);
}

void drawControl(int i, const Player::Status& s) {
    const int x = i * CTRL_W;
    const bool sel = i == ctrl;
    const uint16_t bg = sel ? Col::ACCENT : Col::BG;
    const uint16_t fg = sel ? Col::BG : Col::FG;
    tft.fillRect(x, CTRL_Y, CTRL_W, H - CTRL_Y, Col::BG);
    if (sel) tft.fillRoundRect(x + 2, CTRL_Y + 2, CTRL_W - 4, H - CTRL_Y - 4, 6, Col::ACCENT);
    const int cx = x + CTRL_W / 2, cy = CTRL_Y + (H - CTRL_Y) / 2;

    switch (i) {
        case VolDown:
            iconSpeaker(cx - 2, cy, fg);
            tft.fillRect(cx + 4, cy - 1, 9, 3, fg);
            break;
        case VolUp:
            iconSpeaker(cx - 2, cy, fg);
            tft.fillRect(cx + 4, cy - 1, 9, 3, fg);
            tft.fillRect(cx + 7, cy - 4, 3, 9, fg);
            break;
        case Prev:
            tft.fillRect(cx - 10, cy - 9, 3, 19, fg);
            tft.fillTriangle(cx + 8, cy - 9, cx + 8, cy + 9, cx - 6, cy, fg);
            break;
        case PlayStop:
            if (s.state == Player::State::Playing) tft.fillRect(cx - 8, cy - 8, 17, 17, fg);
            else tft.fillTriangle(cx - 7, cy - 10, cx - 7, cy + 10, cx + 10, cy, fg);
            break;
        case Next:
            tft.fillRect(cx + 7, cy - 9, 3, 19, fg);
            tft.fillTriangle(cx - 8, cy - 9, cx - 8, cy + 9, cx + 6, cy, fg);
            break;
        case Speed:
            text(cx - 12, cy - 7, String(s.speed) + "x", 2, fg, bg);
            break;
        case Files:
            for (int k = 0; k < 3; k++) {
                tft.fillRect(cx - 11, cy - 8 + k * 7, 3, 3, fg);
                tft.fillRect(cx - 5, cy - 8 + k * 7, 16, 3, fg);
            }
            break;
        case Menu:   // gear
            for (int k = 0; k < 8; k++) {
                const float a = k * PI / 4;
                tft.fillCircle(cx + (int)(cosf(a) * 9), cy + (int)(sinf(a) * 9), 3, fg);
            }
            tft.fillCircle(cx, cy, 8, fg);
            tft.fillCircle(cx, cy, 3, bg);
            break;
    }
}

const char* controlLabel(int i, const Player::Status& s) {
    switch (i) {
        case VolDown:  return "VOLUME DOWN";
        case VolUp:    return "VOLUME UP";
        case Prev:     return "PREVIOUS / RESTART";
        case PlayStop: return s.state == Player::State::Playing ? "STOP"
                            : (s.state == Player::State::Paused ? "PLAY (RESUME)" : "PLAY");
        case Next:     return "NEXT TRACK";
        case Speed:    return "SPEED 1x > 2x > 3x";
        case Files:    return "CHOOSE FILE";
        case Menu:     return "SETTINGS / WIFI";
    }
    return "";
}

void drawNowPlaying(bool full) {
    const Player::Status s = Player::status();
    const int count = Library::count();
    if (full) {
        tft.fillScreen(Col::BG);
        tft.drawFastHLine(0, 25, W, Col::PANEL);
        text(6, 142, "VOL", 2, Col::DIM, Col::BG);
        tft.drawRect(6, 118, 308, 14, Col::FG);
        np = NpCache{};
    }
    const bool stateChanged = (int)s.state != np.state;
    const bool speedChanged = s.speed != np.speed;

    if (s.track != np.track || count != np.count) {
        char buf[16];
        if (count == 0) snprintf(buf, sizeof buf, "No files");
        else snprintf(buf, sizeof buf, "%d/%d", s.track + 1, count);
        text(6, 4, buf, 2, Col::FG, Col::BG, 9);

        // Title: two lines, broken at a space when possible
        String name = count == 0 ? String("Add MP3s: Settings > WiFi") : Library::displayName(s.track);
        String l1 = name, l2;
        if ((int)name.length() > CHARS) {
            int cut = name.lastIndexOf(' ', CHARS);
            if (cut < CHARS / 2) cut = CHARS;
            l1 = name.substring(0, cut);
            l2 = fit(name.substring(cut + (name[cut] == ' ' ? 1 : 0)), CHARS);
        }
        text(0, 34, l1, 2, Col::FG, Col::BG, CHARS + 1);
        text(0, 56, l2, 2, Col::FG, Col::BG, CHARS + 1);
        np.track = s.track;
        np.count = count;
    }

    if (stateChanged) {
        const char* st = s.state == Player::State::Playing ? "PLAYING"
                       : s.state == Player::State::Paused ? "STOPPED" : "";
        text(118, 4, st, 2, s.state == Player::State::Playing ? Col::GOOD : Col::ACCENT, Col::BG, 7);
    }

    const int pct = Battery::percent();
    if (pct != np.batt) { drawBattery(pct); np.batt = pct; }

    const int elapsed = s.elapsedMs / 1000;
    if (elapsed != np.elapsed) { text(6, 86, clock(s.elapsedMs), 3, Col::FG, Col::BG, 7); np.elapsed = elapsed; }
    const int total = s.totalMs / 1000;
    if (total != np.total) {
        text(140, 92, total > 0 ? "/ " + clock(s.totalMs) : String("/ --:--"), 2, Col::DIM, Col::BG, 9);
        np.total = total;
    }

    if (speedChanged) {
        const bool fast = s.speed > 1;
        tft.fillRoundRect(256, 82, 58, 30, 6, fast ? Col::ACCENT : Col::BG);
        tft.drawRoundRect(256, 82, 58, 30, 6, fast ? Col::ACCENT : Col::DIM);
        text(267, 86, String(s.speed) + "x", 3, fast ? Col::BG : Col::DIM, fast ? Col::ACCENT : Col::BG);
        np.speed = s.speed;
    }

    const int prog = s.progress * 304 / 1000;
    if (prog != np.prog) {
        tft.fillRect(8, 120, prog, 10, Col::BAR);
        tft.fillRect(8 + prog, 120, 304 - prog, 10, Col::BG);
        np.prog = prog;
    }

    if (s.volume != np.vol) {
        for (int i = 0; i < VOLUME_MAX; i++)
            tft.fillRect(56 + i * 13, 142, 11, 16, i < s.volume ? Col::BAR : Col::PANEL);
        np.vol = s.volume;
    }

    // Label line + control bar
    if (ctrl != np.ctrl || stateChanged || (int)s.error != np.err) {
        if (s.error && s.state == Player::State::Stopped) centered(172, "Cannot play files", 2, Col::WARN, Col::BG);
        else centered(172, controlLabel(ctrl, s), 2, Col::ACCENT, Col::BG);
        np.err = s.error;
    }
    if (np.ctrl < 0) {
        for (int i = 0; i < CTRL_COUNT; i++) drawControl(i, s);
    } else {
        if (ctrl != np.ctrl) { drawControl(np.ctrl, s); drawControl(ctrl, s); }
        if (stateChanged) drawControl(PlayStop, s);
        if (speedChanged) drawControl(Speed, s);
    }
    np.ctrl = ctrl;
    np.state = (int)s.state;
}

void enterScreen(Screen s);

void selectControl() {
    switch (ctrl) {
        case VolDown:  Player::volumeDown(); break;
        case VolUp:    Player::volumeUp(); break;
        case Prev:     Player::prev(); break;
        case PlayStop: Player::togglePlay(); break;
        case Next:     Player::next(); break;
        case Speed:    Player::cycleSpeed(); break;
        case Files:    enterScreen(Screen::Files); break;
        case Menu:     enterScreen(Screen::Settings); break;
    }
}

// ====================================================================== LISTS
int cursor = 0, top = 0;
int drawnCursor = -1, drawnTop = -1, drawnPlaying = -2;

// --------------------------------------------------------------------- FILES
constexpr int FILE_ROWS = 8;

String fileLabel(int item, int playing) {
    if (item == 0) return "< Back";
    const int t = item - 1;
    return String(t == playing ? "\x10 " : "  ") + Library::displayName(t);
}

void drawFiles(bool full) {
    const int items = Library::count() + 1;
    const int playing = Player::status().track;
    if (cursor < top) top = cursor;
    if (cursor >= top + FILE_ROWS) top = cursor - FILE_ROWS + 1;

    if (full) {
        tft.fillScreen(Col::BG);
        header("Files (" + String(Library::count()) + ")");
        footer("MOVE=down  ENTER=play");
        drawnTop = -1;
    }
    if (top != drawnTop || playing != drawnPlaying) {
        for (int r = 0; r < FILE_ROWS; r++) {
            const int item = top + r;
            if (item < items) listRow(r, fileLabel(item, playing), item == cursor);
            else tft.fillRect(0, LIST_Y + r * ROW_H, W, ROW_H, Col::BG);
        }
        // scroll position indicator
        tft.fillRect(W - 4, LIST_Y, 4, FILE_ROWS * ROW_H, Col::PANEL);
        if (items > FILE_ROWS) {
            const int h = max(8, FILE_ROWS * ROW_H * FILE_ROWS / items);
            const int y = LIST_Y + (FILE_ROWS * ROW_H - h) * top / (items - FILE_ROWS);
            tft.fillRect(W - 4, y, 4, h, Col::DIM);
        }
    } else if (cursor != drawnCursor) {
        if (drawnCursor >= top && drawnCursor < top + FILE_ROWS)
            listRow(drawnCursor - top, fileLabel(drawnCursor, playing), false);
        listRow(cursor - top, fileLabel(cursor, playing), true);
    }
    drawnTop = top;
    drawnCursor = cursor;
    drawnPlaying = playing;
}

void filesSelect() {
    if (cursor > 0) {
        Player::play(cursor - 1);
        ctrl = PlayStop;
    }
    enterScreen(Screen::NowPlaying);
}

// ------------------------------------------------------------------ SETTINGS
enum SetItem : uint8_t { SBack, STransfer, SWifi, SScreen, SBright, SSleep };
// Brightness is hidden when the display has no BLK pin: it can't be dimmed.
constexpr SetItem ROWS_ALL[]      = {SBack, STransfer, SWifi, SScreen, SBright, SSleep};
constexpr SetItem ROWS_NO_DIM[]   = {SBack, STransfer, SWifi, SScreen, SSleep};
const SetItem* const SET_ROWS     = TFT_POWER_SWITCH ? ROWS_NO_DIM : ROWS_ALL;
constexpr int SET_COUNT = TFT_POWER_SWITCH ? sizeof ROWS_NO_DIM / sizeof ROWS_NO_DIM[0]
                                           : sizeof ROWS_ALL / sizeof ROWS_ALL[0];
int drawnBatt = -1;

String settingLabel(int i) {
    switch (i) {
        case SBack:   return "< Back";
        case STransfer:    return "WiFi file transfer";
        case SWifi:   return Settings::data.wifiHome ? "WiFi: Home network" : "WiFi: Hotspot";
        case SScreen: return String("Screen off: ") + Settings::screenTimeoutLabel();
        case SBright: return String("Brightness: ") + Settings::brightnessLabel();
        case SSleep:  return "Sleep (power off)";
    }
    return "";
}

void drawSettings(bool full) {
    if (full) {
        tft.fillScreen(Col::BG);
        header("Settings");
        footer("MOVE=down  ENTER=change");
        drawnCursor = -1;
        drawnBatt = -1;
    }
    if (cursor != drawnCursor) {
        for (int i = 0; i < SET_COUNT; i++) listRow(i, settingLabel(SET_ROWS[i]), i == cursor);
        drawnCursor = cursor;
        // info lines
        const int y = LIST_Y + SET_COUNT * ROW_H + 4;
        const String home = Settings::data.ssid.length() ? Settings::data.ssid : String("not set");
        text(8, y + 20, fit("Home WiFi: " + home, CHARS), 2, Col::DIM, Col::BG, CHARS);
        text(8, y + 40, fit("Version " + firmwareVersion(), CHARS), 2, Col::DIM, Col::BG, CHARS);
    }
    const int pct = Battery::percent();
    if (pct != drawnBatt) {
        char buf[40];
        snprintf(buf, sizeof buf, "Battery %.2fV %d%%  Files %d", Battery::volts(), pct, Library::count());
        text(8, LIST_Y + SET_COUNT * ROW_H + 4, buf, 2, Col::DIM, Col::BG, CHARS);
        drawnBatt = pct;
    }
}

void settingsSelect() {
    switch (SET_ROWS[cursor]) {
        case SBack:  enterScreen(Screen::NowPlaying); return;
        case STransfer:   enterScreen(Screen::Transfer); return;
        case SWifi:  Settings::data.wifiHome = !Settings::data.wifiHome; break;
        case SScreen:
            Settings::data.screenTimeoutIdx = (Settings::data.screenTimeoutIdx + 1) % Settings::SCREEN_TIMEOUT_COUNT;
            break;
        case SBright:
            Settings::data.brightnessIdx = (Settings::data.brightnessIdx + 1) % Settings::BRIGHTNESS_COUNT;
            Display::applyBrightness();
            break;
        case SSleep: Power::sleepNow("Sleeping");
    }
    Settings::markDirty();
    drawnCursor = -1;   // redraw rows with new values
}

// ------------------------------------------------------ WIFI FILE TRANSFER
uint32_t drawnRev = UINT32_MAX;

void drawTransfer(bool full) {
    if (!full && Net::revision() == drawnRev) return;
    const bool layoutChange = full || drawnRev == UINT32_MAX;
    drawnRev = Net::revision();
    if (layoutChange) {
        tft.fillScreen(Col::BG);
        header("WiFi file transfer");
        footer("ENTER = WiFi off, exit");
    }
    const SettingsData& d = Settings::data;
    String lines[7];
    uint16_t colors[7] = {Col::ACCENT, Col::FG, Col::FG, Col::ACCENT, Col::FG, Col::DIM, Col::BAR};
    if (Net::phase() == Net::Phase::Connecting) {
        lines[0] = "Joining home WiFi:";
        lines[1] = " " + d.ssid;
        lines[3] = "Hotspot starts if this";
        lines[4] = "fails in 15 seconds";
    } else if (Net::isHotspot()) {
        lines[0] = Net::fellBack() ? "Home WiFi failed. Join:" : "1. On phone, join WiFi:";
        lines[1] = " " + Net::networkName();
        lines[2] = " pass " + (d.apPass.length() >= 8 ? d.apPass : String("(none)"));
        lines[3] = "2. Open in browser:";
        lines[4] = " " + Net::url();
        lines[5] = Net::cardUsage();
    } else {
        lines[0] = "On WiFi " + d.ssid;
        lines[1] = "Signal " + Net::signal();
        lines[2] = "On PC or phone open:";
        colors[1] = WiFi.RSSI() >= -70 ? Col::FG : Col::WARN;
        lines[3] = " " + Net::url();
        lines[4] = " or decoplayer.local";
        lines[5] = Net::cardUsage();
        colors[0] = Col::GOOD;
    }
    lines[6] = Net::activity();
    for (int i = 0; i < 7; i++)
        text(4, LIST_Y + 2 + i * 26, fit(lines[i], CHARS), 2, colors[i], Col::BG, CHARS);
}

void enterTransfer() {
    Player::stopSync();
    Settings::saveNow();
    Net::start();
    drawnRev = UINT32_MAX;
}

void exitTransfer() {
    Net::stop();
    // Files may have been added or deleted: rescan and re-find the last track
    Library::scan();
    const int idx = Library::indexOf(Settings::data.lastTrack);
    Player::cue(idx >= 0 ? idx : 0);
}

// ------------------------------------------------------------------ routing
void enterScreen(Screen s) {
    if (screen == Screen::Transfer && s != Screen::Transfer) exitTransfer();
    switch (s) {
        case Screen::NowPlaying: break;
        case Screen::Files: {
            const int t = Player::status().track;
            cursor = (t >= 0 && t < Library::count()) ? t + 1 : (Library::count() ? 1 : 0);
            top = max(0, cursor - FILE_ROWS / 2);
            break;
        }
        case Screen::Settings: cursor = SBack; break;
        case Screen::Transfer: enterTransfer(); break;
    }
    screen = s;
    fullRedraw = true;
}
}

namespace UI {
void begin() {
    lastInput = millis();
    screen = Screen::NowPlaying;
    fullRedraw = true;
    Display::applyBrightness();
}

uint32_t lastInputMs() { return lastInput; }

void showMessage(const char* line1, const char* line2) {
    Display::applyBrightness();
    tft.fillScreen(Col::BG);
    centered(96, line1, 3, Col::ACCENT, Col::BG);
    if (line2) centered(136, line2, 2, Col::FG, Col::BG);
    fullRedraw = true;
}

void showProgress(int percent) {
    static int drawn = -1;
    percent = constrain(percent, 0, 100);
    if (percent == drawn && percent != 0) return;
    drawn = percent;
    constexpr int x = 30, y = 170, w = 260, h = 18;
    if (percent == 0) tft.drawRect(x, y, w, h, Col::FG);
    const int fill = (w - 4) * percent / 100;
    tft.fillRect(x + 2, y + 2, fill, h - 4, Col::BAR);
    char buf[8];
    snprintf(buf, sizeof buf, "%d%%", percent);
    centered(196, buf, 2, Col::FG, Col::BG);
}

void handle(Button b) {
    lastInput = millis();
    if (!screenOn) {           // first press only wakes the screen
        screenOn = true;
        Display::applyBrightness();
        fullRedraw = true;
        return;
    }
    const bool move = b == Button::Move;
    switch (screen) {
        case Screen::NowPlaying:
            if (move) ctrl = (ctrl + 1) % CTRL_COUNT;
            else selectControl();
            break;
        case Screen::Files:
            if (move) cursor = (cursor + 1) % (Library::count() + 1);
            else filesSelect();
            break;
        case Screen::Settings:
            if (move) cursor = (cursor + 1) % SET_COUNT;
            else settingsSelect();
            break;
        case Screen::Transfer:
            if (!move) enterScreen(Screen::NowPlaying);   // MOVE ignored: avoid accidental exit
            break;
    }
}

void update() {
    const uint32_t now = millis();
    const uint32_t idle = now - lastInput;

    if (screen == Screen::NowPlaying && ctrl != PlayStop && idle > CONTROL_RESET_MS) ctrl = PlayStop;
    if ((screen == Screen::Files || screen == Screen::Settings) && idle > MENU_TIMEOUT_MS)
        enterScreen(Screen::NowPlaying);

    const uint32_t timeout = Settings::screenTimeoutMs();
    if (screenOn && timeout && idle > timeout) {
        screenOn = false;
        Display::setBacklight(0);
    }
    if (!screenOn) return;
    if (now - lastFrame < 50) return;   // max 20 fps
    lastFrame = now;

    const bool full = fullRedraw;
    fullRedraw = false;
    switch (screen) {
        case Screen::NowPlaying: drawNowPlaying(full); break;
        case Screen::Files:      drawFiles(full); break;
        case Screen::Settings:   drawSettings(full); break;
        case Screen::Transfer:        drawTransfer(full); break;
    }
}
}
