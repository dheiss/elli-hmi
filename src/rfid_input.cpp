#include "rfid_input.h"
#include "config.h"
#include "led_groups.h"

namespace RfidInput {

static constexpr uint32_t DEBOUNCE_MS = 30;

static LP5024 *s_lp        = nullptr;
static uint8_t s_pin       = 255;
static bool    s_active    = false;
static bool    s_candidate = false;
static uint32_t s_changed  = 0;
static uint32_t s_phase0   = 0;
static bool     s_lastBlue = false;
static bool     s_dirty    = true;
static bool     s_showing  = false;   // zeigt die Gruppe gerade etwas an?

static bool     s_forced     = false;
static uint32_t s_forcedTill = 0;

void begin(LP5024 *lp) {
    s_lp  = lp;
    s_pin = Cfg::get().rfidPin;
    pinMode(s_pin, INPUT_PULLUP);
    s_candidate = s_active = false;
    s_changed   = millis();
    Serial.printf("[rfid] Eingang GPIO%u, aktiv %s\n",
                  s_pin, Cfg::get().rfidActiveLow ? "low" : "high");
}

bool raw() { return s_pin != 255 && digitalRead(s_pin) == HIGH; }

bool active() {
    if (s_forced) {
        if ((int32_t)(millis() - s_forcedTill) < 0) return true;
        s_forced = false;              // abgelaufen, wieder dem Eingang folgen
    }
    return s_active;
}

void forceActive(bool on, uint32_t ms) {
    s_forced     = on;
    s_forcedTill = on ? (millis() + ms) : 0;
    s_dirty      = true;
    Serial.printf("[rfid] Anzeige %s%s\n", on ? "erzwungen" : "freigegeben",
                  on ? " (zeitbegrenzt)" : "");
}

void tick() {
    if (!s_lp || s_pin == 255) return;

    // --- Eingang entprellen -------------------------------------------------
    const bool level = (digitalRead(s_pin) == LOW);       // true = Pin liegt auf Masse
    const bool want  = Cfg::get().rfidActiveLow ? level : !level;

    if (want != s_candidate) {
        s_candidate = want;
        s_changed   = millis();
    } else if (want != s_active && millis() - s_changed >= DEBOUNCE_MS) {
        s_active = want;
        s_dirty  = true;
        s_phase0 = millis();
        Serial.printf("[rfid] %s\n", s_active ? "aktiv" : "inaktiv");
    }

    // --- Anzeige ------------------------------------------------------------
    const bool on = active();

    if (!on) {
        // s_dirty allein reicht hier nicht: nach dem Blinken steht es auf
        // false, und die Gruppe waere nie ausgeschaltet worden. Deshalb wird
        // zusaetzlich verfolgt, ob gerade etwas angezeigt wird.
        if (s_dirty || s_showing) {
            LedGroups::setColor(*s_lp, LedGroups::RFID, 0, 0, 0);
            s_dirty   = false;
            s_showing = false;
        }
        return;
    }

    // Gesamtperiode bleibt 2 x rfidBlinkMs, wird aber nach rfidWhitePct
    // aufgeteilt statt haelftig.
    const uint16_t base   = Cfg::get().rfidBlinkMs ? Cfg::get().rfidBlinkMs : 125;
    const uint32_t period = 2UL * base;
    uint8_t pct = Cfg::get().rfidWhitePct;
    if (pct < 5)  pct = 5;
    if (pct > 95) pct = 95;
    const uint32_t whiteMs = (period * pct) / 100;

    const uint32_t phase = (millis() - s_phase0) % period;
    const bool blue = phase >= whiteMs;

    if (!s_dirty && blue == s_lastBlue && s_showing) return;   // nur bei Wechsel
    s_dirty    = false;
    s_showing  = true;
    s_lastBlue = blue;

    if (blue) LedGroups::setColor(*s_lp, LedGroups::RFID,   0,   0, 255);
    else      LedGroups::setColor(*s_lp, LedGroups::RFID, 255, 255, 255);
}

void printState() {
    Serial.println(F("\nRFID-Eingang:"));
    Serial.printf("  GPIO        %u\n", s_pin);
    Serial.printf("  Pegel       %s\n", raw() ? "HIGH" : "LOW");
    Serial.printf("  Auswertung  aktiv %s\n", Cfg::get().rfidActiveLow ? "low" : "high");
    Serial.printf("  Zustand     %s%s\n", active() ? "aktiv" : "inaktiv",
                  s_forced ? "  (erzwungen)" : "");
    const uint32_t period = 2UL * (Cfg::get().rfidBlinkMs ? Cfg::get().rfidBlinkMs : 125);
    Serial.printf("  Periode     %lu ms  (%u %% weiss = %lu ms, Rest blau)\n",
                  (unsigned long)period, Cfg::get().rfidWhitePct,
                  (unsigned long)(period * Cfg::get().rfidWhitePct / 100));
}

} // namespace RfidInput
