#include "net_wifi.h"
#include "config.h"

#include <WiFi.h>
#include <DNSServer.h>
#include <ESPmDNS.h>

namespace Net {

static constexpr uint32_t CONNECT_TIMEOUT_MS = 20000;
static constexpr uint32_t PORTAL_RETRY_MS    = 180000;  // alle 3 Minuten erneut versuchen
static constexpr uint32_t RECONNECT_MIN_MS   = 5000;
static constexpr uint32_t RECONNECT_MAX_MS   = 60000;

static DNSServer  s_dns;
static State      s_state        = State::Idle;
static uint32_t   s_attemptStart = 0;
static uint32_t   s_nextRetry    = 0;
static uint32_t   s_backoff      = RECONNECT_MIN_MS;
static uint32_t   s_bootMillis   = 0;
static bool       s_mdnsUp       = false;
static bool       s_scanRunning  = false;

static const IPAddress AP_IP(192, 168, 4, 1);

// ---------------------------------------------------------------------------
static void applyTxPower() {
    const uint8_t dbm = Cfg::get().wifiTxPowerDbm;
    if (dbm == 0) return;                       // volle Leistung, nichts tun

    wifi_power_t level;
    if      (dbm >= 19) level = WIFI_POWER_19dBm;
    else if (dbm >= 17) level = WIFI_POWER_17dBm;
    else if (dbm >= 15) level = WIFI_POWER_15dBm;
    else if (dbm >= 13) level = WIFI_POWER_13dBm;
    else if (dbm >= 11) level = WIFI_POWER_11dBm;
    else                level = WIFI_POWER_8_5dBm;

    if (WiFi.setTxPower(level))
        Serial.printf("[net] Sendeleistung auf etwa %u dBm begrenzt\n", dbm);
    else
        Serial.println(F("[net] Sendeleistung liess sich nicht setzen"));
}

// ---------------------------------------------------------------------------
static void startMdns() {
    if (s_mdnsUp) return;
    if (MDNS.begin(Cfg::hostname())) {
        MDNS.addService("http", "tcp", 80);
        s_mdnsUp = true;
        Serial.printf("[net] mDNS aktiv: http://%s.local/\n", Cfg::hostname());
    } else {
        Serial.println(F("[net] mDNS liess sich nicht starten."));
    }
}

static void stopPortal() {
    if (s_state != State::Portal) return;
    s_dns.stop();
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
}

void startPortal() {
    if (s_state == State::Portal) return;
    WiFi.mode(WIFI_AP_STA);                    // STA aktiv lassen, um weiter zu suchen
    WiFi.softAPConfig(AP_IP, AP_IP, IPAddress(255, 255, 255, 0));
    WiFi.softAP(Cfg::apSsid());                // offen, wie bei vergleichbaren Geraeten ueblich
    s_dns.setErrorReplyCode(DNSReplyCode::NoError);
    s_dns.start(53, "*", AP_IP);               // Captive Portal: alles auf uns umleiten

    s_state     = State::Portal;
    s_nextRetry = millis() + PORTAL_RETRY_MS;

    Serial.println(F("\n[net] Konfigurationsportal aktiv"));
    Serial.printf ("      SSID  %s  (offen)\n", Cfg::apSsid());
    Serial.printf ("      URL   http://%s/\n", AP_IP.toString().c_str());
}

static void beginConnect() {
    Serial.printf("[net] verbinde mit \"%s\" als \"%s\" ...\n",
                  Cfg::get().wifiSsid, Cfg::hostname());
    WiFi.persistent(false);

    // Reihenfolge ist wichtig: beim Moduswechsel wird das Netzwerk-Interface
    // neu angelegt, ein vorher gesetzter Hostname geht dabei verloren. Er muss
    // nach mode() und vor begin() gesetzt werden, sonst meldet sich das Geraet
    // beim DHCP-Server unter dem Vorgabenamen esp32s2-XXXXXX.
    WiFi.mode(s_state == State::Portal ? WIFI_AP_STA : WIFI_STA);
    WiFi.setHostname(Cfg::hostname());

    // Sendeleistung begrenzen, falls konfiguriert. Senkt die Stromspitzen
    // spuerbar -- die Rettung bei einer Versorgung, die knapp bemessen ist.
    // Muss nach mode() und vor begin() stehen.
    applyTxPower();

    WiFi.begin(Cfg::get().wifiSsid, Cfg::get().wifiPass);
    s_attemptStart = millis();
    if (s_state != State::Portal) s_state = State::Connecting;
}

// ---------------------------------------------------------------------------
void begin() {
    s_bootMillis = millis();
    WiFi.persistent(false);
    WiFi.setAutoReconnect(false);              // wir steuern die Wiederholungen selbst

    if (Cfg::isConfigured()) {
        beginConnect();
    } else {
        Serial.println(F("[net] keine Zugangsdaten hinterlegt."));
        startPortal();
    }
}

void loop() {
    if (s_state == State::Portal) s_dns.processNextRequest();

    const bool up = (WiFi.status() == WL_CONNECTED);

    switch (s_state) {
        case State::Connecting:
            if (up) {
                s_state   = State::Connected;
                s_backoff = RECONNECT_MIN_MS;
                Serial.printf("[net] verbunden, IP %s, RSSI %d dBm\n",
                              WiFi.localIP().toString().c_str(), (int)WiFi.RSSI());
                startMdns();
            } else if (millis() - s_attemptStart > CONNECT_TIMEOUT_MS) {
                Serial.println(F("[net] Verbindung fehlgeschlagen."));
                startPortal();
            }
            break;

        case State::Connected:
            if (!up) {
                Serial.println(F("[net] Verbindung verloren."));
                s_mdnsUp    = false;
                MDNS.end();
                s_state     = State::Idle;
                s_nextRetry = millis() + s_backoff;
            }
            break;

        case State::Idle:
            if (!Cfg::isConfigured()) { startPortal(); break; }
            if ((int32_t)(millis() - s_nextRetry) >= 0) {
                beginConnect();
                // Wartezeit bis zum naechsten Versuch verdoppeln
                s_backoff = min(s_backoff * 2, RECONNECT_MAX_MS);
            }
            break;

        case State::Portal:
            if (up) {                           // Hintergrundversuch war erfolgreich
                Serial.printf("[net] verbunden, IP %s -- Portal wird beendet.\n",
                              WiFi.localIP().toString().c_str());
                stopPortal();
                s_state   = State::Connected;
                s_backoff = RECONNECT_MIN_MS;
                startMdns();
            } else if (Cfg::isConfigured() && (int32_t)(millis() - s_nextRetry) >= 0) {
                s_nextRetry = millis() + PORTAL_RETRY_MS;
                beginConnect();                 // im Hintergrund, Portal bleibt offen
            }
            break;
    }
}

// ---------------------------------------------------------------------------
State       state()       { return s_state; }
bool        isConnected() { return s_state == State::Connected; }
bool        isPortal()    { return s_state == State::Portal; }
IPAddress   ip()          { return isPortal() ? WiFi.softAPIP() : WiFi.localIP(); }
String      ssid()        { return isPortal() ? String(Cfg::apSsid()) : WiFi.SSID(); }
int32_t     rssi()        { return isConnected() ? WiFi.RSSI() : 0; }
String      mac()         { return WiFi.macAddress(); }
uint32_t    uptimeSeconds() { return (millis() - s_bootMillis) / 1000; }

const char *stateText() {
    switch (s_state) {
        case State::Connected:  return "verbunden";
        case State::Connecting: return "verbinde";
        case State::Portal:     return "Konfigurationsportal";
        default:                return "getrennt";
    }
}

void applyCredentials(const char *ssid, const char *pass) {
    Config &c = Cfg::get();
    snprintf(c.wifiSsid, sizeof(c.wifiSsid), "%s", ssid ? ssid : "");
    snprintf(c.wifiPass, sizeof(c.wifiPass), "%s", pass ? pass : "");
    Cfg::save();

    // Hostname kann sich geaendert haben: mDNS abbauen und nach dem
    // Verbinden mit dem neuen Namen neu anmelden
    if (s_mdnsUp) { MDNS.end(); s_mdnsUp = false; }

    s_backoff   = RECONNECT_MIN_MS;
    s_nextRetry = millis();
    if (s_state == State::Connected) s_state = State::Connecting;
    beginConnect();
}

// ---------------------------------------------------------------------------
// Netzsuche
// ---------------------------------------------------------------------------
void startScan() {
    if (s_scanRunning) return;
    WiFi.scanDelete();
    WiFi.scanNetworks(true);        // asynchron, blockiert die LED-Schleife nicht
    s_scanRunning = true;
}

int scanResultCount() {
    const int n = WiFi.scanComplete();
    if (n == WIFI_SCAN_RUNNING) return -1;
    if (n == WIFI_SCAN_FAILED)  { s_scanRunning = false; return 0; }
    s_scanRunning = false;
    return n;
}

bool scanResult(int index, ScanEntry &out) {
    const int n = WiFi.scanComplete();
    if (n <= 0 || index < 0 || index >= n) return false;
    out.ssid    = WiFi.SSID(index);
    out.rssi    = WiFi.RSSI(index);
    out.open    = (WiFi.encryptionType(index) == WIFI_AUTH_OPEN);
    out.channel = WiFi.channel(index);
    return out.ssid.length() > 0;
}

} // namespace Net
