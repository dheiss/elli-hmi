#include "board_led.h"
#include "config.h"

namespace BoardLed {

// Ein Muster besteht aus einer Zahl kurzer Blitze und einer Pause danach.
// So laesst sich der Zustand abzaehlen statt nur an der Geschwindigkeit zu
// raten. blinkMs = 0 bedeutet Dauerlicht.
struct Pattern {
    uint8_t  flashes;     // Blitze je Zyklus, 0 = aus, 255 = Dauerlicht
    uint16_t onMs;
    uint16_t offMs;       // Pause zwischen den Blitzen
    uint16_t pauseMs;     // Pause nach der Gruppe
    const char *text;
};

static Pattern patternFor(StatusLed::State s) {
    switch (s) {
        // Herzschlag: ein kurzer Blitz alle 3 s. Laeuft loop() nicht mehr,
        // bleibt er aus -- die wichtigste Diagnose ueberhaupt.
        case StatusLed::State::Ok:
            return {   1,   40,    0, 2960, "Normalbetrieb (Herzschlag)" };
        case StatusLed::State::Boot:
            return { 255,    0,    0,    0, "Start (Dauerlicht)" };
        case StatusLed::State::Connecting:
            return {   1,  120,    0,  380, "verbindet (schnelles Blinken)" };
        case StatusLed::State::Portal:
            return {   2,  120,  180,  900, "Access Point offen (2x blitzen)" };
        case StatusLed::State::Disconnected:
            return {   3,  120,  180,  900, "kein WLAN (3x blitzen)" };
        case StatusLed::State::NoMqtt:
            return {   4,  120,  180,  900, "kein MQTT (4x blitzen)" };
        case StatusLed::State::Updating:
            return {   1,   60,    0,   60, "Firmware-Update (flackert)" };
        default:
            return {   0,    0,    0, 1000, "aus" };
    }
}

static uint8_t          s_pin     = 255;
static bool             s_invert  = false;
static StatusLed::State s_state   = StatusLed::State::Boot;
static Pattern          s_pat     = { 255, 0, 0, 0, "" };
static uint32_t         s_phase0  = 0;
static int8_t           s_lastOut = -1;      // -1 = noch nichts geschrieben

bool enabled() { return Cfg::get().boardLed && s_pin != 255; }

static void write(bool on) {
    if (s_pin == 255) return;
    const int level = (on != s_invert) ? HIGH : LOW;
    if (s_lastOut == level) return;          // nur bei Aenderung schalten
    s_lastOut = level;
    digitalWrite(s_pin, level);
}

void begin() {
    const Config &c = Cfg::get();
    s_pin    = c.boardLedPin;
    s_invert = c.boardLedInvert;
    pinMode(s_pin, OUTPUT);
    s_lastOut = -1;
    s_phase0  = millis();
    s_pat     = patternFor(s_state);
    write(false);
    Serial.printf("[led] Onboard-LED GPIO%u, %s\n",
                  s_pin, c.boardLed ? "aktiv" : "abgeschaltet");
}

void setEnabled(bool on) {
    if (Cfg::get().boardLed == on) return;
    Cfg::get().boardLed = on;
    Cfg::save();
    if (!on) write(false);
    s_lastOut = -1;
    Serial.printf("[led] Onboard-LED %s\n", on ? "aktiv" : "abgeschaltet");
}

void set(StatusLed::State s) {
    if (s == s_state) return;
    s_state  = s;
    s_pat    = patternFor(s);
    s_phase0 = millis();
    s_lastOut = -1;                          // Muster sofort neu schreiben
}

const char *patternText() { return s_pat.text; }

void tick() {
    if (s_pin == 255) return;
    if (!Cfg::get().boardLed) { write(false); return; }

    const Pattern &p = s_pat;

    if (p.flashes == 0)   { write(false); return; }
    if (p.flashes == 255) { write(true);  return; }

    // Zykluslaenge: alle Blitze plus Zwischen- und Abschlusspause
    const uint32_t group = (uint32_t)p.flashes * (p.onMs + p.offMs);
    const uint32_t cycle = group + p.pauseMs;
    if (cycle == 0) { write(true); return; }

    const uint32_t phase = (millis() - s_phase0) % cycle;
    if (phase >= group) { write(false); return; }       // Pause nach der Gruppe

    const uint32_t slot = p.onMs + p.offMs;
    write((phase % slot) < p.onMs);
}

void printState() {
    Serial.println(F("\nOnboard-LED:"));
    Serial.printf("  GPIO     %u%s\n", s_pin, s_invert ? "  (invertiert)" : "");
    Serial.printf("  Zustand  %s\n", Cfg::get().boardLed ? "aktiv" : "abgeschaltet");
    Serial.printf("  Muster   %s\n", patternText());
}

} // namespace BoardLed
