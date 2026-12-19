#include "auto_brightness.h"
#include <math.h>

namespace AutoBrightness {

// Standardkennlinie. Die Stuetzstellen sind so gewaehlt, dass die LEDs im
// dunklen Raum nicht blenden und bei Tageslicht noch erkennbar bleiben.
static const Point kDefaultCurve[] = {
    {     0.5f,   8 },   // dunkler Raum
    {     5.0f,  20 },   // Daemmerung
    {    50.0f,  45 },   // gedaempfte Innenbeleuchtung
    {   200.0f,  90 },   // normales Zimmerlicht
    {   800.0f, 150 },   // helles Buero
    {  3000.0f, 200 },   // bedeckter Tag
    { 20000.0f, 255 },   // direktes Tageslicht
};

static constexpr uint8_t MAX_POINTS = 12;
static Point   s_curve[MAX_POINTS];
static uint8_t s_count = 0;

static uint8_t s_deadband = 6;
static uint8_t s_slew     = 4;
static uint8_t s_current  = 0;
static bool    s_moving   = false;

static void ensureCurve() {
    if (s_count) return;
    s_count = sizeof(kDefaultCurve) / sizeof(kDefaultCurve[0]);
    memcpy(s_curve, kDefaultCurve, sizeof(kDefaultCurve));
}

void setCurve(const Point *points, uint8_t count) {
    if (!points || count < 2) return;
    if (count > MAX_POINTS) count = MAX_POINTS;
    memcpy(s_curve, points, count * sizeof(Point));
    s_count = count;
}

void setDeadband(uint8_t counts)    { s_deadband = counts; }
void setSlew(uint8_t countsPerStep) { s_slew = countsPerStep ? countsPerStep : 1; }

uint8_t current()    { return s_current; }
bool    isSettling() { return s_moving; }

void reset(uint8_t startValue) {
    s_current = startValue;
    s_moving  = false;
}

// ---------------------------------------------------------------------------
// Kennlinie, Interpolation im Logarithmus der Beleuchtungsstaerke
// ---------------------------------------------------------------------------
uint8_t targetFor(float lux) {
    ensureCurve();
    if (lux <= s_curve[0].lux)            return s_curve[0].brightness;
    if (lux >= s_curve[s_count - 1].lux)  return s_curve[s_count - 1].brightness;

    for (uint8_t i = 1; i < s_count; i++) {
        if (lux > s_curve[i].lux) continue;
        const Point &a = s_curve[i - 1];
        const Point &b = s_curve[i];
        const float la = log10f(a.lux);
        const float lb = log10f(b.lux);
        const float t  = (log10f(lux) - la) / (lb - la);
        const float v  = a.brightness + t * ((float)b.brightness - (float)a.brightness);
        return (uint8_t)constrain((int)(v + 0.5f), 0, 255);
    }
    return s_curve[s_count - 1].brightness;
}

// ---------------------------------------------------------------------------
// Regelschritt
// ---------------------------------------------------------------------------
uint8_t update(float lux) {
    const int target = targetFor(lux);
    const int diff   = target - (int)s_current;
    const int adiff  = diff < 0 ? -diff : diff;

    if (!s_moving) {
        // Im Totband bleibt alles, wie es ist
        if (adiff <= (int)s_deadband) return s_current;
        s_moving = true;
    }

    if (adiff <= (int)s_slew) {
        s_current = (uint8_t)target;
        s_moving  = false;
    } else {
        s_current = (uint8_t)constrain((int)s_current + (diff > 0 ? s_slew : -s_slew), 0, 255);
    }
    return s_current;
}

// ---------------------------------------------------------------------------
// Ausgabe
// ---------------------------------------------------------------------------
void printCurve() {
    ensureCurve();
    Serial.println(F("\nKennlinie Umgebungslicht -> LED-Helligkeit:"));
    Serial.println(F("      Lux   Helligkeit"));
    for (uint8_t i = 0; i < s_count; i++)
        Serial.printf("  %9.1f   %3u\n", s_curve[i].lux, s_curve[i].brightness);
    Serial.printf("  Totband %u, Nachlauf %u je Schritt\n", s_deadband, s_slew);
    Serial.println(F("  Zwischen den Stuetzstellen wird logarithmisch interpoliert."));
}

} // namespace AutoBrightness
