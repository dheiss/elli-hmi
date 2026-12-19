// ---------------------------------------------------------------------------
// version.h -- Kennung des laufenden Firmware-Stands
//
// Die Werte setzt scripts/version.py beim Bauen aus Git. Nach einem
// OTA-Update ist das der einzige verlaessliche Weg, um zu sehen, welcher
// Stand tatsaechlich auf dem Geraet laeuft -- ein hochgeladenes Update, das
// stillschweigend nicht uebernommen wurde, faellt sonst erst auf, wenn eine
// erwartete Funktion fehlt.
//
// Die Kennung steht an vier Stellen: im Startlog, bei "v" auf der Konsole,
// in der Fusszeile JEDER Webseite und in der MQTT-Statusmeldung.
// ---------------------------------------------------------------------------
#pragma once

#include <Arduino.h>

// Rueckfallwerte, falls ohne das Skript gebaut wird
#ifndef FW_COMMIT
#define FW_COMMIT "unbekannt"
#endif
#ifndef FW_BRANCH
#define FW_BRANCH "?"
#endif
#ifndef FW_BUILD_TIME
#define FW_BUILD_TIME __DATE__ " " __TIME__
#endif

namespace Version {

inline const char *commit()    { return FW_COMMIT; }
inline const char *branch()    { return FW_BRANCH; }
inline const char *buildTime() { return FW_BUILD_TIME; }

// "6adac39 (main), gebaut 2026-12-19 15:50 UTC"
inline String line() {
    String s = commit();
    s += " (";
    s += branch();
    s += "), gebaut ";
    s += buildTime();
    return s;
}

// Kurzform fuer Fusszeilen: "6adac39 (main)"
inline String shortLine() {
    String s = commit();
    s += " (";
    s += branch();
    s += ")";
    return s;
}

inline void print() {
    Serial.printf("[fw] Stand %s (%s), gebaut %s\n", commit(), branch(), buildTime());
}

} // namespace Version
