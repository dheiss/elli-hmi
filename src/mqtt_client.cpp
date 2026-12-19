#include "mqtt_client.h"
#include "config.h"
#include "net_wifi.h"
#include "display.h"
#include "led_groups.h"
#include "app.h"
#include "pwm_meter.h"
#include "charge_mirror.h"
#include "version.h"
#include "ha_discovery.h"

#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>

namespace MqttClient {

static constexpr uint32_t RECONNECT_MIN_MS = 3000;
static constexpr uint32_t RECONNECT_MAX_MS = 60000;
static constexpr uint32_t STATUS_PERIOD_MS = 10000;

static WiFiClient   s_net;
static PubSubClient s_mqtt(s_net);

static uint32_t s_nextAttempt  = 0;
static uint32_t s_backoff      = RECONNECT_MIN_MS;
static uint32_t s_lastStatus   = 0;
static uint32_t s_received     = 0;
static int      s_lastError    = 0;
static char     s_clientId[40] = "";

// --- Topics ---------------------------------------------------------------
// Basis-Topic ohne Schraegstrich am Ende.
static String baseTopic() {
    String t = Cfg::get().mqttBase;
    while (t.length() && t[t.length() - 1] == '/') t.remove(t.length() - 1);
    return t;
}

static String topic(const char *suffix) {
    String t = baseTopic();
    t += "/";
    t += suffix;
    return t;
}

bool isEnabled()   { return Cfg::get().mqttHost[0] != '\0'; }
bool isConnected() { return s_mqtt.connected(); }
uint32_t messagesReceived() { return s_received; }
uint32_t lastErrorCode()    { return (uint32_t)s_lastError; }

const char *stateText() {
    if (!isEnabled())   return "nicht konfiguriert";
    if (isConnected())  return "verbunden";
    switch (s_lastError) {
        case -4: return "Zeitueberschreitung";
        case -3: return "Verbindung verloren";
        case -2: return "Verbindung fehlgeschlagen";
        case  1: return "Protokollversion abgelehnt";
        case  2: return "Client-Kennung abgelehnt";
        case  3: return "Broker nicht verfuegbar";
        case  4: return "Benutzer oder Passwort falsch";
        case  5: return "nicht berechtigt";
        default: return "getrennt";
    }
}

// --- Eingehende Nachrichten ----------------------------------------------
static void applyPayload(LedGroups::Group grp, const char *json, unsigned len) {
    // Leere Nachricht: Gruppe aus. Praktisch zum Loeschen retained messages.
    if (len == 0) { Display::clear(grp); return; }

    JsonDocument doc;
    const DeserializationError err = deserializeJson(doc, json, len);
    if (err) {
        Serial.printf("[mqtt] %s: JSON unlesbar (%s)\n",
                      LedGroups::name(grp), err.c_str());
        return;
    }

    if (doc["off"].is<bool>() && doc["off"].as<bool>()) { Display::clear(grp); return; }

    Display::Command cmd;
    cmd.r = (uint8_t)constrain((int)(doc["r"] | 0), 0, 255);
    cmd.g = (uint8_t)constrain((int)(doc["g"] | 0), 0, 255);
    cmd.b = (uint8_t)constrain((int)(doc["b"] | 0), 0, 255);
    cmd.blinkMs = (uint16_t)constrain((int)(doc["blink"] | 0), 0, 60000);

    // Unter 200 ms ist kein Fade mehr erkennbar, sondern Flackern.
    cmd.fadeMs  = (uint16_t)constrain((int)(doc["fade"] | 0), 0, 60000);
    if (cmd.fadeMs && cmd.fadeMs < 200) cmd.fadeMs = 200;

    if (doc["brightness"].is<int>())
        cmd.brightness = (int16_t)constrain((int)doc["brightness"].as<int>(), 0, 255);

    // Fehlt ttl, gilt die konfigurierte Vorgabe
    cmd.ttlSec = doc["ttl"].is<unsigned>() ? doc["ttl"].as<unsigned>()
                                           : Cfg::get().mqttTtlDefault;

    Display::setCommand(grp, cmd);
}

static void onMessage(char *topicIn, byte *payload, unsigned int length) {
    s_received++;
    const String t(topicIn);

    if      (t == topic("car/set"))  applyPayload(LedGroups::CAR,  (const char *)payload, length);
    else if (t == topic("home/set")) applyPayload(LedGroups::HOME, (const char *)payload, length);
    else Serial.printf("[mqtt] unerwartetes Topic: %s\n", topicIn);
}

// --- Statusmeldung --------------------------------------------------------
void publishStatus() {
    if (!s_mqtt.connected()) return;

    JsonDocument doc;

    // Gespiegelte Ladezustandsanzeige. Die Werte kommen aus dem laufenden
    // Messbetrieb von ChargeMirror -- hier selbst zu messen wuerde die
    // Statusmeldung jedes Mal um die Summe der Messfenster verzoegern.
    const LedGroups::Rgb cc = ChargeMirror::color();
    JsonObject charge = doc["charge"].to<JsonObject>();
    charge["r"] = cc.r;
    charge["g"] = cc.g;
    charge["b"] = cc.b;
    doc["charge_blinking"] = ChargeMirror::blinking();
    doc["charge_active"]   = ChargeMirror::anyLight();

    for (uint8_t i = 0; i < LedGroups::COUNT; i++) {
        const LedGroups::Group g = (LedGroups::Group)i;
        JsonObject o = doc[LedGroups::name(g)].to<JsonObject>();

        if (Display::hasCommand(g)) {
            // Die BEFOHLENE Farbe melden, nicht die gerade leuchtende: beim
            // Faden und Blinken ist letztere ein Momentwert, und Home
            // Assistant wuerde die Lampe dauernd flackern sehen und beim
            // Dunkelpunkt sogar als ausgeschaltet.
            const Display::Command &cmd = Display::command(g);
            o["r"] = cmd.r; o["g"] = cmd.g; o["b"] = cmd.b;

            const uint32_t left = Display::secondsLeft(g);
            if (left)          o["ttl"]   = left;
            if (cmd.fadeMs)    o["fade"]  = cmd.fadeMs;
            if (cmd.blinkMs)   o["blink"] = cmd.blinkMs;
        } else {
            // Ohne Befehl (L_Charge, L_RFID, Betriebsanzeige) ist die
            // tatsaechlich leuchtende Farbe genau das, was interessiert.
            const LedGroups::Rgb c = LedGroups::color(g);
            o["r"] = c.r; o["g"] = c.g; o["b"] = c.b;
        }
    }

    doc["lux"]        = (int)(App::lastLux() * 10) / 10.0;
    doc["brightness"] = App::brightness();
    doc["auto"]       = App::autoBrightnessOn();
    doc["rssi"]       = (int)Net::rssi();
    doc["ip"]         = Net::ip().toString();
    doc["uptime"]     = Net::uptimeSeconds();
    doc["fw"]         = Version::commit();

    String out;
    serializeJson(doc, out);
    s_mqtt.publish(topic("status").c_str(), out.c_str(), true);
    s_lastStatus = millis();
}

// --- Verbindung -----------------------------------------------------------
static void connectNow() {
    const Config &c = Cfg::get();
    s_mqtt.setServer(c.mqttHost, c.mqttPort);
    s_mqtt.setCallback(onMessage);
    // 1 kB reichte fuer die Statusmeldung; die Discovery-Konfigurationen sind
    // mit Geraeteblock und Templates deutlich groesser.
    s_mqtt.setBufferSize(2048);

    if (s_clientId[0] == '\0')
        snprintf(s_clientId, sizeof(s_clientId), "%s", Cfg::hostname());

    const String avail = topic("available");
    Serial.printf("[mqtt] verbinde mit %s:%u ...\n", c.mqttHost, c.mqttPort);

    const bool ok = c.mqttUser[0]
        ? s_mqtt.connect(s_clientId, c.mqttUser, c.mqttPass,
                         avail.c_str(), 0, true, "offline")
        : s_mqtt.connect(s_clientId, nullptr, nullptr,
                         avail.c_str(), 0, true, "offline");

    if (!ok) {
        s_lastError = s_mqtt.state();
        Serial.printf("[mqtt] fehlgeschlagen: %s (%d)\n", stateText(), s_lastError);
        s_nextAttempt = millis() + s_backoff;
        s_backoff     = min(s_backoff * 2, RECONNECT_MAX_MS);
        return;
    }

    s_lastError = 0;
    s_backoff   = RECONNECT_MIN_MS;
    Serial.println(F("[mqtt] verbunden"));

    s_mqtt.publish(avail.c_str(), "online", true);
    s_mqtt.subscribe(topic("car/set").c_str());
    s_mqtt.subscribe(topic("home/set").c_str());
    Serial.printf("[mqtt] abonniert: %s, %s\n",
                  topic("car/set").c_str(), topic("home/set").c_str());

    // Erst anmelden, dann senden: Home Assistant wertet die Statusmeldung
    // sonst aus, bevor es die Entitaeten kennt, und verwirft sie.
    HaDiscovery::announce(s_mqtt, baseTopic());

    publishStatus();
}

// Entitaeten abmelden, solange die Verbindung noch steht. Wird von der
// Weboberflaeche aufgerufen, bevor eine Praefixaenderung gespeichert wird --
// sonst bleiben die alten retained Nachrichten als verwaistes Geraet stehen.
void unannounce(const char *prefix) {
    if (s_mqtt.connected()) HaDiscovery::remove(s_mqtt, prefix);
}

void begin() {
    s_nextAttempt = 0;
    s_backoff     = RECONNECT_MIN_MS;
    if (!isEnabled()) Serial.println(F("[mqtt] kein Broker konfiguriert"));
}

void reconfigure() {
    if (s_mqtt.connected()) s_mqtt.disconnect();
    s_clientId[0] = '\0';
    s_backoff     = RECONNECT_MIN_MS;
    s_nextAttempt = millis();
}

void loop() {
    if (!isEnabled() || !Net::isConnected()) return;

    if (!s_mqtt.connected()) {
        if ((int32_t)(millis() - s_nextAttempt) >= 0) connectNow();
        return;
    }

    s_mqtt.loop();

    if (millis() - s_lastStatus >= STATUS_PERIOD_MS) publishStatus();
}

} // namespace MqttClient
