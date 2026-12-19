// ---------------------------------------------------------------------------
// mqtt_client.h -- Anbindung an den Energiemanager
//
// Eingaenge, je Gruppe ein Topic:
//   <basis>/car/set    {"r":0,"g":255,"b":0}
//   <basis>/home/set   {"r":255,"g":120,"b":0,"blink":500,"brightness":180,"ttl":300}
//
// Optionale Felder: blink (Millisekunden je Halbperiode, 0 = Dauerlicht),
// brightness (0..255, uebersteuert die Umgebungslichtregelung fuer diese
// Gruppe), ttl (Sekunden bis zum Verfall; fehlt das Feld, gilt die in der
// Konfiguration hinterlegte Vorgabe). Eine leere Nachricht oder {"off":true}
// schaltet die Gruppe dunkel.
//
// Ausgaenge:
//   <basis>/available   "online" / "offline"   retained, mit Last Will
//   <basis>/status      Sammelmeldung, retained
//
// Die Statusmeldung enthaelt auch den gespiegelten Ladezustand aus den
// PWM-Eingaengen. Damit bekommt der Energiemanager die Anzeige der Wallbox als
// zweiten, unabhaengigen Kanal, ohne den WARP4 selbst abfragen zu muessen.
// ---------------------------------------------------------------------------
#pragma once

#include <Arduino.h>

namespace MqttClient {

void begin();
void loop();

// Konfiguration hat sich geaendert: Verbindung neu aufbauen
void reconfigure();

bool        isEnabled();        // Broker konfiguriert?
bool        isConnected();
const char *stateText();
uint32_t    messagesReceived();
uint32_t    lastErrorCode();

// Statusmeldung sofort senden (sonst alle 10 s und bei Aenderungen)
void publishStatus();

// Discovery-Entitaeten unter diesem Praefix abmelden. Vor einer Praefix-
// aenderung mit dem ALTEN Praefix aufrufen.
void unannounce(const char *prefix);

} // namespace MqttClient
