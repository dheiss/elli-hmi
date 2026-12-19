// ---------------------------------------------------------------------------
// charge_mirror.h -- L_Charge aus den PWM-Eingaengen spiegeln
//
// Der WARP4 signalisiert seinen Ladezustand ueber drei PWM-Ausgaenge am Front
// Connector. Statt das Muster zu dekodieren, misst dieses Modul laufend den
// Tastgrad und gibt ihn sofort auf L_Charge aus. Blinken, Flackern und Atmen
// entstehen dadurch von selbst -- die Firmware muss nie wissen, welchen
// Zustand sie gerade anzeigt, und bleibt robust gegen kuenftige Aenderungen
// der WARP4-Firmware.
//
// Umrechnung: der WARP4 schreibt nicht den RGB-Wert ins PWM-Register, sondern
// led_cie1931[rgb] -- eine wahrnehmungskorrigierte Kennlinie. Um die
// Originalfarbe zu treffen, wird sie hier umgekehrt, analytisch statt per
// Tabelle:
//
//     Y  = Tastgrad (0..1)
//     L* = (Y <= 0.008856) ? Y * 903.3 : 116 * Y^(1/3) - 16
//     rgb = L* / 100 * 255
//
// Das ist die CIE-1931-Helligkeitsfunktion, aus der die Tabelle im
// WARP4-Quelltext erzeugt wurde. Stichproben: Index 1 -> 28, Index 10 -> 285,
// Index 255 -> 65535.
//
// Gemessen wird reihum ein Kanal je Aufruf, damit die Schleife nicht fuer die
// Summe aller drei Messfenster steht.
// ---------------------------------------------------------------------------
#pragma once

#include <Arduino.h>
#include "LP5024.h"
#include "led_groups.h"

namespace ChargeMirror {

void begin(LP5024 *lp);
void tick();

void setEnabled(bool on);     // speichert die Wahl in der Konfiguration
bool enabled();

// Zuletzt ermittelte Werte, ohne neu zu messen
LedGroups::Rgb color();       // gespiegelte Farbe nach CIE-Rueckrechnung
float          duty(uint8_t channel);    // 0..100 %
float          freq(uint8_t channel);    // Hz, 0 = Dauerzustand
bool           blinking();               // Wechsel hell/dunkel in den letzten Sekunden
bool           anyLight();               // irgendein Kanal aktiv

// Umrechnung Tastgrad in Prozent -> 8-Bit-Farbwert
uint8_t dutyToRgb(float dutyPercent);

void printState();

} // namespace ChargeMirror
