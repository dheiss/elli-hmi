#include "charge_mirror.h"
#include "pwm_meter.h"
#include "config.h"
#include <math.h>

namespace ChargeMirror {

// Ein Kanal je Aufruf, Fenster kurz genug, damit die Schleife fluessig bleibt.
// Bei rund 1,5 kHz PWM liegen in 10 ms etwa 15 Perioden -- reichlich.
static constexpr uint32_t WINDOW_US   = 10000;
static constexpr uint32_t CHANNEL_GAP = 15;      // ms zwischen zwei Messungen
static constexpr uint32_t BLINK_WINDOW_MS = 3000;

static LP5024 *s_lp      = nullptr;
static uint8_t s_next    = 0;
static uint32_t s_lastAt = 0;

static float   s_duty[3] = {0, 0, 0};
static float   s_freq[3] = {0, 0, 0};
static uint8_t s_rgb[3]  = {0, 0, 0};

static LedGroups::Rgb s_shown;
static bool     s_wasLit      = false;
static uint32_t s_lastFlip    = 0;
static uint8_t  s_flipCount   = 0;
static uint32_t s_flipWindow  = 0;

bool enabled() { return Cfg::get().chargeMirror; }

void begin(LP5024 *lp) {
    s_lp     = lp;
    s_lastAt = millis();
}

void setEnabled(bool on) {
    if (Cfg::get().chargeMirror == on) return;
    Cfg::get().chargeMirror = on;
    Cfg::save();
    if (!on && s_lp) LedGroups::setColor(*s_lp, LedGroups::CHARGE, 0, 0, 0);
    Serial.printf("[charge] Spiegelung %s\n", on ? "an" : "aus");
}

// ---------------------------------------------------------------------------
// CIE-1931-Kennlinie rueckwaerts
// ---------------------------------------------------------------------------
uint8_t dutyToRgb(float dutyPercent) {
    if (dutyPercent <= 0.0f)   return 0;
    if (dutyPercent >= 100.0f) return 255;

    const float Y = dutyPercent / 100.0f;
    const float L = (Y <= 0.008856f) ? (Y * 903.3f)
                                     : (116.0f * cbrtf(Y) - 16.0f);
    const int v = (int)(L / 100.0f * 255.0f + 0.5f);
    return (uint8_t)constrain(v, 0, 255);
}

// ---------------------------------------------------------------------------
float duty(uint8_t ch) { return ch < 3 ? s_duty[ch] : 0.0f; }
float freq(uint8_t ch) { return ch < 3 ? s_freq[ch] : 0.0f; }
LedGroups::Rgb color() { return s_shown; }
bool  anyLight()       { return s_rgb[0] || s_rgb[1] || s_rgb[2]; }

bool blinking() {
    if (millis() - s_flipWindow > BLINK_WINDOW_MS) return false;
    return s_flipCount >= 2;
}

void tick() {
    if (!s_lp || !enabled()) return;
    if (millis() - s_lastAt < CHANNEL_GAP) return;
    s_lastAt = millis();

    const uint8_t n = PwmMeter::channelCount();
    if (n == 0) return;
    const uint8_t ch = s_next % (n < 3 ? n : 3);
    s_next++;

    const PwmSample p = PwmMeter::capture(PwmMeter::channels()[ch].pin, WINDOW_US);
    s_duty[ch] = p.duty;
    s_freq[ch] = p.freqHz;
    s_rgb[ch]  = dutyToRgb(p.duty);

    // Erst nach einem vollstaendigen Umlauf ausgeben, sonst mischen sich
    // Messungen aus verschiedenen Blinkphasen zu einer Falschfarbe
    if (s_next % 3 != 0) return;

    const LedGroups::Rgb now{ s_rgb[0], s_rgb[1], s_rgb[2] };

    // Hell/Dunkel-Wechsel zaehlen, daraus wird blinking() abgeleitet
    const bool lit = (now.r || now.g || now.b);
    if (lit != s_wasLit) {
        if (millis() - s_lastFlip > BLINK_WINDOW_MS) s_flipCount = 0;
        if (s_flipCount == 0) s_flipWindow = millis();
        if (s_flipCount < 250) s_flipCount++;
        s_lastFlip = millis();
        s_wasLit   = lit;
    } else if (millis() - s_lastFlip > BLINK_WINDOW_MS) {
        s_flipCount = 0;
    }

    if (now == s_shown) return;          // nur bei Aenderung auf den Bus
    s_shown = now;
    LedGroups::setColor(*s_lp, LedGroups::CHARGE, now);
}

void printState() {
    Serial.println(F("\nLadezustandsspiegelung:"));
    Serial.printf("  Zustand   %s\n", enabled() ? "aktiv" : "abgeschaltet");
    static const char *const kName[3] = { "rot  ", "gruen", "blau " };
    for (uint8_t i = 0; i < 3; i++)
        Serial.printf("  %s  Duty %6.2f %%  ->  %3u    %7.1f Hz\n",
                      kName[i], s_duty[i], s_rgb[i], s_freq[i]);
    Serial.printf("  Ausgabe   RGB %3u %3u %3u%s\n",
                  s_shown.r, s_shown.g, s_shown.b,
                  blinking() ? "   (blinkt)" : "");
}

} // namespace ChargeMirror
