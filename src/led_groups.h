// ---------------------------------------------------------------------------
// led_groups.h -- Logische LED-Gruppen der Elli-Pro-HMI-Platine
//
// Auf der Platine sitzen acht RGB-Module am LP5024, die paarweise dieselbe
// Anzeige bilden. Der Rest der Firmware spricht nur noch Gruppen an, nie
// einzelne Module:
//
//   L_Charge   LED7 + LED0   Ladezustand, gespiegelt von den PWM-Eingaengen
//   L_Car      LED5 + LED1   Fahrzeugstatus, gesetzt per MQTT
//   L_Home     LED6 + LED2   Hausstatus,    gesetzt per MQTT
//   L_RFID     LED3 + LED4   RFID,          gesteuert ueber GPIO-Eingang
//
// Die Helligkeit bleibt bewusst ausserhalb der Gruppen: sie wird global von
// der Umgebungslichtregelung ueber LEDx_BRIGHTNESS gesetzt, waehrend die
// Gruppen nur die Farbe ueber OUTx_COLOR schreiben. Beides ist im LP5024
// getrennt, deshalb stoeren sich Farbwechsel und Helligkeitsregelung nicht.
// ---------------------------------------------------------------------------
#pragma once

#include <Arduino.h>
#include "LP5024.h"

namespace LedGroups {

enum Group : uint8_t {
    CHARGE = 0,
    CAR    = 1,
    HOME   = 2,
    RFID   = 3,
    COUNT  = 4
};

struct Rgb {
    uint8_t r = 0, g = 0, b = 0;
    bool operator==(const Rgb &o) const { return r == o.r && g == o.g && b == o.b; }
    bool operator!=(const Rgb &o) const { return !(*this == o); }
};

// Anzeigename, z. B. "L_Charge"
const char *name(Group grp);

// Die beiden LP5024-Module einer Gruppe
const uint8_t *modules(Group grp);   // zeigt auf zwei uint8_t

// Farbe einer Gruppe setzen; schreibt beide Module
void setColor(LP5024 &lp, Group grp, const Rgb &c);
void setColor(LP5024 &lp, Group grp, uint8_t r, uint8_t g, uint8_t b);

// Zuletzt gesetzte Farbe, ohne den Chip zu lesen
Rgb color(Group grp);

// Helligkeit aller acht Module gemeinsam (Umgebungslichtregelung)
void setBrightness(LP5024 &lp, uint8_t value);
uint8_t brightness();

// Helligkeit nur einer Gruppe, fuer die Uebersteuerung per MQTT.
// Hebt fuer diese Gruppe die globale Regelung auf, bis sie freigegeben wird.
void setGroupBrightness(LP5024 &lp, Group grp, uint8_t value);
void releaseGroupBrightness(LP5024 &lp, Group grp);   // zurueck auf global
bool hasGroupBrightness(Group grp);

void allOff(LP5024 &lp);

// Alle vier Gruppen nacheinander in Grundfarben durchschalten
void selfTest(LP5024 &lp, uint16_t msPerStep = 400);

// Zustand aller Gruppen auf der Konsole ausgeben
void printState();

} // namespace LedGroups
