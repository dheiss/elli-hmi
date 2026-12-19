// ---------------------------------------------------------------------------
// auto_brightness.h -- Umgebungshelligkeit auf LED-Helligkeit abbilden
//
// Bildet den Lux-Wert des OPT3001 auf einen Wert fuer LEDx_BRIGHTNESS bzw.
// BANK_BRIGHTNESS des LP5024 ab. Drei Bausteine:
//
//  1. Kennlinie   Stuetzstellen, zwischen denen im Logarithmus der Beleuchtungs-
//                 staerke interpoliert wird. Das Auge empfindet Helligkeit
//                 logarithmisch, eine lineare Abbildung wirkt unbrauchbar.
//  2. Totband     Erst wenn der Zielwert weiter als DEADBAND vom aktuellen
//                 abweicht, beginnt eine Nachfuehrung. Ohne das pumpt die
//                 Beleuchtung bei jedem Schatten.
//  3. Nachlauf    Danach wandert der Wert nur um SLEW Schritte je Aufruf zum
//                 Ziel. Der Uebergang wird sichtbar weich statt sprunghaft.
//
// Hinweis: Ist im LP5024 Log_Scale_EN gesetzt (Default), legt der Chip noch
// eine eigene logarithmische Kennlinie oben drauf. Wirkt die Regelung unten
// herum zu aggressiv, entweder die Kurve abflachen oder mit
// lp.setLogScale(false) auf lineare Registerkennlinie umstellen.
// ---------------------------------------------------------------------------
#pragma once

#include <Arduino.h>

namespace AutoBrightness {

struct Point {
    float   lux;
    uint8_t brightness;
};

// Eigene Kennlinie setzen (aufsteigend nach lux sortiert, 2 bis 12 Punkte).
// Ohne Aufruf gilt die eingebaute Standardkurve.
void setCurve(const Point *points, uint8_t count);

// Regelparameter
void setDeadband(uint8_t counts);      // Standard 6
void setSlew(uint8_t countsPerStep);   // Standard 4

// Reiner Kennlinienwert ohne Totband und Nachlauf
uint8_t targetFor(float lux);

// Ein Regelschritt: liefert den neuen Helligkeitswert
uint8_t update(float lux);

// Zustand auf einen Startwert setzen
void reset(uint8_t startValue);

uint8_t current();
bool    isSettling();     // true, solange der Wert noch dem Ziel nachlaeuft

// Kennlinie und Parameter auf der Konsole ausgeben
void printCurve();

} // namespace AutoBrightness
