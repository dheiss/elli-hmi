# Konzept: HMI-Platine als Anzeigeeinheit für WARP4

Umbau einer Elli Pro Wallbox: die originale HMI-Platine (EVBox „ACWB HMI",
6906-2001-6100) bleibt im Gehäuse, dahinter kommt WARP4-Hardware von
Tinkerforge. Ein ESP32-S2 Mini auf der HMI-Platine übernimmt die Anzeige.

## 1. Rollen

| Beteiligter | Rolle |
|---|---|
| WARP4 | lädt, regelt, signalisiert seinen Zustand über die drei LED-PWM-Ausgänge am Front Connector |
| ESP32-S2 | spiegelt diese PWM auf L_Charge, nimmt MQTT für L_Car/L_Home, liest den RFID-GPIO, regelt die Gesamthelligkeit nach Umgebungslicht, bietet Web-UI |
| Energiemanager | setzt L_Car und L_Home über MQTT |
| HMI-Platine | LP5024 mit 8 RGB-Modulen, OPT3001-Lichtsensor, NFC-Antenne |

Der ESP32 ist bewusst **nur Anzeige**, er greift nicht in die Ladesteuerung
ein. Das hält die sicherheitsrelevante Funktion vollständig im WARP4.

## 2. LED-Gruppen

Bereits umgesetzt in `src/led_groups.*`:

| Gruppe | Module | Quelle |
|---|---|---|
| L_Charge | LED7 + LED0 | PWM-Eingänge vom Front Connector |
| L_Car | LED5 + LED1 | MQTT |
| L_Home | LED6 + LED2 | MQTT |
| L_RFID | LED3 + LED4 | GPIO-Eingang |

Farbe und Helligkeit sind getrennt: die Gruppen schreiben nur `OUTx_COLOR`,
die Umgebungslichtregelung nur `LEDx_BRIGHTNESS`. Beides sind im LP5024
eigene Registersätze, sie stören sich also nicht.

## 3. Pinbelegung

| GPIO | Funktion |
|---|---|
| 33 / 35 | I²C SDA / SCL (LP5024 auf 0x29, OPT3001 auf 0x44), 100 kHz |
| 1 / 2 / 3 | PWM-Eingänge rot / grün / blau vom Front Connector, je 10 kΩ nach 3V3 |
| 5 | RFID-Eingang (Vorschlag), mit Pulldown |
| 0 | BOOT-Taster, doppelt genutzt als Werksreset (lange gedrückt beim Start) |
| 15 | Onboard-LED, Statusanzeige während des Bootens |

## 4. L_Charge: Spiegelung der WARP4-Anzeige

Der naheliegende Weg ist auch der beste: **nicht das Blinkmuster dekodieren,
sondern den Tastgrad laufend mitschreiben.** Wenn der ESP32 alle 20 ms misst
und sofort auf L_Charge ausgibt, entstehen Blinken, Flackern und Atmen von
selbst — ohne dass die Firmware wissen muss, was sie gerade anzeigt. Das ist
robust gegen jede künftige Änderung der WARP4-Firmware.

Eine Feinheit: der WARP4 rechnet den RGB-Wert über eine **CIE1931-Tabelle**
in den Tastgrad um, die Zuordnung ist also nicht linear. Um die Originalfarbe
zu treffen, muss der ESP32 diese Kennlinie umkehren. Analytisch statt per
Tabelle:

```
Y  = duty                                  // 0..1
L* = (Y <= 0.008856) ? Y * 903.3 : 116 * cbrt(Y) - 16
rgb = L* / 100 * 255
```

Das ist die Standard-CIE-Helligkeitsfunktion, dieselbe, aus der die Tabelle im
WARP4-Quelltext erzeugt wurde. Geprüft: Index 1 → 28, Index 10 → 285,
Index 255 → 65535, deckt sich mit `led_cie1931[]`.

Ob der LP5024 die Farbe danach nochmals logarithmisch verbiegt, hängt an
`Log_Scale_EN`. Für die Farbmischung würde ich **linear** fahren
(`setLogScale(false)`) und die Wahrnehmungskorrektur allein über die
CIE-Rückrechnung machen — sonst wirkt zweimal derselbe Effekt.

## 5. MQTT-Schema (Vorschlag)

Basis-Topic konfigurierbar, Vorgabe `wallbox/hmi`.

**Eingänge, je Gruppe ein Topic** — sauberer als ein gemeinsames, weil der
Energiemanager dann unabhängig publizieren kann und Retained Messages pro
Gruppe funktionieren:

```
wallbox/hmi/car/set     {"r":0,"g":255,"b":0}
wallbox/hmi/home/set    {"r":255,"g":120,"b":0}
```

Sinnvolle Erweiterungen im selben JSON, alle optional:

```
{"r":0,"g":255,"b":0,"blink":500,"brightness":180,"ttl":300}
```

`blink` in Millisekunden (0 = dauerhaft), `brightness` überschreibt die
Automatik für diese Gruppe, `ttl` in Sekunden — danach fällt die Gruppe auf
eine definierte Ausfallfarbe zurück. Das `ttl` halte ich für wichtig: ohne das
zeigt die Wallbox nach einem Absturz des Energiemanagers tagelang einen
veralteten Zustand an.

**Ausgänge**, damit der Energiemanager den WARP4-Zustand mitbekommt, ohne ihn
selbst abzufragen:

```
wallbox/hmi/status      {"charge":{"r":..,"g":..,"b":..},"blinking":true,
                         "lux":312.5,"brightness":95,"rfid":false,
                         "rssi":-62,"uptime":48213,"ip":"..."}
wallbox/hmi/available   "online" / "offline"   (retained, Last Will)
```

Das ist der eigentliche Mehrwert des Umbaus: der ESP32 misst ohnehin die
Ladezustandsanzeige des WARP4 und kann sie als zweiten, unabhängigen
Statuskanal veröffentlichen.

## 6. Weboberfläche

Vorbild Tasmota: eine Seite, große Schaltflächen, kein Framework, alles im
Flash. Menüpunkte wie gewünscht:

- **Status** — Gruppenfarben als Farbfelder, Lux, geregelte Helligkeit, MQTT-
  Verbindung, Chip-ID, MAC, IP, RSSI, Laufzeit
- **MQTT** — Server, Port, Benutzer, Passwort, Basis-Topic, Client-ID
- **Test** — dieselben Routinen wie auf der seriellen Konsole
- **Konfiguration** — WLAN, Helligkeitskennlinie, GPIO-Zuordnung
- **Firmware-Update** — Datei-Upload, siehe unten

### Bibliotheken

Ich würde bewusst **minimal** bleiben, nach den Erfahrungen mit der Toolchain:

| Zweck | Wahl | Begründung |
|---|---|---|
| Webserver | `WebServer` (im Core enthalten) | keine Zusatzabhängigkeit; die Handler sind kurz genug |
| AP-Portal | `DNSServer` + `WiFi` (im Core) | statt WiFiManager, dadurch einheitliches Aussehen und keine Fremdbibliothek |
| MQTT | PubSubClient | klein, stabil, seit Jahren unverändert |
| JSON | ArduinoJson v7 | Standard |
| Speicher | `Preferences` (NVS, im Core) | kein Dateisystem nötig |

Damit hängt das Projekt an genau zwei externen Bibliotheken.

**Wichtig:** der ESP32-S2 ist ein **Einkerner**. Blockierende Web-Handler
halten die LED-Aktualisierung an. Alle Handler müssen daher kurz sein, und die
LED-Schleife läuft nicht-blockierend in `loop()`.

## 7. WLAN-Einrichtung

Übliches Vorgehen, selbst gebaut statt WiFiManager:

1. Beim Start Verbindung mit gespeicherten Zugangsdaten, 20 s Zeitlimit.
2. Scheitert das, öffnet der ESP32 einen Access Point `WARP-HMI-XXXXXX` mit
   Captive Portal (DNS-Wildcard auf die eigene IP).
3. Die Portalseite listet gefundene Netze mit Signalstärke und Verschlüsselung,
   Passworteingabe, Speichern, Neustart.
4. Während des AP-Betriebs zeigen die LEDs ein eindeutiges Muster.
5. Werksreset über den BOOT-Taster: beim Einschalten gedrückt halten.

Der Punkt 4 ist wichtiger, als er klingt: sobald die Platine im Gehäuse sitzt,
ist die LED-Anzeige die einzige Rückmeldung, die du ohne Werkzeug bekommst.

## 8. Weitere Vorschläge

Nach Nutzen sortiert.

**OTA-Update.** Das Wichtigste auf dieser Liste. Sobald die Platine hinter der
Frontblende sitzt, willst du nicht für jede Änderung das Gehäuse öffnen.
`Update.h` ist im Core enthalten, ein Datei-Upload über die Weboberfläche
reicht völlig.

**Statusmuster für Betriebszustände.** Definierte Anzeigen für: kein WLAN, kein
MQTT, AP-Modus aktiv, Firmware-Update läuft. Am besten auf L_Home, weil die
Gruppe im Normalbetrieb ohnehin vom Energiemanager kommt und bei dessen
Ausfall frei ist.

**Watchdog und Selbstheilung.** Reconnect-Logik mit ansteigenden Wartezeiten
für WLAN und MQTT, Task-Watchdog aktiv. Ein Ladepunkt läuft monatelang
durch, da zählt jeder vermiedene Handgriff.

**Home-Assistant-Discovery.** Wenn der Energiemanager oder das Haussystem
darauf hört, registrieren sich Lichtsensor, RFID-Eingang und der
Ladezustand automatisch als Entitäten. Kostet etwa 60 Zeilen.

**Nachtabsenkung mit Zeitbezug.** Die Lichtregelung macht das Meiste, aber ein
harter Deckel zwischen 22 und 6 Uhr verhindert, dass die Wallbox bei
eingeschalteter Außenbeleuchtung die halbe Nacht hell leuchtet. Zeit per NTP.

**mDNS.** `warp-hmi.local` statt IP-Adresse suchen.

**Der NFC-Bereich.** Die HMI-Platine hat eine NFC-Antenne, aber am I²C-Bus
hängt kein Leser — der saß offenbar an einem anderen Bus oder wurde nicht
bestückt. Wenn du RFID über den WARP4 machst, ist das egal. Falls du die
Antenne doch nutzen willst, wäre zu prüfen, wohin ihre beiden Leitungen
führen; ein Leser-IC ließe sich am selben I²C-Bus nachrüsten.

**Der zweite Sechspoler.** Weiterhin unidentifiziert, hängt nicht am I²C-Bus.
Vermutlich ein Spannungsregler oder ein Lastschalter für die LED-Versorgung.
Für den Umbau ohne Bedeutung, solange die 5 V stehen.

## 9. Offene Punkte

Dinge, bei denen ich eine Annahme getroffen habe:

Alle geklärt:

1. **RFID-GPIO**: GPIO5, 3,3 V als **Open Collector** — Low = ein, High = aus.
   Also interner Pull-up und invertierte Auswertung (`rfidActiveLow`).
2. **Blinkfrequenz L_RFID**: 4 Hz, also 125 ms je Farbe, weiß/blau.
3. **MQTT-Topics**: getrennt je Gruppe.
4. **Ausfallverhalten**: nach Ablauf von `ttl` oder bei MQTT-Verlust werden
   L_Car und L_Home dunkel geschaltet.
5. **Stromversorgung**: separates Hutschienennetzteil 5 V / 1 A im Gehäuse.
6. **Gemeinsame Masse**: vorhanden.

Offen bleibt nur: der Passwortschutz der Weboberfläche entfällt (eigenes
VLAN), die Gruppenzuordnung bleibt fest verdrahtet, der NFC-Bereich bleibt
vorerst unbeachtet.

## 10. Umsetzung in Stufen

Jede Stufe ist für sich lauffähig und testbar.

| Stufe | Inhalt |
|---|---|
| 1 | **erledigt** — Konfigurationsspeicher (NVS), WLAN mit AP-Portal, mDNS, OTA, Statusmuster |
| 2 | **erledigt** — Weboberfläche: Status, MQTT-Konfiguration, Test |
| 3 | **erledigt** — MQTT: Eingänge für L_Car / L_Home, Statusausgabe, Last Will |
| 4 | **erledigt** — L_Charge aus den PWM-Eingängen mit CIE-Rückrechnung |
| 5 | **erledigt** - L_RFID über GPIO, Nachtabsenkung mit NTP, Seite Anzeige |
| 6 | Watchdog **erledigt**; offen: Home-Assistant-Discovery |

Das aktuelle Testprogramm bleibt dabei erhalten: die seriellen Befehle sind
zur Fehlersuche zu nützlich, um sie wegzuwerfen. Sie wandern in ein eigenes
Modul und die Web-Testseite ruft dieselben Funktionen auf.
