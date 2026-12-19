// ---------------------------------------------------------------------------
// ha_discovery.h -- MQTT-Discovery fuer Home Assistant (Stufe 7)
//
// Meldet die HMI beim Verbindungsaufbau als eigenes Geraet an. Home Assistant
// legt daraufhin alle Entitaeten selbst an; das YAML-Package aus
// homeassistant/ wird damit ueberfluessig.
//
// Die Discovery-Nachrichten gehen NICHT in den eigenen Topic-Baum, sondern
// unter <prefix>/<component>/<node>/<object>/config, per Vorgabe also unter
// homeassistant/. Sie sind retained, damit Home Assistant sie auch nach einem
// eigenen Neustart vorfindet, ohne dass die Wallbox gerade sendet.
//
// Genau deshalb muessen sie beim Abschalten wieder weg: eine retained Nachricht
// ueberlebt das Geraet, das sie gesendet hat. remove() ueberschreibt sie mit
// leerem Inhalt, was sie beim Broker loescht.
// ---------------------------------------------------------------------------
#pragma once

#include <Arduino.h>
#include <PubSubClient.h>

namespace HaDiscovery {

// Alle Entitaeten anmelden. Wird nach erfolgreichem Verbinden aufgerufen.
// base ist das Basis-Topic ohne Schraegstrich am Ende.
// Liefert die Anzahl erfolgreich gesendeter Konfigurationen.
uint8_t announce(PubSubClient &mqtt, const String &base);

// Alle Entitaeten wieder abmelden, mit dem angegebenen Praefix.
// Nach einer Praefixaenderung mit dem ALTEN Praefix aufrufen, sonst bleiben
// die alten Nachrichten als verwaiste Geraete in Home Assistant stehen.
uint8_t remove(PubSubClient &mqtt, const char *prefix);

// Anzahl der Entitaeten, die announce() anlegt -- fuer die Statusseite.
uint8_t entityCount();

} // namespace HaDiscovery
