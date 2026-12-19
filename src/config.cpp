#include "config.h"
#include <Preferences.h>
#include <WiFi.h>
#include <stddef.h>

// esp_read_mac() liest direkt aus den eFuses und funktioniert auch, bevor der
// WLAN-Stack laeuft. WiFi.macAddress() liefert vorher nur Nullen -- genau das
// war die Ursache fuer den Hostnamen warp-hmi-000000.
#if __has_include(<esp_mac.h>)
  #include <esp_mac.h>          // ESP-IDF 5 (Arduino-Core 3.x)
#else
  #include <esp_system.h>       // aeltere Cores
#endif

namespace Cfg {

static constexpr uint32_t MAGIC   = 0x484D4901;   // "HMI" + Version 1
static constexpr const char *NS   = "warp-hmi";
static constexpr const char *KEY  = "cfg";

struct Blob {
    uint32_t magic;
    Config   cfg;
};

static Config s_cfg;
static bool   s_fromNvs = false;
static char   s_suffix[8]   = "";
static char   s_hostname[40] = "";
static char   s_apSsid[40]   = "";

// ---------------------------------------------------------------------------
// Liefert true, wenn eine brauchbare (nicht durchgaengig nullige) MAC kam
static bool readMac(uint8_t mac[6]) {
    memset(mac, 0, 6);
#if __has_include(<esp_mac.h>)
    if (esp_read_mac(mac, ESP_MAC_WIFI_STA) != ESP_OK) memset(mac, 0, 6);
#else
    if (esp_efuse_mac_get_default(mac) != ESP_OK) memset(mac, 0, 6);
#endif
    for (uint8_t i = 0; i < 6; i++) if (mac[i]) return true;

    // Letzte Rueckfallebene, falls der Core etwas anderes erwartet
    WiFi.macAddress(mac);
    for (uint8_t i = 0; i < 6; i++) if (mac[i]) return true;
    return false;
}

static void buildNames() {
    // Solange noch keine gueltige MAC vorlag, bei jedem Aufruf erneut versuchen
    if (s_suffix[0] == '\0') {
        uint8_t mac[6];
        if (readMac(mac))
            snprintf(s_suffix, sizeof(s_suffix), "%02x%02x%02x", mac[3], mac[4], mac[5]);
        else
            snprintf(s_suffix, sizeof(s_suffix), "%s", "");   // beim naechsten Mal nochmal
    }

    if (s_cfg.hostname[0] != '\0') {
        snprintf(s_hostname, sizeof(s_hostname), "%s", s_cfg.hostname);
    } else {
        snprintf(s_hostname, sizeof(s_hostname), "warp-hmi-%s", s_suffix);
    }

    char up[8];
    snprintf(up, sizeof(up), "%s", s_suffix);
    for (char *p = up; *p; p++) *p = toupper((unsigned char)*p);
    snprintf(s_apSsid, sizeof(s_apSsid), "WARP-HMI-%s", up);
}

// ---------------------------------------------------------------------------
bool load() {
    Preferences prefs;
    s_fromNvs = false;

    s_cfg = Config{};                         // erst die Vorgaben setzen

    if (prefs.begin(NS, true)) {              // nur lesen
        const size_t stored = prefs.getBytesLength(KEY);

        // Ein aelterer Block ist kuerzer als der heutige, weil Felder nur
        // hinten angehaengt werden. Dann wird der gemeinsame Anfang
        // uebernommen und die neuen Felder behalten ihre Vorgabewerte --
        // so ueberleben WLAN- und MQTT-Daten jede Erweiterung.
        if (stored >= sizeof(uint32_t) && stored <= sizeof(Blob)) {
            uint8_t buf[sizeof(Blob)] = {0};
            const size_t got = prefs.getBytes(KEY, buf, stored);
            uint32_t magic = 0;
            memcpy(&magic, buf, sizeof(magic));

            if (got == stored && magic == MAGIC) {
                const size_t offset = offsetof(Blob, cfg);
                if (got > offset) {
                    const size_t payload = got - offset;
                    memcpy(&s_cfg, buf + offset,
                           payload < sizeof(Config) ? payload : sizeof(Config));
                    s_fromNvs = true;
                    if (payload < sizeof(Config))
                        Serial.printf("[cfg] aelterer Block (%u statt %u Byte) uebernommen, "
                                      "neue Felder auf Vorgabe\n",
                                      (unsigned)payload, (unsigned)sizeof(Config));
                }
            }
        }
        prefs.end();
    }
    buildNames();
    return s_fromNvs;
}

bool save() {
    Preferences prefs;
    if (!prefs.begin(NS, false)) return false;

    Blob blob{};
    blob.magic = MAGIC;
    blob.cfg   = s_cfg;
    const size_t written = prefs.putBytes(KEY, &blob, sizeof(blob));
    prefs.end();

    buildNames();
    return written == sizeof(blob);
}

void factoryReset() {
    Preferences prefs;
    if (prefs.begin(NS, false)) {
        prefs.clear();
        prefs.end();
    }
    s_cfg     = Config{};
    s_fromNvs = false;
    buildNames();
}

Config     &get()             { return s_cfg; }
const char *chipSuffix()      { buildNames(); return s_suffix; }
const char *hostname()        { buildNames(); return s_hostname; }
const char *apSsid()          { buildNames(); return s_apSsid; }
bool        isConfigured()    { return s_cfg.wifiSsid[0] != '\0'; }
bool        wasLoadedFromNvs(){ return s_fromNvs; }

void print() {
    Serial.println(F("\nKonfiguration:"));
    Serial.printf("  Quelle        %s\n", s_fromNvs ? "NVS" : "Vorgabewerte");
    Serial.printf("  Hostname      %s\n", hostname());
    Serial.printf("  AP-SSID       %s\n", apSsid());
    Serial.printf("  WLAN          %s%s\n",
                  s_cfg.wifiSsid[0] ? s_cfg.wifiSsid : "(nicht konfiguriert)",
                  s_cfg.wifiPass[0] ? "  [Passwort gesetzt]" : "");
    Serial.printf("  MQTT          %s:%u  Basis %s\n",
                  s_cfg.mqttHost[0] ? s_cfg.mqttHost : "(nicht konfiguriert)",
                  s_cfg.mqttPort, s_cfg.mqttBase);
    Serial.printf("  MQTT-Benutzer %s\n",
                  s_cfg.mqttUser[0] ? s_cfg.mqttUser : "(keiner)");
    Serial.printf("  Helligkeit    automatisch %s, Bereich %u..%u\n",
                  s_cfg.autoBrightness ? "an" : "aus",
                  s_cfg.brightnessMin, s_cfg.brightnessMax);
    Serial.printf("  Nachtabsenk.  %s (%u..%u Uhr, max %u)\n",
                  s_cfg.nightDim ? "an" : "aus",
                  s_cfg.nightFrom, s_cfg.nightTo, s_cfg.nightMax);
    Serial.printf("  RFID          GPIO%u, aktiv %s, Blinken %u ms\n",
                  s_cfg.rfidPin, s_cfg.rfidActiveLow ? "low" : "high",
                  s_cfg.rfidBlinkMs);
}

} // namespace Cfg
