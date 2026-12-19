// ---------------------------------------------------------------------------
// watchdog.h -- Task-Watchdog und Startdiagnose
//
// Der Watchdog faengt den Fall ab, dass loop() nicht mehr zurueckkehrt: haengt
// die Schleife laenger als das Zeitlimit, startet das Geraet neu. Das ist ein
// Sicherheitsnetz, kein Ersatz fuer die Fehlersuche -- deshalb merkt sich das
// Modul den Grund des letzten Neustarts und zeigt ihn an. Steht dort
// "Task-Watchdog", weisst du, dass es zugeschlagen hat, und nicht etwa ein
// Stromausfall war.
//
// Das Zeitlimit ist bewusst grosszuegig, weil die Testroutinen die Schleife
// sekundenlang blockieren duerfen. Sie melden sich zwischendurch mit feed().
// ---------------------------------------------------------------------------
#pragma once

#include <Arduino.h>

namespace Watchdog {

void begin(uint32_t timeoutSeconds = 30);
void feed();                  // in loop() und in langen Routinen aufrufen
bool enabled();

// Grund des letzten Neustarts, im Klartext
const char *lastResetReason();
bool        lastResetWasWatchdog();

// --- Startprotokoll -------------------------------------------------------
// Die Gruende der letzten Starts liegen im NVS. Das ist der einzige Weg, an
// die Information zu kommen, wenn das Geraet an einem Netzteil haengt: dort
// gibt es keinen USB-Host und damit keine serielle Ausgabe. Nach dem
// Wiederanschliessen am Rechner (oder ueber die Weboberflaeche) steht hier,
// was in der Zwischenzeit passiert ist.
//
// Eigene NVS-Namespace, damit das Protokoll einen Werksreset ueberlebt.
static constexpr uint8_t BOOT_LOG_SIZE = 16;

uint32_t bootCount();
uint8_t  historyCount();                  // wie viele Eintraege vorliegen
const char *historyEntry(uint8_t index);  // 0 = juengster Start
bool     historyAllBrownout();            // alle Eintraege Unterspannung?

// Von aussen einen Eintrag ergaenzen, z. B. "Werksreset"
void noteEvent(const char *shortText);

void clearHistory();
String historyLine();                     // kompakt fuer die Weboberflaeche

void printState();

} // namespace Watchdog
