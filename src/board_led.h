// ---------------------------------------------------------------------------
// board_led.h -- Diagnoseblinken auf der Onboard-LED
//
// Zweite, vom LP5024 unabhaengige Anzeige: die blaue LED auf dem S2 Mini
// (GPIO15). Sie haengt direkt am Prozessor, zeigt also auch dann noch etwas,
// wenn der I2C-Bus haengt oder die HMI-Platine nicht erreichbar ist.
//
// Der wichtigste Zustand ist der unauffaelligste: im Normalbetrieb blitzt die
// LED alle drei Sekunden kurz auf. Dieser Herzschlag belegt, dass loop()
// tatsaechlich laeuft. Bleibt er stehen, haengt die Firmware -- und das sieht
// man ohne Serial, ohne Netzwerk und ohne das Gehaeuse zu oeffnen.
//
// Die Muster sind bewusst an der Blinkzahl unterscheidbar, nicht nur an der
// Geschwindigkeit: einmal, zweimal, dreimal blitzen laesst sich auch aus der
// Entfernung zaehlen.
// ---------------------------------------------------------------------------
#pragma once

#include <Arduino.h>
#include "status_led.h"

namespace BoardLed {

void begin();
void set(StatusLed::State s);   // dieselben Zustaende wie die Anzeige auf L_Home
void tick();                    // gehoert in loop()

bool enabled();
void setEnabled(bool on);       // speichert die Wahl in der Konfiguration

const char *patternText();      // Klartext des aktuellen Musters

// Steuert den Pin direkt an, an Muster und Konfiguration vorbei: HIGH, LOW,
// dann schnelles Blinken. Klaert, ob der GPIO stimmt und ob die LED
// invertiert angeschlossen ist. Blockiert etwa sechs Sekunden.
void selfTest();

// Waehrend eines OTA-Uploads aufzurufen: laesst die LED im Takt der
// Datenbloecke flackern. Geht an den Mustern vorbei, weil loop() in dieser
// Zeit nicht laeuft und tick() daher nie aufgerufen wird.
void uploadFlicker();
void printState();

} // namespace BoardLed
