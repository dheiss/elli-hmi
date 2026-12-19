# elli-hmi

Firmware für einen ESP32-S2, der die **originale LED-Anzeige einer Elli Pro
Wallbox** weiterbetreibt, nachdem die Ladeelektronik durch eine **WARP4 von
Tinkerforge** ersetzt wurde.

Die Anzeige spiegelt den Ladezustand des WARP4 unverändert, stellt die übrigen
LEDs über MQTT dem Haussystem zur Verfügung und regelt ihre Helligkeit nach dem
Umgebungslicht. Konfiguriert wird alles über eine Weboberfläche; Updates laufen
über WLAN.

---

## Motivation

Die Elli Pro (baugleich mit der EVBox Elvi) hat ein gutes Gehäuse und eine
schöne Frontblende: hinter einer milchigen Scheibe sitzt eine HMI-Platine mit
acht RGB-LEDs, einem Umgebungslichtsensor und einer NFC-Antenne. Die
Ladeelektronik dahinter wollte ich gegen eine WARP4 tauschen — offene Firmware,
lokale API, kein Herstellerkonto.

Der WARP4 bringt seine eigene Status-LED mit, die im Elli-Gehäuse aber niemand
sieht. Ohne Ersatz wäre die Frontblende nach dem Umbau tot gewesen.

Dieses Projekt löst das: ein ESP32-S2 Mini sitzt auf der HMI-Platine, greift die
drei LED-PWM-Ausgänge der WARP4 ab und gibt sie auf den originalen LEDs aus. Da
die Ladeanzeige nur zwei der acht LED-Module braucht, bleiben sechs übrig: zwei
zeigen die RFID-Rückmeldung der WARP4, die restlichen vier hängen als zwei frei
belegbare Gruppen am Haussystem — was sie anzeigen, entscheidet der
Energiemanager.

**Der ESP32 greift nicht in die Ladesteuerung ein.** Er ist reine Anzeige; alles
Sicherheitsrelevante bleibt in der WARP4.

## Der Umbau

| | |
|---|---|
| <img src="doc/wallbox-vorher-evbox-platine.jpeg" width="330"> | **Vorher.** Die originale EVBox-Platine im Gehäuse, Verkabelung bereits entfernt. Links oben der sechspolige Steckverbinder zur HMI-Platine, der später den ESP32 versorgt. |
| <img src="doc/gehaeuse-leer-mit-hutschiene.jpeg" width="330"> | **Leeres Gehäuse.** Die originale Hutschiene war zu kurz — ersetzt durch eine längere, damit Stromzähler und Schütze Platz finden. |
| <img src="doc/wallbox-nachher-warp4.jpeg" width="330"> | **Nachher.** WARP4 auf einer gedruckten Rückplatte, darunter ein Eastron SDM72D-M, zwei Schütze und der Stromwandler. |

Die Frontblende mit der HMI-Platine bleibt dabei unverändert — sie ist der
sichtbare Teil, der den Umbau überhaupt erst lohnend macht.

## Anforderungen

| # | Anforderung | Umsetzung |
|---|---|---|
| 1 | Die WARP4-Statusanzeige unverändert übernehmen, auch künftige Firmware-Änderungen | Tastgrad der drei PWM-Ausgänge wird gespiegelt, das Blinkmuster **nicht** dekodiert |
| 2 | Freie LEDs dem Haussystem öffnen | zwei Gruppen über MQTT, JSON mit Farbe, Blinken, Helligkeit und Gültigkeitsdauer |
| 3 | Helligkeit dem Umgebungslicht anpassen | OPT3001 auf der Platine, logarithmische Kennlinie, zusätzlich Nachtabsenkung per NTP |
| 4 | RFID-Rückmeldung der WARP4 anzeigen | GPIO-Eingang, weiß/blau blinkend |
| 5 | Keine Gehäuseöffnung im Betrieb | Weboberfläche, WLAN-Einrichtung per Access Point, Firmware-Update über WLAN |
| 6 | Kein Eingriff in die Ladesteuerung | nur lesende Abgriffe, galvanisch nichts verändert |
| 7 | Läuft monatelang unbeaufsichtigt | Watchdog, Selbstheilung von WLAN, MQTT und I²C-Bus, Startprotokoll im Flash |

## Wie es funktioniert

```
   WARP4 (Tinkerforge)                 HMI-Platine (Elli / EVBox)
  ┌────────────────────┐              ┌──────────────────────────────┐
  │  Front Connector   │              │  LP5024  ──  8× RGB-Modul    │
  │  P108              │              │  (I²C 0x29)                  │
  │   LED R/G/B  ──────┼──PWM────┐    │  OPT3001 (I²C 0x44)          │
  │   RFID       ──────┼──GPIO─┐ │    └──────────┬───────────────────┘
  └────────────────────┘       │ │               │ I²C
                               │ │               │
                          ┌────┴─┴───────────────┴───┐
                          │   ESP32-S2 Mini          │
                          │   diese Firmware         │
                          └────────────┬─────────────┘
                                       │ WLAN
                           ┌───────────┴───────────┐
                           │  MQTT-Broker / Web-UI │
                           └───────────────────────┘
```

Die acht RGB-Module sind paarweise zu vier Anzeigen zusammengefasst — ein Paar
sitzt jeweils links und rechts, sodass jede Anzeige symmetrisch leuchtet:

| Gruppe | Module | Quelle |
|---|---|---|
| `L_Charge` | LED7 + LED0 | PWM-Eingänge vom WARP4 |
| `L_Car` | LED5 + LED1 | MQTT |
| `L_Home` | LED6 + LED2 | MQTT, zusätzlich Betriebszustände |
| `L_RFID` | LED3 + LED4 | GPIO-Eingang vom WARP4 |

Farbe und Helligkeit sind im LP5024 getrennte Registersätze. Die Gruppen
schreiben nur die Farbe, die Umgebungslichtregelung nur die Helligkeit — beide
stören sich nicht.

### Module der Firmware

| Datei | Aufgabe |
|---|---|
| `lib/LP5024/` | Treiber für den LED-Controller, eigenständig nutzbar |
| `lib/OPT3001/` | Treiber für den Lichtsensor |
| `src/led_groups.*` | die vier Gruppen; der Rest der Firmware kennt keine Einzelmodule |
| `src/charge_mirror.*` | misst die PWM-Eingänge und spiegelt sie auf `L_Charge` |
| `src/display.*` | MQTT-gesteuerte Gruppen, Blinken, Gültigkeitsdauer |
| `src/rfid_input.*` | entprellter GPIO-Eingang, weiß/blau-Wechsel |
| `src/auto_brightness.*` | Lux → Helligkeit, mit Totband und Nachlauf |
| `src/timekeeper.*` | NTP und Nachtfenster |
| `src/net_wifi.*` | WLAN, Access Point mit Captive Portal, mDNS |
| `src/web_ui.*`, `src/web_pages.cpp` | Weboberfläche und Firmware-Update |
| `src/mqtt_client.*` | Broker-Anbindung, Last Will, Statusmeldung |
| `src/status_led.*`, `src/board_led.*` | Betriebszustände auf `L_Home` und auf der Onboard-LED |
| `src/watchdog.*` | Task-Watchdog und Startprotokoll im NVS |
| `src/main.cpp` | serielles Testmenü, Selbstheilung, Sanftanlauf |

## Hardware

### Was auf der HMI-Platine sitzt

Die Platine trägt die Bezeichnung **EVBox „ACWB HMI", 6906-2001-6100** — im
Siebdruck unten rechts zu lesen.

<img src="doc/hmi-platine-lp5024-opt3001.jpeg" width="420">

Gut zu erkennen: die LED-Module auf ihren weißen Reflektorflächen, der LP5024
in der Bildmitte, links die großflächige Spule der NFC-Antenne und darunter das
kleine sechspolige Gehäuse des OPT3001.

| Baustein | Adresse | Funktion |
|---|---|---|
| LP5024 (oder registerkompatibler Nachbau) | I²C `0x29` | 24 Konstantstromkanäle = 8 RGB-Module |
| OPT3001 | I²C `0x44` | Umgebungslichtsensor, hinter der transparenten Gehäuseaussparung |
| NFC-Antenne | — | kein Leser am I²C-Bus, bleibt ungenutzt |

Die originale Steckverbindung zur Elli-Elektronik wird nicht weiterverwendet;
der ESP32-S2 Mini wird direkt mit der Platine verdrahtet.

### Verdrahtung

#### Der originale HMI-Steckverbinder

Die Platine ist über einen sechspoligen Stecker angebunden, der im Original zur
EVBox-Elektronik führte. Belegung von oben nach unten, mit den Aderfarben des
Originalkabels:

<img src="doc/hmi-stecker-pinout-notiz.jpeg" width="260" align="right">

| Pin | Signal | Ader |
|---|---|---|
| 1 | GND | weiß |
| 2 | SCL | schwarz |
| 3 | Vcc | weiß |
| 4 | Vcc | braun |
| 5 | SDA | weiß |
| 6 | GND | rot |

Die Belegung ist besser durchdacht, als sie aussieht: das Kabel besteht aus drei
verdrillten Paaren, jeweils weiß plus Farbe. **Jede Signalader liegt damit im
Paar mit einer Masseader** — SCL mit GND, SDA mit GND — und Vcc bekommt zwei
Adern für den Strom der acht RGB-Module. Wer den Stecker weiterverwendet, erbt
diese Störfestigkeit; wer neu verdrahtet, sollte sie nachbauen.

<br clear="right">

> **Vor dem Weiterverwenden die Spannung an Vcc messen.** Welchen Pegel die
> EVBox-Elektronik dort auflegte, ist hier nicht dokumentiert. Der S2 Mini hat
> getrennte Pins für 5 V und 3V3; 5 V auf den 3V3-Pin zerstört ihn.

#### I²C zur HMI-Platine

Der Bus läuft mit **100 kHz**, nicht mit 400 kHz: darüber antwortet der OPT3001
auf dieser Platine nicht zuverlässig.

| S2 Mini | HMI-Platine |
|---|---|
| GPIO33 | SDA, 4,7 kΩ Pull-up nach 3V3 |
| GPIO35 | SCL, 4,7 kΩ Pull-up nach 3V3 |
| 3V3 | VCC |
| GND | GND |

#### PWM-Abgriff am WARP4

Stecker P108 der EVSE-v4-Platine, ohne angeschlossene LEDs:

| P108 | Funktion | S2 Mini |
|---|---|---|
| 1 | 5 V der Platine | **nicht anschließen** |
| 2 | Kathode rot | GPIO1, dazu 10 kΩ nach **3V3 des ESP32** |
| 3 | Kathode grün | GPIO2, dazu 10 kΩ nach 3V3 |
| 4 | Kathode blau | GPIO3, dazu 10 kΩ nach 3V3 |
| 5 | Taster-Eingang | nicht anschließen |
| 6 | GND | GND |

Ohne LED ist der Knoten offen, sobald der MOSFET sperrt — der Pull-up gibt ihm
den High-Pegel. **Das Signal ist dadurch invertiert: LED an = LOW.** Die
Firmware rechnet das um; alle angezeigten Tastgrade beziehen sich auf die LED.

#### RFID-Rückmeldung

WARP4-Ausgang auf GPIO5. Der Ausgang ist ein Open
Collector auf 3,3 V, zieht also nur nach Masse (Low = aktiv). Ein zusätzlicher
10-kΩ-Pull-up nach 3V3 ist sinnvoll — die internen des ESP32 sind mit rund
45 kΩ für eine Leitung im Gehäuse recht weich.

#### Stromversorgung

Ein separates 5-V-Hutschienennetzteil im Gehäuse, nicht die
5 V der WARP4-Platine. Masse mit der WARP4 verbinden, am besten sternförmig auf
den Massepunkt des Netzteils statt in Reihe durchgeschleift.

> **Sicherheit:** In der Wallbox liegt Netzspannung an. Jede Verdrahtung nur im
> spannungsfrei geschalteten Zustand. Für Messungen unter Spannung den ESP32 aus
> einer Powerbank versorgen, nicht aus einem Laptop. Der Umbau einer Wallbox
> berührt Elektroinstallation und Gewährleistung — das muss jeder für sich
> verantworten.

## Firmware bauen und aufspielen

Gebaut wird mit **PlatformIO in der pioarduino-Variante** (Arduino-Core 3.x für
den ESP32-S2). Warum nicht der klassische Core: siehe
[HINTERGRUND.md](HINTERGRUND.md#toolchain).

```bash
pio run                 # bauen
pio run -t upload       # über USB aufspielen
pio device monitor -b 115200
```

Meldet sich das Board nach dem Flashen nicht: BOOT (GPIO0) gedrückt halten, kurz
RST drücken, loslassen — dann ist der ROM-Bootloader aktiv.

**Ohne lokale Toolchain geht es auch.** Jeder Push baut in GitHub Actions; unter
*Actions* liegt bei jedem grünen Lauf ein Artefakt `firmware-<sha>` mit
`firmware.bin`. Die lässt sich direkt über *Firmware-Update* in der
Weboberfläche einspielen.

## Erster Start

Ohne hinterlegte Zugangsdaten öffnet der ESP32 einen offenen Access Point
**`WARP-HMI-XXXXXX`** (XXXXXX = die letzten drei MAC-Bytes). Verbinden, das
Captive Portal öffnet sich von selbst, sonst `http://192.168.4.1/` aufrufen.
Netz auswählen, Passwort eingeben, speichern.

Danach ist das Gerät unter **`http://warp-hmi-xxxxxx.local/`** erreichbar und
meldet sich beim DHCP-Server unter demselben Namen. Die MAC-Kennung im Namen
sorgt dafür, dass mehrere Geräte im selben Netz nicht kollidieren; ein eigener
Name lässt sich in der WLAN-Seite setzen.

**Werksreset**: über die Weboberfläche, oder den BOOT-Taster beim Einschalten
drei Sekunden gedrückt halten **und dann loslassen**.

## Konfiguration

Fünf Seiten in der Weboberfläche:

| Seite | Inhalt |
|---|---|
| **Status** | Gruppenfarben, Lux, geregelte Helligkeit, PWM-Tastgrade, WLAN und MQTT, Laufzeit, Startprotokoll |
| **WLAN** | Netz, Passwort, Hostname, Sendeleistung |
| **MQTT** | Server, Port, Benutzer, Passwort, Basis-Topic, Vorgabe-Gültigkeitsdauer |
| **Anzeige** | Helligkeitsgrenzen, Nachtabsenkung, NTP und Zeitzone, RFID-GPIO und Blinkverhältnis, Spiegelung, Onboard-LED |
| **Test** | dieselben Routinen wie die serielle Konsole |

Die Zugangsdaten liegen im NVS des Geräts, **nicht im Quellcode** — das sollte
so bleiben, auch nicht vorübergehend zum Ausprobieren.

Pinbelegung und I²C-Adresse stehen in der `platformio.ini`:

```ini
-DLP_SDA_PIN=33
-DLP_SCL_PIN=35
-DLP_I2C_HZ=100000
-DLP_I2C_ADDR=0x29
-DPWM_PIN_R=1
-DPWM_PIN_G=2
-DPWM_PIN_B=3
```

## MQTT-Schnittstelle

Basis-Topic konfigurierbar, im Folgenden `<Basis>`.

**Eingänge**, je Gruppe ein eigenes Topic:

```
<Basis>/car/set     {"r":0,"g":255,"b":0}
<Basis>/home/set    {"r":255,"g":120,"b":0,"blink":500,"brightness":180,"ttl":300}
<Basis>/car/set     {"r":0,"g":0,"b":255,"fade":2000}
```

| Feld | Bedeutung |
|---|---|
| `r`,`g`,`b` | Farbe, 0…255 |
| `blink` | Halbperiode in Millisekunden, 0 oder fehlend = Dauerlicht |
| `fade` | Dauer eines vollen Auf- und Abblendzyklus in Millisekunden, mindestens 200; hat Vorrang vor `blink` |
| `brightness` | übersteuert die Umgebungslichtregelung **nur für diese Gruppe** |
| `ttl` | Gültigkeit in Sekunden; fehlt das Feld, gilt die Vorgabe aus der Weboberfläche |

Eine leere Nachricht oder `{"off":true}` schaltet die Gruppe dunkel; die leere
Variante löscht zugleich eine Retained Message im Broker.

Die **Gültigkeitsdauer** ist kein Beiwerk: fällt der Energiemanager aus, zeigt
die Wallbox sonst tagelang einen Zustand an, den es nicht mehr gibt. Nach Ablauf
wird die Gruppe dunkel und die Helligkeitsübersteuerung freigegeben.

**Ausgänge:**

```
<Basis>/available   "online" / "offline"    retained, mit Last Will
<Basis>/status      Sammelmeldung, retained, alle 10 s
```

Die Statusmeldung enthält den aus den PWM-Eingängen gespiegelten Ladezustand
(`charge` als RGB, `charge_active` bei erkanntem Blinken), die Farben aller vier
Gruppen samt Restgültigkeit, Lux, Helligkeit, RSSI, IP, Laufzeit und die
Firmware-Kennung. Damit bekommt das Haussystem die Anzeige der Wallbox als
zweiten, unabhängigen Kanal, ohne den WARP4 selbst abzufragen.

## Einbindung in Home Assistant

Die HMI meldet sich **von allein** an. Nötig ist nur ein erreichbarer Broker:
auf der Seite *MQTT* Server, Port und gegebenenfalls Zugangsdaten eintragen,
speichern — und die Anzeige erscheint in Home Assistant als eigenes Gerät unter
ihrem Hostnamen, mit allen Entitäten darunter.

Dieselbe Seite hat den Abschnitt **Home Assistant** mit zwei Einstellungen:

| Einstellung | Vorgabe | Bedeutung |
|---|---|---|
| Entitäten automatisch anmelden | an | Discovery-Nachrichten senden |
| Discovery-Präfix | `homeassistant` | muss mit der Einstellung in Home Assistant übereinstimmen |

Das Präfix **muss sich vom Basis-Topic unterscheiden**. Die
Discovery-Nachrichten liegen bewusst außerhalb des eigenen Topic-Baums, weil
Home Assistant genau dort nach ihnen sucht.

### Was angelegt wird

| Entität | Typ | Anmerkung |
|---|---|---|
| Anzeige Auto, Anzeige Haus | Licht | Farbwähler, schreibt auf `car/set` bzw. `home/set` |
| Umgebungslicht | Sensor | lx, aus dem OPT3001 |
| Ladeanzeige Farbe | Sensor | Hexwert der gespiegelten WARP4-Anzeige |
| Ladeanzeige aktiv, Ladeanzeige blinkt | Binärsensor | aus der PWM-Messung |
| RFID-Anzeige | Binärsensor | Zustand von `L_RFID` |
| Anzeigehelligkeit, Signalstärke, Laufzeit, Firmware | Sensor | als Diagnose einsortiert |

Die Verfügbarkeit hängt am Last-Will-Topic: fällt die HMI aus, werden die
Entitäten in Home Assistant *nicht verfügbar* statt stillschweigend alt.

**Die Lichter haben bewusst keinen Helligkeitsregler.** Ein Helligkeitswert aus
Home Assistant landet im Feld `brightness` und übersteuert damit die
Umgebungslichtregelung für diese Gruppe dauerhaft. Das soll eine bewusste
Entscheidung über MQTT bleiben und nicht als Nebeneffekt am Schieberegler
passieren.

### Abschalten

Discovery-Nachrichten sind *retained* — sie liegen im Broker und überleben das
Gerät, das sie gesendet hat. Deshalb räumt die Firmware auf: wird die Discovery
abgeschaltet oder das Präfix geändert, meldet sie die Entitäten vorher mit dem
**alten** Präfix ab. Das Gerät verschwindet dann sauber aus Home Assistant.

Das funktioniert nur, solange die HMI online ist. Wer das Präfix im
ausgeschalteten Zustand ändert, lässt ein verwaistes Gerät zurück und muss es in
Home Assistant von Hand löschen.

### Beispiel: Ansteuerung aus dem Haussystem

Ein fertiges Package, das die Anzeigen aus Home Assistant füttert, liegt unter
[`homeassistant/elli-hmi-automationen.yaml`](homeassistant/elli-hmi-automationen.yaml):
`L_Car` fadet blau, solange geladen wird, mit der Ladeleistung als
Geschwindigkeit; `L_Home` zeigt den PV-Status als Dauerfarbe. Es ist als
Vorlage gedacht — Entitätsnamen und Schwellen gehören angepasst.

### Ohne Discovery

Für den Fall, dass die Entitäten von Hand gepflegt werden sollen — andere
Namensgebung, zusätzliche Templates, Discovery im Netz unerwünscht — liegt ein
vollständiges YAML-Package unter
[`homeassistant/elli-hmi.yaml`](homeassistant/elli-hmi.yaml). Es bildet dieselben
Entitäten ab und wird nach `config/packages/` kopiert. Dann die Discovery auf
der MQTT-Seite abschalten, sonst legt Home Assistant die Entitäten doppelt an.

## Bedienung über die serielle Konsole

Das Testmenü aus der Entwicklung ist absichtlich erhalten geblieben — zur
Fehlersuche an der Hardware ist es zu nützlich. `h` zeigt die Hilfe.

| Bereich | Tasten |
|---|---|
| Bus und Chip | `s` scannen · `r` Register · `i` neu initialisieren · `p` fremde Bausteine identifizieren |
| LED-Tests | `1` Kanäle · `2` Module · `3` Dimmrampe · `4` Bank · `5` Regenbogen · `7` Volllast · `a` alle · `0` aus |
| Gruppen | `g` Gruppentest · `z` Zustand · `j` L_Car/L_Home ohne MQTT · `T` RFID-Anzeige erzwingen |
| Licht | `c` Sensorzustand · `e` Einzelmessung · `o` Daueranzeige · `u` Live-Demo · `t` Kopplung an/aus |
| PWM | `m` Tastgrad und Frequenz · `b` Blinkmuster über 5 s · `n` fortlaufend · `k` Spiegelung · `q` an/aus |
| Netz | `v` Netz- und Konfigurationsinfo · `f` Konfigurationsportal starten |
| Diagnose | `B` Onboard-LED und Startprotokoll · `O` LED-Selbsttest · `N` LED an/aus · `S` Protokoll leeren |

Sinnvolle Reihenfolge bei einer frischen Platine: `s` → `r` → `1` → `2`.
Test `1` ist der wichtigste, weil er jeden Kanal einzeln anspricht und zeigt, ob
OUT-Nummer und tatsächlich leuchtende LED zusammenpassen.

## Diagnose

Sobald die Platine hinter der Frontblende sitzt, gibt es weder Tastatur noch
Bildschirm. Dafür drei Wege:

**Die HMI-LEDs** zeigen Betriebszustände auf `L_Home`:

| Anzeige | Bedeutung |
|---|---|
| magenta, langsam pulsierend | Start |
| gelb, 2 Hz | verbindet sich |
| blau, 1 Hz | Access Point offen, Konfiguration nötig |
| rot, langsam | keine Verbindung |
| orange, sehr langsam | kein MQTT |
| weiß, schnell | Firmware-Update läuft |
| aus | Normalbetrieb, Gruppe für MQTT freigegeben |

**Die Onboard-LED** des S2 Mini (GPIO15) hängt direkt am Prozessor und zeigt
auch dann noch etwas, wenn der I²C-Bus hängt. Die Muster sind an der *Blinkzahl*
unterscheidbar, nicht nur an der Geschwindigkeit — zwei-, drei- oder viermal
blitzen lässt sich aus der Entfernung zählen, zwei ähnliche Frequenzen nicht.

| Muster | Bedeutung |
|---|---|
| alle 3 s ein Blitz von 120 ms | **Normalbetrieb (Herzschlag)** |
| Dauerlicht | hängt noch in `setup()` |
| schnelles Blinken, etwa 2 Hz | verbindet sich mit dem WLAN |
| 2× blitzen, dann Pause | Access Point offen |
| 3× blitzen, dann Pause | kein WLAN |
| 4× blitzen, dann Pause | kein MQTT |
| flackert | Firmware-Update läuft |

Der Herzschlag ist die nützlichste Anzeige im ganzen Projekt: der Blitz kommt
aus `loop()`. **Bleibt er stehen, hängt die Firmware** — und das sieht man ohne
Serial, ohne Netzwerk und ohne das Gehäuse zu öffnen.

**Das Startprotokoll** hält die letzten 16 Neustartgründe im NVS, in einem
eigenen Namespace, der einen Werksreset übersteht. Abrufbar über `B` oder die
Statusseite:

| Verlauf | Bedeutung |
|---|---|
| lauter `BROWN` | Versorgung bricht unter Last ein — Netzteil, Kabel, Strombedarf |
| lauter `PWR`, Zähler steigt | Versorgung setzt ganz aus — Wackelkontakt, Netzteil schaltet ab, Überstromschutz |
| `PANIC` oder `TWDT` | Softwarefehler, kein Stromproblem |
| Zähler steigt gar nicht | das Gerät startet nicht einmal — keine Spannung am Board |

Der letzte Fall ist der wichtigste: **steigt der Startzähler nach einem
Fehlversuch nicht, kam gar kein Strom an.** Dann liegt es nicht an der Firmware.

### Selbstheilung

Drei Mechanismen fangen Störungen ab, ohne dass jemand das Gehäuse öffnen muss:

- **WLAN und MQTT** verbinden sich mit ansteigender Wartezeit neu. Im
  Portalbetrieb versucht der ESP32 alle drei Minuten im Hintergrund, doch ins
  konfigurierte Netz zu kommen.
- **Der I²C-Bus** wird vor jedem `Wire.begin()` befreit, falls ein Slave ihn
  blockiert, und alle 5 s auf Erreichbarkeit des LP5024 geprüft. Verschwindet
  der Chip, wird er samt abhängiger Module neu aufgesetzt.
- **Der Sanftanlauf** hält die LEDs dunkel, bis das WLAN steht. WLAN-Scan und
  Anmeldung sind der stromhungrigste Moment; die LED-Spitze fällt jetzt nicht
  mehr hinein.

## Welcher Stand läuft gerade?

`scripts/version.py` baut die Git-Kennung beim Kompilieren in die Firmware ein.
Sie steht im Startlog, bei `v`, in der **Fußzeile jeder Webseite**, auf der
Update-Seite und im MQTT-Status als Feld `fw`.

Dass sie in der Fußzeile steht, ist Absicht: so sieht man sie auf der
Update-Seite selbst. Steht nach dem Hochladen dieselbe Kennung wie vorher, wurde
die Datei nicht übernommen. Ein **Pluszeichen** (`6adac39+`) heißt: beim Bauen
lagen nicht eingecheckte Änderungen vor.

## Weiterführendes

- **[KONZEPT.md](KONZEPT.md)** — Architekturentscheidungen und warum sie so
  ausgefallen sind
- **[HINTERGRUND.md](HINTERGRUND.md)** — Eigenheiten der Bausteine,
  Messverfahren, gelöste Fallstricke, Toolchain

Datenblätter:
[LP5024](https://www.ti.com/lit/ds/symlink/lp5024.pdf) ·
[OPT3001](https://www.ti.com/lit/ds/symlink/opt3001.pdf) ·
[WARP-Firmware](https://github.com/Tinkerforge/warp-charger)

## Lizenz

[MIT](LICENSE) — dieselbe Lizenz wie die beiden Abhängigkeiten PubSubClient und
ArduinoJson.

Ohne jede Gewähr. Der Umbau einer Wallbox berührt Elektroinstallation und
Gewährleistung; siehe den Sicherheitshinweis oben.
