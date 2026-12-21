#include "library.h"
#include "config.h"
#include <SD.h>
#include <algorithm>
#include <vector>

namespace {
std::vector<String> tracks;

bool isMp3(const String& n) {
    return n.length() > 4 && !n.startsWith(".") &&
           n.substring(n.length() - 4).equalsIgnoreCase(".mp3");
}

// Natural, case-insensitive compare: "Track 2" < "Track 10"
bool naturalLess(const String& as, const String& bs) {
    const char* a = as.c_str();
    const char* b = bs.c_str();
    while (*a && *b) {
        if (isdigit(*a) && isdigit(*b)) {
            while (*a == '0') a++;
            while (*b == '0') b++;
            const char* ea = a; while (isdigit(*ea)) ea++;
            const char* eb = b; while (isdigit(*eb)) eb++;
            if (ea - a != eb - b) return (ea - a) < (eb - b);
            for (; a < ea; a++, b++) if (*a != *b) return *a < *b;
            continue;
        }
        const int ca = tolower(*a), cb = tolower(*b);
        if (ca != cb) return ca < cb;
        a++; b++;
    }
    return *a == 0 && *b != 0;
}
}

namespace Library {
int scan() {
    tracks.clear();
    File root = SD.open("/");
    if (!root || !root.isDirectory()) {
        Serial.printf("Library: cannot open root (open=%d)\n", (bool)root);
        return 0;
    }
    for (File f = root.openNextFile(); f; f = root.openNextFile()) {
        String n = f.name();
        const int slash = n.lastIndexOf('/');
        if (slash >= 0) n = n.substring(slash + 1);
        const bool add = !f.isDirectory() && isMp3(n);
        Serial.printf("Library: %s %s\n", add ? "+" : "-", n.c_str());
        if (add) tracks.push_back(n);
        f.close();
        if (tracks.size() >= MAX_TRACKS) break;
    }
    root.close();
    std::sort(tracks.begin(), tracks.end(), naturalLess);
    Serial.printf("Library: %u tracks\n", (unsigned)tracks.size());
    return (int)tracks.size();
}

int count() { return (int)tracks.size(); }

String fileName(int i) { return (i >= 0 && i < count()) ? tracks[i] : String(); }

String path(int i) { return "/" + fileName(i); }

String displayName(int i) {
    String n = fileName(i);
    if (n.length() > 4) n.remove(n.length() - 4);
    n.replace('_', ' ');
    return n;
}

int indexOf(const String& name) {
    for (int i = 0; i < count(); i++) if (tracks[i] == name) return i;
    return -1;
}
}
