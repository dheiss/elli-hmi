// ---------------------------------------------------------------------------
// net_wifi.h -- WLAN-Verbindung, Access-Point-Portal, mDNS
//
// Ablauf beim Start:
//   1. Sind Zugangsdaten hinterlegt, Verbindungsversuch mit Zeitlimit.
//   2. Klappt das nicht (oder gibt es keine Daten), oeffnet der ESP32 einen
//      offenen Access Point mit Captive Portal.
//   3. Im AP-Betrieb wird periodisch erneut versucht, ins konfigurierte Netz
//      zu kommen -- damit kommt die Wallbox nach einem Routerausfall von
//      allein zurueck, ohne dass jemand das Gehaeuse oeffnet.
//
// Nach erfolgreicher Verbindung wird mDNS unter dem eindeutigen Hostnamen
// gestartet, also warp-hmi-<letzte drei MAC-Bytes>.local.
//
// Alles laeuft nicht-blockierend: der ESP32-S2 hat nur einen Kern, und die
// LED-Aktualisierung darf nicht stehenbleiben.
// ---------------------------------------------------------------------------
#pragma once

#include <Arduino.h>
#include <IPAddress.h>

namespace Net {

enum class State : uint8_t {
    Idle,          // noch nichts unternommen
    Connecting,    // Verbindungsversuch laeuft
    Connected,     // im konfigurierten Netz
    Portal         // Access Point mit Konfigurationsportal
};

void   begin();
void   loop();

State  state();
const char *stateText();
bool   isConnected();
bool   isPortal();

IPAddress ip();          // im Portalbetrieb die AP-Adresse
String    ssid();
int32_t   rssi();
String    mac();
uint32_t  uptimeSeconds();

// Neue Zugangsdaten uebernehmen und sofort verbinden (aus dem Webportal)
void   applyCredentials(const char *ssid, const char *pass);

// Portal von aussen erzwingen, z. B. ueber die Weboberflaeche
void   startPortal();

// Netzsuche fuer die Portalseite. Laeuft asynchron, damit die Seite sofort
// antwortet; das Ergebnis wird beim naechsten Aufruf abgeholt.
void   startScan();
int    scanResultCount();   // -1 = laeuft noch
struct ScanEntry { String ssid; int32_t rssi; bool open; uint8_t channel; };
bool   scanResult(int index, ScanEntry &out);

} // namespace Net
