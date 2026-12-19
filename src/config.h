// ---------------------------------------------------------------------------
// config.h -- Persistente Konfiguration im NVS
//
// Die gesamte Konfiguration liegt als ein Block im NVS, mit Magic und
// Versionsnummer davor. Passt beides nicht, werden die Vorgabewerte geladen
// statt Muell zu interpretieren -- das erspart Migrationen, solange sich die
// Struktur noch bewegt.
//
// Die MQTT- und Anzeigefelder sind schon jetzt angelegt, obwohl sie erst in
// spaeteren Stufen benutzt werden. So bleibt das NVS-Layout stabil und du
// verlierst die WLAN-Zugangsdaten nicht bei jedem Ausbauschritt.
// ---------------------------------------------------------------------------
#pragma once

#include <Arduino.h>

struct Config {
    // --- WLAN ---
    char     wifiSsid[33]   = "";
    char     wifiPass[64]   = "";
    char     hostname[33]   = "";      // leer = automatisch warp-hmi-<id>

    // --- MQTT (Stufe 3) ---
    char     mqttHost[65]   = "";
    uint16_t mqttPort       = 1883;
    char     mqttUser[33]   = "";
    char     mqttPass[65]   = "";
    char     mqttBase[65]   = "wallbox/hmi";
    uint16_t mqttTtlDefault = 300;     // Sekunden, 0 = ohne Verfall

    // --- Anzeige ---
    bool     autoBrightness = true;
    uint8_t  brightnessMin  = 8;
    uint8_t  brightnessMax  = 255;
    bool     nightDim       = false;
    uint8_t  nightFrom      = 22;      // Stunde
    uint8_t  nightTo        = 6;
    uint8_t  nightMax       = 40;

    // --- Eingaenge ---
    uint8_t  rfidPin        = 5;
    bool     rfidActiveLow  = true;    // Open Collector: Low = ein
    uint16_t rfidBlinkMs    = 125;     // 4 Hz, also 125 ms je Farbe

    // --- Ladezustandsspiegelung (Stufe 4) ---
    // ACHTUNG: neue Felder immer ANS ENDE haengen. Die Migration in
    // config.cpp uebernimmt einen aelteren, kuerzeren Block als Praefix --
    // das funktioniert nur, solange die bestehende Reihenfolge bleibt.
    bool     chargeMirror   = true;    // L_Charge aus den PWM-Eingaengen
    bool     lp5024LogScale = true;    // Log_Scale_EN im LP5024

    // --- Zeit (Stufe 5), weiterhin nur anhaengen ---
    char     ntpServer[48]  = "pool.ntp.org";
    char     timezone[48]   = "CET-1CEST,M3.5.0,M10.5.0/3";   // Mitteleuropa mit Sommerzeit

    // --- RFID-Farbverhaeltnis (Stufe 5b), weiterhin nur anhaengen ---
    // Weiss wirkt deutlich heller als Blau, weil alle drei Kanaele leuchten.
    // Bei gleicher Dauer nimmt das Auge fast nur Weiss wahr; ein kurzer
    // Weissanteil ergibt den gewuenschten Wechsel.
    uint8_t  rfidWhitePct   = 20;      // Anteil Weiss an der Gesamtperiode

    // --- Onboard-LED (Stufe 6), weiterhin nur anhaengen ---
    bool     boardLed       = true;    // Diagnoseblinken auf der Platinen-LED
    uint8_t  boardLedPin    = 15;      // LOLIN S2 Mini: blaue LED an GPIO15
    bool     boardLedInvert = false;   // true, falls die LED gegen 3V3 haengt

    // --- WLAN-Sendeleistung (Stufe 6b), weiterhin nur anhaengen ---
    // Die Stromspitzen beim Senden sind die groesste Einzellast des ESP32.
    // Bricht die Versorgung darunter ein (Unterspannung im Startprotokoll),
    // senkt ein kleinerer Wert die Spitzen deutlich. 0 = volle Leistung.
    uint8_t  wifiTxPowerDbm = 0;       // 0, 8, 11, 13, 15, 17, 19

    // --- Home-Assistant-Discovery (Stufe 7), weiterhin nur anhaengen ---
    // Ab Werk an: das Geraet ist fuer den Betrieb an einem Haussystem gebaut.
    // Die Nachrichten liegen unter haPrefix, nicht im eigenen Topic-Baum, und
    // werden beim Abschalten wieder geloescht.
    bool     haDiscovery    = true;
    char     haPrefix[32]   = "homeassistant";
};

namespace Cfg {

// Laedt aus dem NVS; bei fehlendem oder unpassendem Block die Vorgaben.
// Liefert true, wenn ein gueltiger gespeicherter Block gefunden wurde.
bool load();
bool save();

// Alles auf Vorgabewerte und ins NVS schreiben
void factoryReset();

Config       &get();
const char   *chipSuffix();      // sechs Hexstellen aus der MAC, z. B. "a1b2c3"
const char   *hostname();        // konfigurierter Name oder warp-hmi-<suffix>
const char   *apSsid();          // WARP-HMI-<SUFFIX>

bool  isConfigured();            // WLAN-SSID hinterlegt?
bool  wasLoadedFromNvs();

void  print();                   // Konfiguration auf der Konsole, ohne Passwoerter

} // namespace Cfg
