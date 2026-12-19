// ---------------------------------------------------------------------------
// timekeeper.h -- Uhrzeit per NTP, fuer die Nachtabsenkung
//
// Die Zeitzone kommt als POSIX-TZ-Zeichenkette, nicht als Stundenversatz.
// Damit erledigt die Standardbibliothek die Sommerzeitumstellung selbst --
// bei einer Wallbox, die jahrelang durchlaeuft, ist das kein Detail.
// Vorgabe: CET-1CEST,M3.5.0,M10.5.0/3
//
// Ohne Netz bleibt die Zeit ungueltig. Die Nachtabsenkung greift dann nicht,
// statt zu raten.
// ---------------------------------------------------------------------------
#pragma once

#include <Arduino.h>

namespace Timekeeper {

void begin();          // nach dem Verbinden aufrufen
void loop();

bool     isSynced();
int      hour();       // 0..23, -1 wenn keine gueltige Zeit
String   text();       // "23:41:07" oder "nicht synchronisiert"
uint32_t syncedAt();   // millis() des letzten Abgleichs

// true, wenn die aktuelle Stunde im konfigurierten Nachtfenster liegt
bool isNight();

} // namespace Timekeeper
