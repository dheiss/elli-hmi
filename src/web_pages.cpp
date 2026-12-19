// ---------------------------------------------------------------------------
// web_pages.cpp -- Seiten Status, MQTT und Test
//
// Die Testseite ruft dieselben Routinen auf wie die serielle Konsole, ueber
// den Auftragspuffer in app.h. Der HTTP-Handler merkt den Test nur vor und
// antwortet sofort; ausgefuehrt wird er in loop(). Ohne das wuerde die
// Verbindung waehrend eines mehrsekuendigen Tests in einen Zeitfehler laufen,
// denn der ESP32-S2 hat nur einen Kern.
// ---------------------------------------------------------------------------
#include "web_pages.h"
#include "web_ui.h"
#include "app.h"
#include "config.h"
#include "net_wifi.h"
#include "status_led.h"
#include "led_groups.h"
#include "pwm_meter.h"
#include "mqtt_client.h"
#include "display.h"
#include "charge_mirror.h"
#include "rfid_input.h"
#include "timekeeper.h"
#include "watchdog.h"
#include "board_led.h"
#include "version.h"

#include <WebServer.h>

namespace WebPages {

static void row(String &s, const char *k, const String &v) {
    s += F("<tr><td>"); s += k; s += F("</td><td>"); s += v; s += F("</td></tr>");
}

static String swatch(const LedGroups::Rgb &c) {
    char buf[96];
    snprintf(buf, sizeof(buf),
             "<span style=\"display:inline-block;width:14px;height:14px;"
             "border-radius:3px;border:1px solid var(--line);vertical-align:-2px;"
             "background:#%02X%02X%02X\"></span> %u,%u,%u",
             c.r, c.g, c.b, c.r, c.g, c.b);
    return String(buf);
}

// ---------------------------------------------------------------------------
// Status
// ---------------------------------------------------------------------------
static String buildStatus() {
    String s;

    s += F("<div class=\"c\"><h2>Anzeige</h2><table>");
    for (uint8_t i = 0; i < LedGroups::COUNT; i++) {
        const LedGroups::Group g = (LedGroups::Group)i;
        row(s, LedGroups::name(g), swatch(LedGroups::color(g)));
    }
    row(s, "Helligkeit", String((int)App::brightness()) + " / 255" +
                         (App::autoBrightnessOn() ? " (geregelt)" : " (fest)"));
    row(s, "Betriebsanzeige", StatusLed::text(StatusLed::get()));
    row(s, "Onboard-LED", BoardLed::enabled() ? String(BoardLed::patternText())
                                              : String("abgeschaltet"));
    s += F("</table></div>");

    s += F("<div class=\"c\"><h2>Sensorik</h2><table>");
    if (App::lightSensorOk()) {
        char lux[24];
        snprintf(lux, sizeof(lux), "%.1f lx", App::lastLux());
        row(s, "Umgebungslicht", lux);
    } else {
        row(s, "Umgebungslicht", "Sensor nicht gefunden");
    }
    row(s, "LED-Treiber", App::ledDriverOk() ? "bereit" : "nicht gefunden");

    // Werte aus dem laufenden Messbetrieb; eigene Messungen wuerden den
    // Seitenaufbau um die Messfenster verzoegern
    for (uint8_t i = 0; i < PwmMeter::channelCount() && i < 3; i++) {
        char v[48];
        snprintf(v, sizeof(v), "%.1f %%  (%.0f Hz)",
                 ChargeMirror::duty(i), ChargeMirror::freq(i));
        row(s, PwmMeter::channels()[i].name, v);
    }
    row(s, "RFID-Eingang", String(RfidInput::active() ? "aktiv" : "inaktiv") +
                           " (GPIO" + String((int)Cfg::get().rfidPin) + ")");
    row(s, "Spiegelung", ChargeMirror::enabled()
                             ? (ChargeMirror::blinking() ? "aktiv, blinkt" : "aktiv")
                             : "abgeschaltet");
    s += F("</table></div>");

    s += F("<div class=\"c\"><h2>Verbindungen</h2><table>");
    row(s, "WLAN", String(Net::stateText()) + " (" + Net::ssid() + ")");
    if (Net::isConnected()) row(s, "Signal", String((int)Net::rssi()) + " dBm");
    row(s, "IP", Net::ip().toString());
    const Config &c = Cfg::get();
    if (c.mqttHost[0] == '\0') {
        row(s, "MQTT", "nicht konfiguriert");
    } else {
        row(s, "MQTT", String(c.mqttHost) + ":" + String(c.mqttPort) +
                       " – " + MqttClient::stateText());
        row(s, "Nachrichten", String((unsigned long)MqttClient::messagesReceived()));
        for (uint8_t i = 0; i < LedGroups::COUNT; i++) {
            const LedGroups::Group g = (LedGroups::Group)i;
            if (!Display::hasCommand(g)) continue;
            const uint32_t left = Display::secondsLeft(g);
            row(s, LedGroups::name(g), left ? ("gültig noch " + String((unsigned long)left) + " s")
                                            : String("ohne Verfall"));
        }
    }
    s += F("</table></div>");

    s += F("<div class=\"c\"><h2>Gerät</h2><table>");
    row(s, "Firmware", Version::commit() + String(" (") + Version::branch() + ")");
    row(s, "Gebaut",   Version::buildTime());
    row(s, "Kennung",  Cfg::chipSuffix());
    row(s, "MAC",      Net::mac());
    row(s, "Hostname", String(Cfg::hostname()) + ".local");
    row(s, "Laufzeit", String(Net::uptimeSeconds()) + " s");
    row(s, "Letzter Neustart", String(Watchdog::lastResetReason()) +
                               (Watchdog::enabled() ? String("") : String(" (Watchdog aus)")));
    row(s, "Starts insgesamt", String((unsigned long)Watchdog::bootCount()));
    row(s, "Startverlauf", Watchdog::historyLine());
    if (Watchdog::historyAllBrownout())
        row(s, "Hinweis", "Alle letzten Starts durch Unterspannung – "
                          "Netzteil, Kabel und Strombedarf prüfen.");
    row(s, "Uhrzeit", Timekeeper::text() +
                      (Timekeeper::isNight() ? String(" – Nachtabsenkung") : String("")));
    row(s, "Freier RAM", String(ESP.getFreeHeap() / 1024) + " kB");
    s += F("</table></div>");

    s += F("<div class=\"c\">");
    s += WebUi::button("/status", "Aktualisieren", true);
    s += F("</div>");
    return s;
}

// ---------------------------------------------------------------------------
// MQTT
// ---------------------------------------------------------------------------
static void checkbox(String &s, const char *label, const char *name, bool on);

static void field(String &s, const char *label, const char *name,
                  const char *value, const char *type = "text", int maxlen = 64) {
    s += F("<label>"); s += label; s += F("</label><input type=\"");
    s += type;
    s += F("\" name=\""); s += name;
    s += F("\" maxlength=\""); s += String(maxlen);
    s += F("\" value=\""); s += value; s += F("\">");
}

static String buildMqtt() {
    const Config &c = Cfg::get();
    String s;

    s += F("<form method=\"POST\" action=\"/mqttsave\"><div class=\"c\"><h2>Broker</h2>");
    field(s, "Server (Name oder IP)", "h", c.mqttHost, "text", 64);
    field(s, "Port", "p", String(c.mqttPort).c_str(), "number", 5);
    field(s, "Benutzer (optional)", "u", c.mqttUser, "text", 32);
    s += F("<label>Passwort (leer lassen = unverändert)</label>"
           "<input type=\"password\" name=\"w\" maxlength=\"64\" value=\"\">");
    s += F("</div><div class=\"c\"><h2>Home Assistant</h2>");
    checkbox(s, "Entitäten automatisch anmelden (Discovery)", "hd", c.haDiscovery);
    field(s, "Discovery-Präfix", "hp", c.haPrefix, "text", 31);
    s += F("<p style=\"font-size:.8rem;color:var(--muted);margin:.7rem 0 0\">"
           "Legt die Anzeige als eigenes Gerät in Home Assistant an. Das Präfix "
           "muss sich vom Basis-Topic unterscheiden und mit der Einstellung in "
           "Home Assistant übereinstimmen. Beim Abschalten oder Ändern werden "
           "die alten Einträge gelöscht.</p>");

    s += F("</div><div class=\"c\"><h2>Topics</h2>");
    field(s, "Basis-Topic", "b", c.mqttBase, "text", 64);
    field(s, "Standard-Gültigkeit in Sekunden (0 = ohne)", "t",
          String(c.mqttTtlDefault).c_str(), "number", 5);
    s += F("<p style=\"font-size:.8rem;color:var(--muted);margin:.7rem 0 0\">"
           "Eingänge: <code>&lt;Basis&gt;/car/set</code> und "
           "<code>&lt;Basis&gt;/home/set</code>, jeweils "
           "<code>{\"r\":0,\"g\":255,\"b\":0}</code>, optional mit "
           "<code>blink</code>, <code>brightness</code> und <code>ttl</code>.<br>"
           "Ausgänge: <code>&lt;Basis&gt;/status</code> und "
           "<code>&lt;Basis&gt;/available</code>.</p>");
    s += F("<input type=\"submit\" value=\"Speichern\"></div></form>");

    s += F("<div class=\"c\"><h2>Verbindung</h2><table>");
    row(s, "Zustand", MqttClient::stateText());
    if (MqttClient::isEnabled())
        row(s, "Empfangen", String((unsigned long)MqttClient::messagesReceived()));
    s += F("</table></div>");
    return s;
}

static void handleMqttSave() {
    WebServer &srv = WebUi::server();
    Config &c = Cfg::get();

    snprintf(c.mqttHost, sizeof(c.mqttHost), "%s", srv.arg("h").c_str());
    snprintf(c.mqttUser, sizeof(c.mqttUser), "%s", srv.arg("u").c_str());
    snprintf(c.mqttBase, sizeof(c.mqttBase), "%s", srv.arg("b").c_str());

    const long port = srv.arg("p").toInt();
    c.mqttPort = (port > 0 && port < 65536) ? (uint16_t)port : 1883;

    const long ttl = srv.arg("t").toInt();
    c.mqttTtlDefault = (ttl >= 0 && ttl < 65536) ? (uint16_t)ttl : 0;

    // Leeres Passwortfeld laesst das gespeicherte unangetastet
    const String pass = srv.arg("w");
    if (pass.length()) snprintf(c.mqttPass, sizeof(c.mqttPass), "%s", pass.c_str());

    // Discovery: die alten Eintraege muessen weg, BEVOR die neue Einstellung
    // gilt -- eine retained Nachricht ueberlebt sonst als verwaistes Geraet.
    // Dafuer wird noch mit dem alten Praefix und der alten Verbindung
    // abgemeldet.
    const bool   hdNew   = srv.hasArg("hd");
    const String hpNew   = srv.arg("hp");
    const bool   hdWasOn = c.haDiscovery;
    if (hdWasOn && (!hdNew || hpNew != c.haPrefix))
        MqttClient::unannounce(c.haPrefix);

    c.haDiscovery = hdNew;
    if (hpNew.length()) snprintf(c.haPrefix, sizeof(c.haPrefix), "%s", hpNew.c_str());

    const bool ok = Cfg::save();
    MqttClient::reconfigure();      // neue Einstellungen sofort anwenden

    String s = WebUi::pageHead("MQTT");
    s += F("<div class=\"c\"><h2>");
    s += ok ? F("Gespeichert") : F("Speichern fehlgeschlagen");
    s += F("</h2></div><div class=\"c\">");
    s += WebUi::button("/mqtt", "Zurück zu MQTT", true);
    s += WebUi::button("/", "Menü");
    s += F("</div>");
    s += WebUi::pageTail();
    srv.send(200, "text/html; charset=utf-8", s);
}


// ---------------------------------------------------------------------------
// Anzeige-Einstellungen
// ---------------------------------------------------------------------------
static void checkbox(String &s, const char *label, const char *name, bool on) {
    s += F("<label style=\"margin-top:12px\"><input type=\"checkbox\" name=\"");
    s += name;
    s += F("\" value=\"1\"");
    if (on) s += F(" checked");
    s += F("> ");
    s += label;
    s += F("</label>");
}

static String buildDisplayCfg() {
    const Config &c = Cfg::get();
    String s;

    s += F("<form method=\"POST\" action=\"/displaysave\">");

    s += F("<div class=\"c\"><h2>Helligkeit</h2>");
    checkbox(s, "Umgebungslicht-Kopplung", "ab", c.autoBrightness);
    field(s, "Untergrenze (0..255)", "bmin", String(c.brightnessMin).c_str(), "number", 3);
    field(s, "Obergrenze (0..255)",  "bmax", String(c.brightnessMax).c_str(), "number", 3);
    s += F("</div>");

    s += F("<div class=\"c\"><h2>Nachtabsenkung</h2>");
    checkbox(s, "aktiv", "nd", c.nightDim);
    field(s, "von Stunde (0..23)", "nf", String(c.nightFrom).c_str(), "number", 2);
    field(s, "bis Stunde (0..23)", "nt", String(c.nightTo).c_str(), "number", 2);
    field(s, "Höchsthelligkeit nachts", "nm", String(c.nightMax).c_str(), "number", 3);
    s += F("<p style=\"font-size:.8rem;color:var(--muted);margin:.7rem 0 0\">Aktuell: ");
    s += Timekeeper::text();
    s += Timekeeper::isNight() ? F(" – Absenkung greift") : F(" – Absenkung greift nicht");
    s += F("</p></div>");

    s += F("<div class=\"c\"><h2>Zeit</h2>");
    field(s, "NTP-Server", "ntp", c.ntpServer, "text", 47);
    field(s, "Zeitzone (POSIX-TZ)", "tz", c.timezone, "text", 47);
    s += F("<p style=\"font-size:.8rem;color:var(--muted);margin:.7rem 0 0\">"
           "Die TZ-Zeichenkette regelt auch die Sommerzeit. Mitteleuropa: "
           "<code>CET-1CEST,M3.5.0,M10.5.0/3</code></p></div>");

    s += F("<div class=\"c\"><h2>RFID-Eingang</h2>");
    field(s, "GPIO", "rp", String(c.rfidPin).c_str(), "number", 2);
    checkbox(s, "aktiv bei Low (Open Collector)", "ral", c.rfidActiveLow);
    field(s, "Halbe Periode in ms", "rb", String(c.rfidBlinkMs).c_str(), "number", 5);
    field(s, "Weissanteil in Prozent (5..95)", "rw", String(c.rfidWhitePct).c_str(), "number", 2);
    s += F("<p style=\"font-size:.8rem;color:var(--muted);margin:.7rem 0 0\">"
           "Eine Änderung des GPIO wirkt erst nach einem Neustart.</p></div>");

    s += F("<div class=\"c\"><h2>WLAN-Sendeleistung</h2>");
    field(s, "dBm (0 = volle Leistung; 8, 11, 13, 15, 17, 19)", "txp",
          String(c.wifiTxPowerDbm).c_str(), "number", 2);
    s += F("<p style=\"font-size:.8rem;color:var(--muted);margin:.7rem 0 0\">"
           "Die Sendespitzen sind die größte Einzellast des ESP32. Zeigt das "
           "Startprotokoll Unterspannung, senkt ein kleinerer Wert die Spitzen "
           "deutlich. Wirkt erst nach einem Neustart.</p></div>");

    s += F("<div class=\"c\"><h2>Onboard-LED</h2>");
    checkbox(s, "Diagnoseblinken auf der Platinen-LED", "bl", c.boardLed);
    field(s, "GPIO", "blp", String(c.boardLedPin).c_str(), "number", 2);
    checkbox(s, "invertiert (LED haengt gegen 3V3)", "bli", c.boardLedInvert);
    s += F("<p style=\"font-size:.8rem;color:var(--muted);margin:.7rem 0 0\">"
           "Im Normalbetrieb blitzt die LED alle drei Sekunden kurz auf. "
           "Bleibt dieser Herzschlag aus, hängt die Firmware – das sieht man "
           "ohne Serial und ohne Netzwerk. Eine Änderung des GPIO wirkt erst "
           "nach einem Neustart.</p></div>");

    s += F("<div class=\"c\"><h2>LED-Treiber</h2>");
    checkbox(s, "L_Charge spiegelt den WARP4", "cm", c.chargeMirror);
    checkbox(s, "Log_Scale_EN im LP5024", "ls", c.lp5024LogScale);
    s += F("<p style=\"font-size:.8rem;color:var(--muted);margin:.7rem 0 0\">"
           "Bei aktiver Spiegelung wirkt die Wahrnehmungskorrektur sonst "
           "zweimal – einmal durch die CIE-Rückrechnung, einmal im Chip.</p>"
           "<input type=\"submit\" value=\"Speichern\"></div></form>");
    return s;
}

static uint8_t clampArg(const String &v, int lo, int hi, uint8_t fallback) {
    if (!v.length()) return fallback;
    const long n = v.toInt();
    return (uint8_t)constrain((int)n, lo, hi);
}

static void handleDisplaySave() {
    WebServer &srv = WebUi::server();
    Config &c = Cfg::get();

    c.autoBrightness = srv.hasArg("ab");
    c.brightnessMin  = clampArg(srv.arg("bmin"), 0, 255, c.brightnessMin);
    c.brightnessMax  = clampArg(srv.arg("bmax"), 0, 255, c.brightnessMax);
    if (c.brightnessMax < c.brightnessMin) c.brightnessMax = c.brightnessMin;

    c.nightDim  = srv.hasArg("nd");
    c.nightFrom = clampArg(srv.arg("nf"), 0, 23, c.nightFrom);
    c.nightTo   = clampArg(srv.arg("nt"), 0, 23, c.nightTo);
    c.nightMax  = clampArg(srv.arg("nm"), 0, 255, c.nightMax);

    if (srv.arg("ntp").length()) snprintf(c.ntpServer, sizeof(c.ntpServer), "%s", srv.arg("ntp").c_str());
    if (srv.arg("tz").length())  snprintf(c.timezone,  sizeof(c.timezone),  "%s", srv.arg("tz").c_str());

    c.rfidPin       = clampArg(srv.arg("rp"), 0, 46, c.rfidPin);
    c.rfidActiveLow = srv.hasArg("ral");
    const long rb   = srv.arg("rb").toInt();
    if (rb >= 20 && rb <= 5000) c.rfidBlinkMs = (uint16_t)rb;
    c.rfidWhitePct  = clampArg(srv.arg("rw"), 5, 95, c.rfidWhitePct);

    c.wifiTxPowerDbm = clampArg(srv.arg("txp"), 0, 20, c.wifiTxPowerDbm);
    c.boardLed       = srv.hasArg("bl");
    c.boardLedPin    = clampArg(srv.arg("blp"), 0, 46, c.boardLedPin);
    c.boardLedInvert = srv.hasArg("bli");

    c.chargeMirror   = srv.hasArg("cm");
    c.lp5024LogScale = srv.hasArg("ls");

    const bool ok = Cfg::save();
    App::setAutoBrightness(c.autoBrightness);

    String s = WebUi::pageHead("Anzeige");
    s += F("<div class=\"c\"><h2>");
    s += ok ? F("Gespeichert") : F("Speichern fehlgeschlagen");
    s += F("</h2><p style=\"font-size:.85rem\">Eine Änderung des RFID-GPIO wirkt "
           "erst nach einem Neustart.</p></div><div class=\"c\">");
    s += WebUi::button("/display", "Zurück", true);
    s += WebUi::button("/", "Menü");
    s += F("</div>");
    s += WebUi::pageTail();
    srv.send(200, "text/html; charset=utf-8", s);
}

// ---------------------------------------------------------------------------
// Test
// ---------------------------------------------------------------------------
static String buildTest() {
    String s;

    if (App::jobRunning()) {
        s += F("<div class=\"c\"><h2>Läuft gerade</h2><p style=\"font-size:.85rem\">");
        s += App::runningJobLabel();
        s += F("</p><meta http-equiv=\"refresh\" content=\"3;url=/test\"></div>");
        return s;
    }

    if (!App::ledDriverOk()) {
        s += F("<div class=\"c\"><h2>Kein LED-Treiber</h2>"
               "<p style=\"font-size:.85rem\">Der LP5024 antwortet nicht. "
               "Tests sind nicht möglich.</p></div>");
        return s;
    }

    s += F("<div class=\"c\"><h2>LED-Tests</h2>"
           "<p style=\"font-size:.8rem;color:var(--muted);margin:0 0 .6rem\">"
           "Während ein Test läuft, reagiert die Oberfläche nicht — der "
           "ESP32-S2 hat nur einen Kern. Die Seite lädt sich danach selbst "
           "wieder.</p>");
    for (uint8_t i = 0; i < App::jobCount(); i++) {
        const App::JobInfo &j = App::jobAt(i);
        s += F("<a class=\"btn\" href=\"/test?id=");
        s += String((int)j.id);
        s += F("\">");
        s += j.label;
        s += F("</a>");
    }
    s += F("</div>");

    s += F("<div class=\"c\"><h2>Helligkeit</h2>");
    s += F("<a class=\"btn");
    s += App::autoBrightnessOn() ? F(" p") : F("");
    s += F("\" href=\"/test?auto=1\">Umgebungslicht-Kopplung an</a>");
    s += F("<a class=\"btn");
    s += App::autoBrightnessOn() ? F("") : F(" p");
    s += F("\" href=\"/test?auto=0\">feste Helligkeit</a>");
    char now[64];
    snprintf(now, sizeof(now),
             "<p style=\"font-size:.82rem;margin:.6rem 0 0\">aktuell %u / 255 bei %.1f lx</p>",
             App::brightness(), App::lastLux());
    s += now;
    s += F("</div>");

    s += F("<div class=\"c\"><h2>Ladezustandsspiegelung</h2>");
    s += F("<a class=\"btn");
    s += ChargeMirror::enabled() ? F(" p") : F("");
    s += F("\" href=\"/test?mirror=1\">L_Charge folgt dem WARP4</a>");
    s += F("<a class=\"btn");
    s += ChargeMirror::enabled() ? F("") : F(" p");
    s += F("\" href=\"/test?mirror=0\">abgeschaltet</a>");
    const LedGroups::Rgb cc = ChargeMirror::color();
    s += F("<p style=\"font-size:.82rem;margin:.6rem 0 0\">aktuell ");
    s += swatch(cc);
    s += F("</p></div>");

    s += F("<div class=\"c\"><h2>RFID-Eingang</h2><p style=\"font-size:.82rem;margin:0 0 .6rem\">"
           "Zustand: ");
    s += RfidInput::active() ? F("aktiv") : F("inaktiv");
    s += F("</p>");
    s += WebUi::button("/test?rfid=1", "Anzeige 10 s erzwingen");
    s += F("</div>");
    return s;
}

static void handleTest() {
    WebServer &srv = WebUi::server();

    if (srv.hasArg("rfid")) {
        RfidInput::forceActive(true, 10000);
        srv.sendHeader("Location", "/test", true);
        srv.send(302, "text/plain", "");
        return;
    }

    if (srv.hasArg("mirror")) {
        ChargeMirror::setEnabled(srv.arg("mirror") == "1");
        srv.sendHeader("Location", "/test", true);
        srv.send(302, "text/plain", "");
        return;
    }

    if (srv.hasArg("auto")) {
        App::setAutoBrightness(srv.arg("auto") == "1");
        srv.sendHeader("Location", "/test", true);
        srv.send(302, "text/plain", "");
        return;
    }

    if (srv.hasArg("id")) {
        const App::Job job = (App::Job)srv.arg("id").toInt();
        const App::JobInfo *info = App::jobById(job);
        if (info && App::request(job)) {
            String s = WebUi::pageHead("Test");
            s += F("<div class=\"c\"><h2>");
            s += info->label;
            s += F("</h2><p style=\"font-size:.85rem\">Läuft, etwa ");
            s += String((int)info->seconds);
            s += F(" Sekunden. Diese Seite lädt sich danach neu.</p>"
                   "<meta http-equiv=\"refresh\" content=\"");
            s += String((int)info->seconds + 2);
            s += F(";url=/test\"></div>");
            s += WebUi::pageTail();
            srv.send(200, "text/html; charset=utf-8", s);
            return;
        }
        srv.sendHeader("Location", "/test", true);
        srv.send(302, "text/plain", "");
        return;
    }

    String s = WebUi::pageHead("Test");
    s += buildTest();
    s += F("<div class=\"c\">");
    s += WebUi::button("/", "Zurück");
    s += F("</div>");
    s += WebUi::pageTail();
    srv.send(200, "text/html; charset=utf-8", s);
}

// ---------------------------------------------------------------------------
void begin() {
    WebUi::addPage("/status", "Status", buildStatus);
    WebUi::addPage("/mqtt",   "MQTT",   buildMqtt);
    WebUi::addPage("/display","Anzeige", buildDisplayCfg);
    WebUi::addMenuEntry("/test", "Test");

    WebUi::server().on("/test",     handleTest);
    WebUi::server().on("/mqttsave",    HTTP_POST, handleMqttSave);
    WebUi::server().on("/displaysave", HTTP_POST, handleDisplaySave);
}

} // namespace WebPages
