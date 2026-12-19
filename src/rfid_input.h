// ---------------------------------------------------------------------------
// rfid_input.h -- RFID-Eingang vom WARP4 auf L_RFID
//
// Der WARP4 liefert den Zustand als Open Collector auf 3,3 V:
//   LOW  = aktiv   -> L_RFID blinkt schnell weiss/blau
//   HIGH = inaktiv -> L_RFID aus
//
// Open Collector heisst: der Ausgang kann nur nach Masse ziehen, den
// High-Pegel muss ein Pull-up herstellen. Deshalb INPUT_PULLUP; ein externer
// Widerstand ist zusaetzlich sinnvoll, weil die internen mit rund 45 kOhm
// fuer eine Leitung im Gehaeuse recht weich sind.
//
// "Blinken" heisst hier Farbwechsel, nicht ein- und ausschalten: 125 ms weiss,
// 125 ms blau, also 4 Hz.
// ---------------------------------------------------------------------------
#pragma once

#include <Arduino.h>
#include "LP5024.h"

namespace RfidInput {

void begin(LP5024 *lp);
void tick();

bool raw();        // Pegel am Pin, ungefiltert
bool active();     // entprellt und bereits invertiert, wenn konfiguriert

// Fuer Diagnose ohne WARP4: Anzeige erzwingen
void forceActive(bool on, uint32_t ms = 10000);

void printState();

} // namespace RfidInput
