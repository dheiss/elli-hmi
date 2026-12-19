// ---------------------------------------------------------------------------
// status_led.h -- Betriebszustand ueber die LEDs anzeigen
//
// Sobald die Platine hinter der Frontblende sitzt, sind die LEDs die einzige
// Rueckmeldung, die man ohne Werkzeug bekommt. Die Anzeige laeuft auf L_Home,
// weil diese Gruppe im Normalbetrieb ohnehin vom Energiemanager kommt und bei
// dessen Ausfall frei ist.
//
// Im Zustand Ok gibt das Modul die Gruppe frei und schreibt nicht mehr hinein.
// ---------------------------------------------------------------------------
#pragma once

#include <Arduino.h>
#include "LP5024.h"

namespace StatusLed {

enum class State : uint8_t {
    Boot,          // magenta, langsam pulsierend
    Connecting,    // gelb, 2 Hz
    Portal,        // blau, 1 Hz -- Access Point offen
    Disconnected,  // rot, langsam
    NoMqtt,        // orange, sehr langsam
    Updating,      // weiss, schnell
    Ok             // Anzeige aus, Gruppe freigegeben
};

void begin(LP5024 *lp);
void set(State s);
State get();

// Nicht-blockierend, gehoert in loop()
void tick();

const char *text(State s);

} // namespace StatusLed
