// ---------------------------------------------------------------------------
// pwm_meter.h -- Tastgrad, Frequenz und Blinkmuster eines PWM-Signals messen
//
// Gedacht fuer den Abgriff an P108 (Front Connector) der EVSE-Platine, Pin
// 2/3/4 gegen Pin 6 (GND), jeweils mit 10k Pull-up nach 3V3 des ESP32.
// OHNE angeschlossene LED liegt der Knoten bei eingeschaltetem MOSFET auf
// etwa 50 mV und bei ausgeschaltetem auf 3,3 V:
//
//     LED-Zustand "an"  ->  LOW
//     LED-Zustand "aus" ->  HIGH
//
// Das Signal ist also INVERTIERT. Alle Duty-Angaben dieses Moduls beziehen
// sich auf den Einschaltanteil der LED, nicht auf den Pegel am Pin.
//
// Gemessen wird durch schnelles Pollen: in einem Zeitfenster werden Samples
// und Flanken gezaehlt. Daraus ergeben sich Tastgrad und Frequenz in einem
// Durchgang. Bis etwa 20 kHz PWM ist das brauchbar genau; darueber wird
// untersampelt und die Frequenzangabe unzuverlaessig.
// ---------------------------------------------------------------------------
#pragma once

#include <Arduino.h>

struct PwmSample {
    uint32_t samples    = 0;   // Anzahl Abtastungen im Fenster
    uint32_t activeLow  = 0;   // davon LOW  = LED an
    uint32_t edges      = 0;   // Pegelwechsel im Fenster
    uint32_t windowUs   = 0;   // tatsaechliche Fensterlaenge
    float    duty       = 0;   // Einschaltanteil der LED in Prozent
    float    freqHz     = 0;   // 0 = keine Flanke gesehen (Dauerzustand)
    bool     steadyOn   = false;
    bool     steadyOff  = false;
};

namespace PwmMeter {

// Kanaele so benennen, wie sie am Front Connector liegen
struct Channel {
    uint8_t     pin;
    const char *name;
};

void begin(const Channel *channels, uint8_t count);

// Eine Messung ueber das angegebene Fenster
PwmSample capture(uint8_t pin, uint32_t windowUs = 20000);

// Alle konfigurierten Kanaele einmal messen und ausgeben
void measureAll(uint32_t windowUs = 20000);

// Ueber mehrere Sekunden beobachten und das Blinkmuster auswerten:
// Ein/Aus-Phasen, deren Dauer, und den Tastgrad waehrend der Ein-Phasen.
void analyzeBlink(uint8_t pin, const char *name, uint32_t durationMs = 5000);
void analyzeBlinkAll(uint32_t durationMs = 5000);

// Rohpegel aller Kanaele fortlaufend ausgeben, bis eine Taste kommt
void monitorRaw();

uint8_t channelCount();
const Channel *channels();

} // namespace PwmMeter
