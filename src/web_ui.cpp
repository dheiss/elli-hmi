#include "web_ui.h"
#include "config.h"
#include "net_wifi.h"
#include "version.h"
#include "watchdog.h"
#include "board_led.h"

#include <WiFi.h>
#include <WebServer.h>
#include <Update.h>

namespace WebUi {

static WebServer s_server(80);
static bool      s_updating = false;

struct ExtraPage {
    const char *path;
    const char *title;
    PageBuilder builder;
};
static ExtraPage s_pages[8];
static uint8_t   s_pageCount = 0;

bool updateInProgress() { return s_updating; }

// ---------------------------------------------------------------------------
// Seitengeruest
// ---------------------------------------------------------------------------
static const char kStyle[] PROGMEM =
    "<style>"
    ":root{--bg:#f6f7f9;--fg:#1b1e23;--card:#fff;--line:#d8dce2;"
    "--accent:#1fa3ec;--warn:#d43535;--muted:#6b7280}"
    "@media(prefers-color-scheme:dark){:root{--bg:#1b1e23;--fg:#e8eaed;"
    "--card:#252a31;--line:#39404a;--muted:#9aa3ad}}"
    "*{box-sizing:border-box}"
    "body{margin:0;padding:12px;background:var(--bg);color:var(--fg);"
    "font-family:-apple-system,Segoe UI,Roboto,Helvetica,Arial,sans-serif}"
    ".w{max-width:460px;margin:0 auto}"
    "h1{font-size:1.15rem;margin:.2rem 0 .1rem;text-align:center}"
    ".sub{text-align:center;color:var(--muted);font-size:.8rem;margin-bottom:14px}"
    ".c{background:var(--card);border:1px solid var(--line);border-radius:10px;"
    "padding:14px;margin-bottom:12px}"
    "h2{font-size:.95rem;margin:0 0 10px}"
    "a.btn,button,input[type=submit]{display:block;width:100%;padding:11px;"
    "margin:6px 0;border:1px solid var(--line);border-radius:8px;"
    "background:var(--card);color:var(--fg);font-size:.95rem;text-align:center;"
    "text-decoration:none;cursor:pointer}"
    "a.btn.p,button.p,input[type=submit]{background:var(--accent);"
    "border-color:var(--accent);color:#fff}"
    "a.btn.w2{background:var(--warn);border-color:var(--warn);color:#fff}"
    "label{display:block;font-size:.8rem;color:var(--muted);margin:10px 0 3px}"
    "input[type=text],input[type=password],input[type=number],input[type=file]"
    "{width:100%;padding:9px;border:1px solid var(--line);border-radius:8px;"
    "background:var(--bg);color:var(--fg);font-size:.95rem}"
    "table{width:100%;border-collapse:collapse;font-size:.85rem}"
    "td{padding:5px 2px;border-bottom:1px solid var(--line)}"
    "td:first-child{color:var(--muted);width:42%}"
    ".ap{display:flex;justify-content:space-between;padding:9px 2px;"
    "border-bottom:1px solid var(--line);cursor:pointer}"
    ".ap:hover{color:var(--accent)}"
    ".m{color:var(--muted);font-size:.75rem;text-align:center;margin-top:14px}"
    "</style>";

String pageHead(const char *title) {
    String s;
    s.reserve(2200);
    s += F("<!doctype html><html lang=\"de\"><head><meta charset=\"utf-8\">"
           "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
           "<title>");
    s += Cfg::hostname();
    s += F("</title>");
    s += FPSTR(kStyle);
    s += F("</head><body><div class=\"w\"><h1>");
    s += title;
    s += F("</h1><div class=\"sub\">");
    s += Cfg::hostname();
    s += F("</div>");
    return s;
}

String pageTail() {
    String s;
    // Die Firmware-Kennung steht auf jeder Seite, nicht nur im Status. So
    // sieht man direkt nach einem OTA-Update auf der Update-Seite selbst,
    // ob der neue Stand uebernommen wurde.
    s += F("<div class=\"m\">");
    s += Version::shortLine();
    s += F(" &middot; ");
    s += Net::stateText();
    if (Net::isConnected() || Net::isPortal()) {
        s += F(" &middot; ");
        s += Net::ip().toString();
    }
    s += F("</div></div></body></html>");
    return s;
}

String button(const char *href, const char *label, bool primary) {
    String s = F("<a class=\"btn");
    if (primary) s += F(" p");
    s += F("\" href=\"");
    s += href;
    s += F("\">");
    s += label;
    s += F("</a>");
    return s;
}

static void sendPage(const String &body) { s_server.send(200, "text/html; charset=utf-8", body); }

static void row(String &s, const char *k, const String &v) {
    s += F("<tr><td>"); s += k; s += F("</td><td>"); s += v; s += F("</td></tr>");
}

// ---------------------------------------------------------------------------
// Startseite
// ---------------------------------------------------------------------------
static void handleRoot() {
    String s = pageHead("Menü");

    if (Net::isPortal()) {
        s += F("<div class=\"c\"><h2>Noch nicht im WLAN</h2>"
               "<p style=\"font-size:.85rem;margin:.2rem 0 .8rem\">"
               "Dieses Gerät hat noch keine WLAN-Verbindung. Wähle dein Netz aus "
               "und gib das Passwort ein.</p>");
        s += button("/wifi", "WLAN einrichten", true);
        s += F("</div>");
    }

    s += F("<div class=\"c\">");
    for (uint8_t i = 0; i < s_pageCount; i++)
        s += button(s_pages[i].path, s_pages[i].title);
    s += button("/wifi", "WLAN");
    s += button("/info", "Geräteinfo");
    s += F("</div><div class=\"c\">");
    s += button("/update", "Firmware-Update");
    s += button("/restart", "Neustart");
    s += F("<a class=\"btn w2\" href=\"/reset\">Werksreset</a></div>");

    s += pageTail();
    sendPage(s);
}

// ---------------------------------------------------------------------------
// WLAN
// ---------------------------------------------------------------------------
static void handleWifi() {
    const int n = Net::scanResultCount();
    if (n < 0) {
        // Suche laeuft noch: Seite kommt sofort und laedt sich gleich neu
        String s = pageHead("WLAN");
        s += F("<div class=\"c\"><h2>Suche läuft …</h2>"
               "<meta http-equiv=\"refresh\" content=\"2;url=/wifi\">"
               "<p style=\"font-size:.85rem\">Die Seite lädt sich gleich neu.</p></div>");
        s += pageTail();
        sendPage(s);
        return;
    }
    if (n == 0) Net::startScan();

    String s = pageHead("WLAN");
    s += F("<div class=\"c\"><h2>Gefundene Netze</h2>");
    if (n == 0) {
        s += F("<p style=\"font-size:.85rem\">Noch nichts gefunden. "
               "<a href=\"/wifi\">Erneut suchen</a></p>");
    } else {
        Net::ScanEntry e;
        for (int i = 0; i < n && i < 20; i++) {
            if (!Net::scanResult(i, e)) continue;
            s += F("<div class=\"ap\" onclick=\"document.getElementById('s').value='");
            s += e.ssid;
            s += F("';document.getElementById('p').focus()\"><span>");
            s += e.ssid;
            s += e.open ? F(" &middot; offen") : F("");
            s += F("</span><span>");
            s += String((int)e.rssi);
            s += F(" dBm</span></div>");
        }
    }
    s += F("</div>");

    s += F("<form method=\"POST\" action=\"/wifisave\"><div class=\"c\"><h2>Zugangsdaten</h2>"
           "<label>Netzwerkname</label>"
           "<input type=\"text\" id=\"s\" name=\"s\" maxlength=\"32\" value=\"");
    s += Cfg::get().wifiSsid;
    s += F("\"><label>Passwort</label>"
           "<input type=\"password\" id=\"p\" name=\"p\" maxlength=\"63\">"
           "<label>Hostname (leer = automatisch)</label>"
           "<input type=\"text\" name=\"h\" maxlength=\"32\" value=\"");
    s += Cfg::get().hostname;
    s += F("\"><input type=\"submit\" value=\"Speichern und verbinden\"></div></form>");
    s += F("<div class=\"c\">");
    s += button("/wifi", "Erneut suchen");
    s += button("/", "Zurück");
    s += F("</div>");

    s += pageTail();
    sendPage(s);
    Net::startScan();          // fuer den naechsten Aufruf schon mal loslegen
}

static void handleWifiSave() {
    const String ssid = s_server.arg("s");
    const String pass = s_server.arg("p");
    const String host = s_server.arg("h");

    Config &c = Cfg::get();
    snprintf(c.hostname, sizeof(c.hostname), "%s", host.c_str());

    String s = pageHead("WLAN");
    if (ssid.length() == 0) {
        s += F("<div class=\"c\"><h2>Kein Netzwerkname</h2>"
               "<p style=\"font-size:.85rem\">Bitte ein Netz auswählen.</p></div>");
        s += button("/wifi", "Zurück", true);
    } else {
        s += F("<div class=\"c\"><h2>Gespeichert</h2>"
               "<p style=\"font-size:.85rem\">Verbindung mit <b>");
        s += ssid;
        s += F("</b> wird aufgebaut. Wenn das klappt, ist das Gerät danach unter "
               "<b>http://");
        s += Cfg::hostname();
        s += F(".local/</b> erreichbar und dieser Access Point verschwindet.</p></div>");
        s += button("/info", "Status ansehen");
    }
    s += pageTail();
    sendPage(s);

    if (ssid.length()) Net::applyCredentials(ssid.c_str(), pass.c_str());
}

// ---------------------------------------------------------------------------
// Geraeteinfo
// ---------------------------------------------------------------------------
static void handleInfo() {
    String s = pageHead("Geräteinfo");
    s += F("<div class=\"c\"><h2>Netzwerk</h2><table>");
    row(s, "Zustand",  Net::stateText());
    row(s, "Netz",     Net::ssid());
    row(s, "IP",       Net::ip().toString());
    if (Net::isConnected()) row(s, "Signal", String((int)Net::rssi()) + " dBm");
    row(s, "MAC",      Net::mac());
    row(s, "Hostname", String(Cfg::hostname()) + ".local");
    s += F("</table></div>");

    s += F("<div class=\"c\"><h2>Gerät</h2><table>");
    row(s, "Chip",       String(ESP.getChipModel()) + " Rev " + String(ESP.getChipRevision()));
    row(s, "Kennung",    Cfg::chipSuffix());
    row(s, "Flash",      String(ESP.getFlashChipSize() / 1024 / 1024) + " MB");
    row(s, "Freier RAM", String(ESP.getFreeHeap() / 1024) + " kB");
    row(s, "Laufzeit",   String(Net::uptimeSeconds()) + " s");
    row(s, "Konfig",     Cfg::wasLoadedFromNvs() ? "aus NVS" : "Vorgabewerte");
    s += F("</table></div><div class=\"c\">");
    s += button("/", "Zurück");
    s += F("</div>");

    s += pageTail();
    sendPage(s);
}

// ---------------------------------------------------------------------------
// Neustart und Werksreset
// ---------------------------------------------------------------------------
static void handleRestart() {
    if (s_server.hasArg("ok")) {
        String s = pageHead("Neustart");
        s += F("<div class=\"c\"><h2>Startet neu …</h2>"
               "<meta http-equiv=\"refresh\" content=\"8;url=/\"></div>");
        s += pageTail();
        sendPage(s);
        delay(400);
        ESP.restart();
        return;
    }
    String s = pageHead("Neustart");
    s += F("<div class=\"c\"><h2>Wirklich neu starten?</h2></div><div class=\"c\">");
    s += button("/restart?ok=1", "Ja, neu starten", true);
    s += button("/", "Abbrechen");
    s += F("</div>");
    s += pageTail();
    sendPage(s);
}

static void handleReset() {
    if (s_server.hasArg("ok")) {
        String s = pageHead("Werksreset");
        s += F("<div class=\"c\"><h2>Zurückgesetzt</h2>"
               "<p style=\"font-size:.85rem\">Das Gerät startet neu und öffnet "
               "wieder seinen Access Point.</p></div>");
        s += pageTail();
        sendPage(s);
        delay(400);
        Cfg::factoryReset();
        delay(200);
        ESP.restart();
        return;
    }
    String s = pageHead("Werksreset");
    s += F("<div class=\"c\"><h2>Alles zurücksetzen?</h2>"
           "<p style=\"font-size:.85rem\">WLAN-Zugangsdaten, MQTT-Einstellungen "
           "und Anzeigeparameter gehen verloren.</p></div><div class=\"c\">"
           "<a class=\"btn w2\" href=\"/reset?ok=1\">Ja, zurücksetzen</a>");
    s += button("/", "Abbrechen");
    s += F("</div>");
    s += pageTail();
    sendPage(s);
}

// ---------------------------------------------------------------------------
// Firmware-Update
// ---------------------------------------------------------------------------
static void handleUpdatePage() {
    String s = pageHead("Firmware-Update");

    // Der laufende Stand steht VOR dem Formular. Nach dem Update laedt die
    // Seite neu, und wenn hier dieselbe Kennung steht wie vorher, wurde der
    // Upload nicht uebernommen -- sonst faellt das erst auf, wenn eine
    // erwartete Funktion fehlt.
    s += F("<div class=\"c\"><h2>Laufender Stand</h2>"
           "<p style=\"font-size:.9rem;margin:0\">");
    s += Version::line();
    s += F("</p><p style=\"font-size:.8rem;color:var(--muted);margin:.5rem 0 0\">"
           "Nach dem Update muss hier eine andere Kennung stehen.</p></div>");

    s += F("<form method=\"POST\" action=\"/update\" enctype=\"multipart/form-data\">"
           "<div class=\"c\"><h2>Datei auswählen</h2>"
           "<p style=\"font-size:.85rem\">Die Datei <b>firmware.bin</b> aus dem "
           "Ordner <code>.pio/build/</code> oder aus dem CI-Artefakt.</p>"
           "<input type=\"file\" name=\"f\" accept=\".bin\">"
           "<input type=\"submit\" value=\"Hochladen\"></div></form><div class=\"c\">");
    s += button("/", "Zurück");
    s += F("</div>");
    s += pageTail();
    sendPage(s);
}

static void handleUpdateDone() {
    const bool failed = Update.hasError();
    String s = pageHead("Firmware-Update");
    s += F("<div class=\"c\"><h2>");
    s += failed ? F("Fehlgeschlagen") : F("Erfolgreich");
    s += F("</h2><p style=\"font-size:.85rem\">");
    s += failed ? F("Die Datei wurde nicht übernommen. Das Gerät läuft mit der "
                    "bisherigen Firmware weiter.")
                : F("Das Gerät startet jetzt mit der neuen Firmware neu.");
    s += F("</p></div>");
    if (!failed) s += F("<meta http-equiv=\"refresh\" content=\"12;url=/\">");
    s += pageTail();

    s_server.sendHeader("Connection", "close");
    sendPage(s);
    s_updating = false;

    if (!failed) { delay(500); ESP.restart(); }
}

static void handleUpdateUpload() {
    HTTPUpload &up = s_server.upload();

    if (up.status == UPLOAD_FILE_START) {
        s_updating = true;
        Watchdog::feed();
        BoardLed::set(StatusLed::State::Updating);
        Serial.printf("[ota] Update gestartet: %s\n", up.filename.c_str());
        if (!Update.begin(UPDATE_SIZE_UNKNOWN)) Update.printError(Serial);
    } else if (up.status == UPLOAD_FILE_WRITE) {
        // Der gesamte Upload laeuft in EINEM handleClient()-Aufruf, loop()
        // kommt dabei nie dran. Ohne dieses feed() schlaegt der Watchdog nach
        // 30 s zu und startet das Geraet mitten im Flash-Schreiben neu --
        // woraufhin es in einer Neustartschleife haengt, weil die
        // Zielpartition halb beschrieben ist.
        Watchdog::feed();

        // Sichtbares Lebenszeichen: die Onboard-LED flackert im Takt der
        // Datenbloecke. Waehrend des Uploads laeuft sonst keine Animation.
        BoardLed::uploadFlicker();

        if (Update.write(up.buf, up.currentSize) != up.currentSize) Update.printError(Serial);
    } else if (up.status == UPLOAD_FILE_END) {
        Watchdog::feed();
        if (Update.end(true)) Serial.printf("[ota] fertig, %u Byte\n", (unsigned)up.totalSize);
        else                  Update.printError(Serial);
    } else if (up.status == UPLOAD_FILE_ABORTED) {
        Update.abort();
        s_updating = false;
        Serial.println(F("[ota] abgebrochen"));
    }
}

// ---------------------------------------------------------------------------
// Captive Portal: unbekannte Adressen auf die Startseite umbiegen
// ---------------------------------------------------------------------------
static void handleNotFound() {
    if (Net::isPortal()) {
        s_server.sendHeader("Location", String("http://") + Net::ip().toString() + "/", true);
        s_server.send(302, "text/plain", "");
        return;
    }
    s_server.send(404, "text/plain", "nicht gefunden");
}

static void handleExtra(uint8_t index) {
    if (!s_pages[index].builder) { handleNotFound(); return; }
    String s = pageHead(s_pages[index].title);
    s += s_pages[index].builder();
    s += F("<div class=\"c\">");
    s += button("/", "Zurück");
    s += F("</div>");
    s += pageTail();
    sendPage(s);
}

// ---------------------------------------------------------------------------
WebServer &server() { return s_server; }

void addMenuEntry(const char *path, const char *menuTitle) {
    if (s_pageCount >= (sizeof(s_pages) / sizeof(s_pages[0]))) return;
    s_pages[s_pageCount++] = { path, menuTitle, nullptr };
}

void addPage(const char *path, const char *menuTitle, PageBuilder builder) {
    if (s_pageCount >= (sizeof(s_pages) / sizeof(s_pages[0]))) return;
    const uint8_t i = s_pageCount++;
    s_pages[i] = { path, menuTitle, builder };
    s_server.on(path, [i]() { handleExtra(i); });
}

void begin() {
    s_server.on("/",         handleRoot);
    s_server.on("/wifi",     handleWifi);
    s_server.on("/wifisave", HTTP_POST, handleWifiSave);
    s_server.on("/info",     handleInfo);
    s_server.on("/restart",  handleRestart);
    s_server.on("/reset",    handleReset);
    s_server.on("/update",   HTTP_GET,  handleUpdatePage);
    s_server.on("/update",   HTTP_POST, handleUpdateDone, handleUpdateUpload);

    // Von Betriebssystemen fuer die Portalerkennung abgefragte Adressen
    s_server.on("/generate_204",     handleNotFound);
    s_server.on("/hotspot-detect.html", handleNotFound);
    s_server.onNotFound(handleNotFound);

    s_server.begin();
    Serial.println(F("[web] Webserver auf Port 80 gestartet"));
}

void loop() { s_server.handleClient(); }

} // namespace WebUi
