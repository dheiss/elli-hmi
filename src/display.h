// ---------------------------------------------------------------------------
// display.h -- Verhalten der per MQTT gesetzten Gruppen
//
// Haelt fuer L_Car und L_Home je einen Befehl vor und setzt ihn laufend um:
// Farbe, optionales Blinken, optionale eigene Helligkeit, und eine
// Gueltigkeitsdauer.
//
// Die Gueltigkeitsdauer ist kein Beiwerk: faellt der Energiemanager aus, zeigt
// die Wallbox sonst tagelang einen Zustand an, den es nicht mehr gibt. Nach
// Ablauf wird die Gruppe dunkel geschaltet.
//
// L_Home teilt sich die Gruppe mit der Betriebsanzeige (status_led). Solange
// die etwas anzeigt -- kein WLAN, Portal, Update -- hat sie Vorrang, und der
// MQTT-Befehl wird erst danach wieder sichtbar.
// ---------------------------------------------------------------------------
#pragma once

#include <Arduino.h>
#include "LP5024.h"
#include "led_groups.h"

namespace Display {

struct Command {
    uint8_t  r = 0, g = 0, b = 0;
    uint16_t blinkMs    = 0;      // 0 = Dauerlicht, sonst Halbperiode
    uint16_t fadeMs     = 0;      // 0 = aus, sonst Dauer eines vollen
                                  // Auf- und Abblendzyklus; hat Vorrang
                                  // vor blinkMs
    int16_t  brightness = -1;     // -1 = globale Regelung verwenden
    uint32_t ttlSec     = 0;      // 0 = ohne Verfall
};

void begin(LP5024 *lp);

// Befehl uebernehmen (aus MQTT). Setzt die Gueltigkeit neu.
void setCommand(LedGroups::Group grp, const Command &cmd);

// Gruppe sofort dunkel schalten und den Befehl verwerfen
void clear(LedGroups::Group grp);

// Gehoert in loop(): Blinken, Verfall, Vorrang der Betriebsanzeige
void tick();

bool     hasCommand(LedGroups::Group grp);
uint32_t secondsLeft(LedGroups::Group grp);   // 0 = kein Verfall oder abgelaufen
const Command &command(LedGroups::Group grp);

// true, wenn die Betriebsanzeige L_Home gerade belegt
bool statusOverridesHome();

} // namespace Display
