#include "display.h"
#include "status_led.h"

namespace Display {

struct Slot {
    Command  cmd;
    bool     active   = false;
    uint32_t setAt    = 0;
    uint32_t expiry   = 0;      // 0 = ohne Verfall
    bool     lastOn   = false;  // zuletzt geschriebene Blinkphase
    uint8_t  lastLevel = 255;   // zuletzt geschriebener Fade-Pegel
    uint32_t lastFade  = 0;     // Zeitpunkt des letzten Fade-Schreibens
    bool     dirty    = true;   // muss beim naechsten tick() geschrieben werden
};

// Fade-Pegel 0..255 zur aktuellen Phase.
//
// Ein lineares Dreieck sieht falsch aus: das Auge empfindet Helligkeit
// logarithmisch, der Verlauf wirkt dadurch oben zu lang und unten zu kurz.
// Die quadratische Gewichtung kommt dem Empfinden deutlich naeher und kostet
// keine Gleitkommarechnung -- der ESP32-S2 hat keine FPU.
static uint8_t fadeLevel(uint32_t sinceMs, uint16_t periodMs) {
    const uint32_t phase = sinceMs % periodMs;
    const uint32_t half  = periodMs / 2;
    if (!half) return 255;
    const uint32_t lin = phase < half ? (phase * 255U) / half
                                      : ((periodMs - phase) * 255U) / half;
    return (uint8_t)((lin * lin) / 255U);
}

static inline uint8_t scale(uint8_t v, uint8_t level) {
    return (uint8_t)(((uint16_t)v * level) / 255U);
}

static LP5024 *s_lp = nullptr;
static Slot    s_slot[LedGroups::COUNT];

// Nur diese beiden Gruppen werden hier gesteuert
static bool managed(LedGroups::Group g) {
    return g == LedGroups::CAR || g == LedGroups::HOME;
}

void begin(LP5024 *lp) { s_lp = lp; }

bool statusOverridesHome() {
    return StatusLed::get() != StatusLed::State::Ok;
}

void setCommand(LedGroups::Group grp, const Command &cmd) {
    if (!managed(grp)) return;
    Slot &s  = s_slot[grp];
    s.cmd    = cmd;
    s.active = true;
    s.setAt  = millis();
    s.expiry = cmd.ttlSec ? (millis() + cmd.ttlSec * 1000UL) : 0;
    s.dirty  = true;            // erzwingt das Schreiben im naechsten tick()

    if (s_lp) {
        if (cmd.brightness >= 0)
            LedGroups::setGroupBrightness(*s_lp, grp, (uint8_t)cmd.brightness);
        else
            LedGroups::releaseGroupBrightness(*s_lp, grp);
    }

    Serial.printf("[disp] %s = %u,%u,%u%s%s\n", LedGroups::name(grp),
                  cmd.r, cmd.g, cmd.b,
                  cmd.blinkMs ? "  blinkend" : "",
                  cmd.ttlSec  ? "  befristet" : "");
}

void clear(LedGroups::Group grp) {
    if (!managed(grp)) return;
    s_slot[grp].active = false;
    s_slot[grp].dirty  = true;
    if (s_lp) {
        LedGroups::releaseGroupBrightness(*s_lp, grp);
        LedGroups::setColor(*s_lp, grp, 0, 0, 0);
    }
}

bool hasCommand(LedGroups::Group grp) {
    return managed(grp) && s_slot[grp].active;
}

uint32_t secondsLeft(LedGroups::Group grp) {
    if (!hasCommand(grp) || s_slot[grp].expiry == 0) return 0;
    const int32_t left = (int32_t)(s_slot[grp].expiry - millis());
    return left > 0 ? (uint32_t)left / 1000 : 0;
}

const Command &command(LedGroups::Group grp) {
    static Command none;
    return managed(grp) ? s_slot[grp].cmd : none;
}

static void applyGroup(LedGroups::Group grp) {
    Slot &s = s_slot[grp];
    if (!s_lp || !s.active) return;

    // Verfall: der Energiemanager meldet sich nicht mehr
    if (s.expiry && (int32_t)(millis() - s.expiry) >= 0) {
        Serial.printf("[disp] %s abgelaufen, wird dunkel geschaltet\n",
                      LedGroups::name(grp));
        clear(grp);
        return;
    }

    // L_Home gehoert der Betriebsanzeige, solange die etwas zu sagen hat
    if (grp == LedGroups::HOME && statusOverridesHome()) return;

    const uint32_t since = millis() - s.setAt;

    // Faden hat Vorrang vor Blinken: beides gleichzeitig ergibt optisch nur
    // ein unruhiges Flackern.
    if (s.cmd.fadeMs) {
        // Hoechstens alle 20 ms schreiben. Das sind 50 Stufen je Sekunde --
        // fuer das Auge stufenlos, fuer den I2C-Bus bei 100 kHz harmlos.
        if (!s.dirty && (uint32_t)(millis() - s.lastFade) < 20) return;

        const uint8_t level = fadeLevel(since, s.cmd.fadeMs);
        if (!s.dirty && level == s.lastLevel) return;

        s.dirty     = false;
        s.lastFade  = millis();
        s.lastLevel = level;
        s.lastOn    = level > 0;

        LedGroups::setColor(*s_lp, grp, scale(s.cmd.r, level),
                                        scale(s.cmd.g, level),
                                        scale(s.cmd.b, level));
        return;
    }

    bool on = true;
    if (s.cmd.blinkMs) {
        const uint32_t phase = since % (2UL * s.cmd.blinkMs);
        on = phase < s.cmd.blinkMs;
    }

    // Nur schreiben, wenn sich etwas geaendert hat oder ein neuer Befehl kam.
    // Ohne den dirty-Merker wuerde der erste Aufruf bei Dauerlicht durch die
    // Gleichheitspruefung fallen und die Farbe nie gesetzt.
    if (!s.dirty && on == s.lastOn) return;
    s.dirty  = false;
    s.lastOn = on;

    LedGroups::setColor(*s_lp, grp,
                        on ? s.cmd.r : 0,
                        on ? s.cmd.g : 0,
                        on ? s.cmd.b : 0);
}

void tick() {
    static bool wasOverriding = false;
    const bool overriding = statusOverridesHome();

    // Nach dem Ende der Betriebsanzeige den MQTT-Zustand wiederherstellen
    if (wasOverriding && !overriding) s_slot[LedGroups::HOME].dirty = true;
    wasOverriding = overriding;

    applyGroup(LedGroups::CAR);
    applyGroup(LedGroups::HOME);
}

} // namespace Display
