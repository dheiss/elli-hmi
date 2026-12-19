#include "status_led.h"
#include "led_groups.h"

namespace StatusLed {

struct Pattern {
    uint8_t  r, g, b;
    uint16_t periodMs;     // 0 = Dauerlicht
    bool     pulse;        // true = weiches Auf- und Abblenden statt hart blinken
};

// Zuordnung Zustand -> Muster
static Pattern patternFor(State s) {
    switch (s) {
        case State::Boot:         return { 255,   0, 255, 1600, true  };
        case State::Connecting:   return { 255, 200,   0,  500, false };
        case State::Portal:       return {   0,  80, 255, 1000, false };
        case State::Disconnected: return { 255,   0,   0, 1600, false };
        case State::NoMqtt:       return { 255, 110,   0, 2400, false };
        case State::Updating:     return { 255, 255, 255,  200, false };
        default:                  return {   0,   0,   0,    0, false };
    }
}

static LP5024 *s_lp      = nullptr;
static State   s_state   = State::Boot;
static uint32_t s_t0     = 0;
static bool     s_released = false;

const char *text(State s) {
    switch (s) {
        case State::Boot:         return "Start";
        case State::Connecting:   return "verbinde";
        case State::Portal:       return "Konfigurationsportal";
        case State::Disconnected: return "keine Verbindung";
        case State::NoMqtt:       return "kein MQTT";
        case State::Updating:     return "Firmware-Update";
        default:                  return "Betrieb";
    }
}

void begin(LP5024 *lp) {
    s_lp = lp;
    s_t0 = millis();
}

State get() { return s_state; }

void set(State s) {
    if (s == s_state) return;
    s_state    = s;
    s_t0       = millis();
    s_released = false;
    Serial.printf("[status] %s\n", text(s));
}

void tick() {
    if (!s_lp) return;

    const Pattern p = patternFor(s_state);

    if (p.periodMs == 0) {
        // Ok: Gruppe einmalig freigeben und danach nicht mehr anfassen
        if (!s_released) {
            LedGroups::setColor(*s_lp, LedGroups::HOME, 0, 0, 0);
            s_released = true;
        }
        return;
    }

    const uint32_t phase = (millis() - s_t0) % p.periodMs;

    if (p.pulse) {
        // Dreieck 0..255..0 ueber die Periode
        const uint32_t half = p.periodMs / 2;
        const uint32_t up   = (phase < half) ? phase : (p.periodMs - phase);
        const uint16_t lvl  = (uint16_t)((up * 255UL) / (half ? half : 1));
        LedGroups::setColor(*s_lp, LedGroups::HOME,
                            (uint8_t)((uint16_t)p.r * lvl / 255),
                            (uint8_t)((uint16_t)p.g * lvl / 255),
                            (uint8_t)((uint16_t)p.b * lvl / 255));
    } else {
        const bool on = phase < (p.periodMs / 2);
        LedGroups::setColor(*s_lp, LedGroups::HOME,
                            on ? p.r : 0, on ? p.g : 0, on ? p.b : 0);
    }
}

} // namespace StatusLed
