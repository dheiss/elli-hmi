#include "timekeeper.h"
#include "config.h"
#include "net_wifi.h"
#include <time.h>

namespace Timekeeper {

static bool     s_started = false;
static bool     s_synced  = false;
static uint32_t s_syncAt  = 0;
static uint32_t s_lastTry = 0;

static bool haveTime(struct tm &out) {
    time_t now = time(nullptr);
    if (now < 1600000000) return false;      // vor 2020 = offensichtlich ungesetzt
    localtime_r(&now, &out);
    return true;
}

void begin() {
    if (s_started) return;
    const Config &c = Cfg::get();
    configTzTime(c.timezone, c.ntpServer);
    s_started = true;
    s_lastTry = millis();
    Serial.printf("[zeit] NTP %s, Zone %s\n", c.ntpServer, c.timezone);
}

void loop() {
    if (!Net::isConnected()) return;
    if (!s_started) { begin(); return; }
    if (s_synced) return;
    if (millis() - s_lastTry < 2000) return;
    s_lastTry = millis();

    struct tm tm;
    if (haveTime(tm)) {
        s_synced = true;
        s_syncAt = millis();
        Serial.printf("[zeit] abgeglichen: %s\n", text().c_str());
    }
}

bool     isSynced() { return s_synced; }
uint32_t syncedAt() { return s_syncAt; }

int hour() {
    struct tm tm;
    if (!haveTime(tm)) return -1;
    return tm.tm_hour;
}

String text() {
    struct tm tm;
    if (!haveTime(tm)) return String("nicht synchronisiert");
    char buf[32];
    strftime(buf, sizeof(buf), "%H:%M:%S", &tm);
    return String(buf);
}

bool isNight() {
    const Config &c = Cfg::get();
    if (!c.nightDim) return false;
    const int h = hour();
    if (h < 0) return false;                 // ohne gueltige Zeit nicht raten

    if (c.nightFrom == c.nightTo) return false;
    if (c.nightFrom < c.nightTo)             // z. B. 1 bis 5
        return h >= c.nightFrom && h < c.nightTo;
    return h >= c.nightFrom || h < c.nightTo;  // ueber Mitternacht, z. B. 22 bis 6
}

} // namespace Timekeeper
