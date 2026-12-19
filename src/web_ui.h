// ---------------------------------------------------------------------------
// web_ui.h -- Weboberflaeche
//
// Stufe 1: Startseite, WLAN-Konfiguration mit Netzsuche, Geraeteinfo,
//          Firmware-Update, Neustart, Werksreset.
// Spaetere Stufen haengen weitere Seiten in denselben Server.
//
// Bewusst ohne Fremdbibliothek: WebServer, DNSServer und Update stecken alle
// im Arduino-Core. Der ESP32-S2 hat nur einen Kern, deshalb muessen alle
// Handler kurz bleiben -- solange ein Handler laeuft, steht die LED-Schleife.
// ---------------------------------------------------------------------------
#pragma once

#include <Arduino.h>

class WebServer;

namespace WebUi {

void begin();
void loop();

// Seiten anderer Module anmelden (Stufe 2 und folgende)
// Der Rueckgabewert von page() ist das fertige HTML-Fragment fuer den Inhalt.
using PageBuilder = String (*)();
void addPage(const char *path, const char *menuTitle, PageBuilder builder);

// Fuer Module, die eigene Routen brauchen (Formulare, Aktionen).
// Muss vor begin() aufgerufen werden.
class WebServer &server();

// Menueeintrag ohne eigene Seitenerzeugung (die Route registriert das Modul selbst)
void addMenuEntry(const char *path, const char *menuTitle);

// Bausteine fuer Seiten anderer Module
String pageHead(const char *title);
String pageTail();
String button(const char *href, const char *label, bool primary = false);

bool   updateInProgress();

} // namespace WebUi
