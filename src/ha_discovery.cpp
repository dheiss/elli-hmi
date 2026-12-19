#include "ha_discovery.h"

#include <ArduinoJson.h>

#include "config.h"
#include "net_wifi.h"
#include "version.h"

namespace HaDiscovery {

// ---------------------------------------------------------------------------
// Entitaetstabelle
// ---------------------------------------------------------------------------
// Eine Zeile je Entitaet. Die Lichter weichen stark genug ab, dass sie eigene
// Funktionen bekommen; alles andere ist Status lesen und ein Template drauf.

struct Simple {
    const char *component;      // sensor | binary_sensor
    const char *object;         // eindeutig je Geraet, geht in Topic und ID
    const char *name;           // Anzeigename unterhalb des Geraets
    const char *valueTemplate;
    const char *unit;           // nullptr = ohne Einheit
    const char *deviceClass;    // nullptr = keine
    const char *stateClass;     // nullptr = keine
    const char *icon;           // nullptr = Vorgabe
    bool        diagnostic;     // in Home Assistant unter "Diagnose" einsortiert
    bool        availability;   // an das Last-Will-Topic haengen
};

// value_json.<Gruppe> ist genau die Struktur, die publishStatus() erzeugt.
#define GROUP_ON(g) \
    "{{ 'ON' if value_json." g ".r|int(0)+value_json." g ".g|int(0)" \
    "+value_json." g ".b|int(0) > 0 else 'OFF' }}"

static const Simple kSimple[] = {
    // component        object          name
    { "sensor",        "lux",          "Umgebungslicht",
      "{{ value_json.lux }}", "lx", "illuminance", "measurement", nullptr, false, true },

    { "sensor",        "brightness",   "Anzeigehelligkeit",
      "{{ value_json.brightness }}", nullptr, nullptr, "measurement",
      "mdi:brightness-6", true, true },

    { "sensor",        "rssi",         "Signalstaerke",
      "{{ value_json.rssi }}", "dBm", "signal_strength", "measurement",
      nullptr, true, false },

    { "sensor",        "uptime",       "Laufzeit",
      "{{ value_json.uptime }}", "s", "duration", "total_increasing",
      nullptr, true, false },

    { "sensor",        "fw",           "Firmware",
      "{{ value_json.fw }}", nullptr, nullptr, nullptr,
      "mdi:chip", true, false },

    // Die gespiegelte Ladeanzeige als Hexfarbe. Praktisch fuer Dashboards und
    // als zweiter, von der WARP4-API unabhaengiger Kanal.
    { "sensor",        "charge_rgb",   "Ladeanzeige Farbe",
      "{{ '#%02X%02X%02X' | format(value_json.charge.r|int(0),"
      "value_json.charge.g|int(0),value_json.charge.b|int(0)) }}",
      nullptr, nullptr, nullptr, "mdi:palette", false, true },

    { "binary_sensor", "charge_active", "Ladeanzeige aktiv",
      "{{ 'ON' if value_json.charge_active else 'OFF' }}",
      nullptr, "light", nullptr, nullptr, false, true },

    { "binary_sensor", "charge_blink", "Ladeanzeige blinkt",
      "{{ 'ON' if value_json.charge_blinking else 'OFF' }}",
      nullptr, nullptr, nullptr, "mdi:flash", true, true },

    { "binary_sensor", "rfid",         "RFID-Anzeige",
      GROUP_ON("L_RFID"), nullptr, "light", nullptr, nullptr, false, true },
};

static const uint8_t kSimpleCount = sizeof(kSimple) / sizeof(kSimple[0]);

// Die beiden per MQTT steuerbaren Gruppen.
struct LightDef {
    const char *object;      // car | home
    const char *name;
    const char *group;       // Schluessel in der Statusmeldung
    const char *commandSuffix;
};

static const LightDef kLights[] = {
    { "car",  "Anzeige Auto", "L_Car",  "car/set"  },
    { "home", "Anzeige Haus", "L_Home", "home/set" },
};

static const uint8_t kLightCount = sizeof(kLights) / sizeof(kLights[0]);

uint8_t entityCount() { return kSimpleCount + kLightCount; }

// ---------------------------------------------------------------------------
// Hilfsfunktionen
// ---------------------------------------------------------------------------

// Knotenname fuer Topic und unique_id: der Hostname, aber ohne Zeichen, die
// in einer Entity-ID nichts zu suchen haben.
static String nodeId() {
    const char *src = Cfg::hostname();
    char buf[40];
    size_t n = 0;
    for (; src[n] && n < sizeof(buf) - 1; n++) {
        const char ch = src[n];
        if (ch >= 'a' && ch <= 'z')      buf[n] = ch;
        else if (ch >= 'A' && ch <= 'Z') buf[n] = ch - 'A' + 'a';
        else if (ch >= '0' && ch <= '9') buf[n] = ch;
        else                             buf[n] = '_';
    }
    buf[n] = '\0';
    return String(buf);
}

static String configTopic(const char *prefix, const char *component,
                          const String &node, const char *object) {
    String t = prefix;
    t += '/'; t += component;
    t += '/'; t += node;
    t += '/'; t += object;
    t += "/config";
    return t;
}

// Der Geraeteblock wiederholt sich in jeder Nachricht -- so ordnet Home
// Assistant alle Entitaeten demselben Geraet zu, unabhaengig von der
// Reihenfolge, in der die Nachrichten ankommen.
static void addDevice(JsonDocument &doc, const String &node) {
    JsonObject dev = doc["device"].to<JsonObject>();
    // identifiers darf eine Liste oder eine einzelne Zeichenkette sein;
    // Home Assistant macht aus letzterer selbst eine Liste.
    dev["identifiers"] = node;
    dev["name"]         = Cfg::hostname();
    dev["manufacturer"] = "elli-hmi";
    dev["model"]        = "Elli Pro HMI (LP5024 + OPT3001)";
    dev["sw_version"]   = Version::commit();
    if (Net::isConnected()) {
        String url = "http://";
        url += Net::ip().toString();
        url += '/';
        dev["configuration_url"] = url;
    }
}

static bool send(PubSubClient &mqtt, const String &topic, JsonDocument &doc) {
    String out;
    serializeJson(doc, out);

    // Der Sendepuffer von PubSubClient muss Topic plus Nutzlast plus Kopf
    // fassen. Lieber hier auffallen als still eine Entitaet verlieren.
    if (out.length() + topic.length() + 16 > 2048) {
        Serial.printf("[ha] %s zu gross (%u Byte), uebersprungen\n",
                      topic.c_str(), (unsigned)out.length());
        return false;
    }
    const bool ok = mqtt.publish(topic.c_str(), out.c_str(), true);
    if (!ok) Serial.printf("[ha] senden fehlgeschlagen: %s\n", topic.c_str());
    return ok;
}

// ---------------------------------------------------------------------------
// Anmelden
// ---------------------------------------------------------------------------

uint8_t announce(PubSubClient &mqtt, const String &base) {
    const Config &c = Cfg::get();
    if (!c.haDiscovery) return 0;

    const String node  = nodeId();
    const String avail = base + "/available";
    uint8_t sent = 0;

    for (uint8_t i = 0; i < kSimpleCount; i++) {
        const Simple &e = kSimple[i];
        JsonDocument doc;

        // "~" spart in jeder Nachricht die Wiederholung des Basis-Topics.
        doc["~"]            = base;
        doc["name"]         = e.name;
        doc["unique_id"]    = node + "_" + e.object;
        doc["object_id"]    = node + "_" + e.object;
        doc["state_topic"]  = "~/status";
        doc["value_template"] = e.valueTemplate;

        if (e.unit)        doc["unit_of_measurement"] = e.unit;
        if (e.deviceClass) doc["device_class"]        = e.deviceClass;
        if (e.stateClass)  doc["state_class"]         = e.stateClass;
        if (e.icon)        doc["icon"]                = e.icon;
        if (e.diagnostic)  doc["entity_category"]     = "diagnostic";

        // Nicht an jede Entitaet: Laufzeit und Signalstaerke sind gerade dann
        // interessant, wenn man wissen will, warum etwas nicht mehr meldet.
        if (e.availability) doc["availability_topic"] = avail;

        addDevice(doc, node);
        if (send(mqtt, configTopic(c.haPrefix, e.component, node, e.object), doc))
            sent++;
    }

    for (uint8_t i = 0; i < kLightCount; i++) {
        const LightDef &l = kLights[i];
        JsonDocument doc;

        doc["~"]         = base;
        doc["name"]      = l.name;
        doc["unique_id"] = node + "_" + l.object;
        doc["object_id"] = node + "_" + l.object;

        // Template-Schema, weil die Firmware blankes {"r":..,"g":..,"b":..}
        // erwartet und nicht das JSON-Schema von Home Assistant.
        doc["schema"]        = "template";
        doc["state_topic"]   = "~/status";
        doc["command_topic"] = String("~/") + l.commandSuffix;
        doc["availability_topic"] = avail;

        doc["command_on_template"] =
            "{\"r\":{{ red|default(255) }},\"g\":{{ green|default(255) }},"
            "\"b\":{{ blue|default(255) }}}";
        doc["command_off_template"] = "{\"off\":true}";

        String g = l.group;
        doc["state_template"] = "{{ 'on' if value_json." + g + ".r|int(0)+value_json."
                              + g + ".g|int(0)+value_json." + g
                              + ".b|int(0) > 0 else 'off' }}";
        doc["red_template"]   = "{{ value_json." + g + ".r }}";
        doc["green_template"] = "{{ value_json." + g + ".g }}";
        doc["blue_template"]  = "{{ value_json." + g + ".b }}";

        // Bewusst ohne brightness_template: ein Helligkeitswert aus Home
        // Assistant landet im Feld "brightness" und uebersteuert damit die
        // Umgebungslichtregelung fuer diese Gruppe dauerhaft. Das soll eine
        // bewusste Entscheidung bleiben und nicht am Schieberegler passieren.

        addDevice(doc, node);
        if (send(mqtt, configTopic(c.haPrefix, "light", node, l.object), doc))
            sent++;
    }

    Serial.printf("[ha] %u von %u Entitaeten unter %s/ angemeldet\n",
                  sent, entityCount(), c.haPrefix);
    return sent;
}

// ---------------------------------------------------------------------------
// Abmelden
// ---------------------------------------------------------------------------

uint8_t remove(PubSubClient &mqtt, const char *prefix) {
    if (!prefix || !prefix[0]) return 0;

    const String node = nodeId();
    uint8_t cleared = 0;

    // Leere Nutzlast mit retained-Flag loescht die Nachricht beim Broker.
    for (uint8_t i = 0; i < kSimpleCount; i++)
        if (mqtt.publish(configTopic(prefix, kSimple[i].component, node,
                                     kSimple[i].object).c_str(), "", true))
            cleared++;

    for (uint8_t i = 0; i < kLightCount; i++)
        if (mqtt.publish(configTopic(prefix, "light", node,
                                     kLights[i].object).c_str(), "", true))
            cleared++;

    Serial.printf("[ha] %u Entitaeten unter %s/ abgemeldet\n", cleared, prefix);
    return cleared;
}

} // namespace HaDiscovery
