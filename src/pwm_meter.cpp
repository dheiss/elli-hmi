#include "pwm_meter.h"

namespace PwmMeter {

static const Channel *s_ch    = nullptr;
static uint8_t        s_count = 0;

uint8_t        channelCount() { return s_count; }
const Channel *channels()     { return s_ch; }

void begin(const Channel *channels, uint8_t count) {
    s_ch    = channels;
    s_count = count;
    for (uint8_t i = 0; i < count; i++) {
        // Interner Pull-up als Rueckfallebene; der externe 10k ist trotzdem
        // sinnvoll, weil der interne mit ~45k fuer ein Kabel recht weich ist.
        pinMode(channels[i].pin, INPUT_PULLUP);
    }
}

// ---------------------------------------------------------------------------
// Kernmessung: pollen, LOW-Samples und Flanken zaehlen
// ---------------------------------------------------------------------------
PwmSample capture(uint8_t pin, uint32_t windowUs) {
    PwmSample s;
    s.windowUs = windowUs;

    const uint32_t t0 = micros();
    int last = digitalRead(pin);
    uint32_t n = 0, low = 0, edges = 0;

    while ((uint32_t)(micros() - t0) < windowUs) {
        const int v = digitalRead(pin);
        n++;
        if (v == LOW) low++;
        if (v != last) { edges++; last = v; }
    }

    const uint32_t elapsed = micros() - t0;
    s.samples   = n;
    s.activeLow = low;
    s.edges     = edges;
    s.windowUs  = elapsed;

    if (n) s.duty = 100.0f * (float)low / (float)n;

    if (edges >= 2) {
        // zwei Flanken pro Periode
        s.freqHz = (edges / 2.0f) * 1e6f / (float)elapsed;
    } else {
        s.steadyOn  = (low == n);
        s.steadyOff = (low == 0);
    }
    return s;
}

static void printSample(const char *name, const PwmSample &s) {
    Serial.printf("  %-5s ", name);
    if (s.steadyOn) {
        Serial.printf("dauerhaft AN    (%lu Samples)\n", (unsigned long)s.samples);
        return;
    }
    if (s.steadyOff) {
        Serial.printf("dauerhaft AUS   (%lu Samples)\n", (unsigned long)s.samples);
        return;
    }
    Serial.printf("Duty %6.2f %%   f = %8.1f Hz   (%lu Samples, %lu Flanken)\n",
                  s.duty, s.freqHz,
                  (unsigned long)s.samples, (unsigned long)s.edges);
}

void measureAll(uint32_t windowUs) {
    if (!s_count) { Serial.println(F("Keine Kanaele konfiguriert.")); return; }
    Serial.printf("\nPWM-Messung, Fenster %lu us:\n", (unsigned long)windowUs);
    for (uint8_t i = 0; i < s_count; i++) {
        const PwmSample s = capture(s_ch[i].pin, windowUs);
        printSample(s_ch[i].name, s);
    }
    Serial.println(F("  (Duty = Einschaltanteil der LED; Signal am Pin ist invertiert)"));
    Serial.println(F("  Abtastrate pruefen: Samples/Fenster sollte deutlich ueber"));
    Serial.println(F("  10 x Flankenzahl liegen, sonst wird untersampelt."));
}

// ---------------------------------------------------------------------------
// Blinkmuster
// ---------------------------------------------------------------------------
void analyzeBlink(uint8_t pin, const char *name, uint32_t durationMs) {
    constexpr uint32_t SLOT_US   = 20000;                 // 20 ms je Stuetzstelle
    constexpr uint16_t MAX_SLOTS = 400;                   // -> max. 8 s
    const uint16_t slots = min<uint32_t>(durationMs * 1000UL / SLOT_US, MAX_SLOTS);

    static uint8_t duty[MAX_SLOTS];                       // Duty in Prozent, gerundet
    Serial.printf("\nBlinkanalyse %s, %u ms ...\n", name, (unsigned)(slots * SLOT_US / 1000));

    for (uint16_t i = 0; i < slots; i++) {
        const PwmSample s = capture(pin, SLOT_US);
        duty[i] = (uint8_t)(s.duty + 0.5f);
    }

    // Plateauwert: hoechster Duty, der mehrfach vorkommt
    uint16_t hist[101] = {0};
    for (uint16_t i = 0; i < slots; i++) hist[duty[i]]++;
    uint8_t plateau = 0;
    for (int v = 100; v >= 1; v--) if (hist[v] >= 2) { plateau = (uint8_t)v; break; }

    if (plateau == 0) {
        Serial.println(F("  durchgehend aus."));
        return;
    }

    // Schwelle auf halber Hoehe, daraus die Ein-/Aus-Phasen
    const uint8_t thr = plateau / 2;
    Serial.printf("  Plateau-Duty %u %%  (Schwelle %u %%)\n", plateau, thr);

    bool     on      = duty[0] > thr;
    uint16_t start   = 0;
    uint8_t  printed = 0;
    uint32_t onSum = 0, offSum = 0;
    uint16_t onCnt = 0, offCnt = 0;

    for (uint16_t i = 1; i <= slots; i++) {
        const bool cur = (i < slots) ? (duty[i] > thr) : !on;
        if (cur == on) continue;
        const uint32_t ms = (uint32_t)(i - start) * SLOT_US / 1000;
        if (on) { onSum += ms;  onCnt++;  } else { offSum += ms; offCnt++; }
        if (printed < 12) {
            Serial.printf("    %-4s %5lu ms\n", on ? "AN" : "aus", (unsigned long)ms);
            printed++;
        }
        on    = cur;
        start = i;
    }

    if (onCnt && offCnt) {
        const uint32_t onAvg  = onSum / onCnt;
        const uint32_t offAvg = offSum / offCnt;
        Serial.printf("  Mittel: an %lu ms, aus %lu ms  ->  Periode %lu ms, %.2f Hz\n",
                      (unsigned long)onAvg, (unsigned long)offAvg,
                      (unsigned long)(onAvg + offAvg),
                      1000.0f / (float)(onAvg + offAvg));
    } else if (!offCnt) {
        Serial.println(F("  kein Blinken erkannt, Dauerlicht mit konstantem Duty."));
    }
    Serial.println(F("  Hinweis: Zeiten sind auf 20 ms gerastert."));
}

void analyzeBlinkAll(uint32_t durationMs) {
    for (uint8_t i = 0; i < s_count; i++)
        analyzeBlink(s_ch[i].pin, s_ch[i].name, durationMs);
}

// ---------------------------------------------------------------------------
// Fortlaufende Anzeige
// ---------------------------------------------------------------------------
void monitorRaw() {
    Serial.println(F("\nLaufende Messung, beliebige Taste beendet.\n"));
    while (!Serial.available()) {
        Serial.print(F("  "));
        for (uint8_t i = 0; i < s_count; i++) {
            const PwmSample s = capture(s_ch[i].pin, 20000);
            Serial.printf("%s %5.1f%% ", s_ch[i].name, s.duty);
        }
        Serial.println();
        delay(200);
    }
    while (Serial.available()) Serial.read();
}

} // namespace PwmMeter
