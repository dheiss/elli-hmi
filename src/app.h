// ---------------------------------------------------------------------------
// app.h -- Schnittstelle der Anwendungslogik
//
// Damit die Weboberflaeche dieselben Routinen aufruft wie die serielle
// Konsole, statt sie zu duplizieren.
//
// Wichtig fuer Web-Handler: die Testroutinen blockieren mehrere Sekunden. Der
// ESP32-S2 hat nur einen Kern, ein Test direkt im HTTP-Handler wuerde die
// Verbindung in einen Zeitfehler laufen lassen. Deshalb der Auftragspuffer:
// der Handler merkt den Test nur vor und antwortet sofort, ausgefuehrt wird er
// in loop(). Die Seite laedt sich nach der geschaetzten Dauer selbst neu.
// ---------------------------------------------------------------------------
#pragma once

#include <Arduino.h>

namespace App {

// --- Zustand ---------------------------------------------------------------
bool    ledDriverOk();
bool    lightSensorOk();
float   lastLux();            // zuletzt gemessen, aus dem Dauerbetrieb
uint8_t brightness();         // aktuell gesetzte Gesamthelligkeit
bool    autoBrightnessOn();
void    setAutoBrightness(bool on);

// --- Testauftraege ---------------------------------------------------------
enum class Job : uint8_t {
    None = 0,
    Channels,        // OUT0..OUT23 einzeln
    Modules,         // je Modul rot/gruen/blau/weiss
    BrightnessRamp,  // Dimmrampe je Modul
    Bank,            // Bank-Atmen
    Rainbow,         // Regenbogen
    Scale,           // Log gegen Linear
    Groups,          // L_Charge / L_Car / L_Home / L_RFID
    WhiteTimed,      // alles weiss, zeitbegrenzt
    AllOff,
    RunAll
};

struct JobInfo {
    Job         id;
    const char *label;
    uint16_t    seconds;      // geschaetzte Dauer, fuer den Seitenneuaufbau
};

uint8_t        jobCount();
const JobInfo &jobAt(uint8_t index);
const JobInfo *jobById(Job id);

// Auftrag vormerken. Liefert false, wenn gerade schon einer laeuft.
bool request(Job job);
bool jobRunning();
const char *runningJobLabel();

// Gehoert in loop(): fuehrt einen vorgemerkten Auftrag aus
void processJobs();

// Sensor- und Helligkeitsregelung, gehoert ebenfalls in loop()
void sensorTick();

} // namespace App
