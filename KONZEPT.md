# Konzept

Die Architekturentscheidungen hinter [elli-hmi](README.md) und warum sie so
ausgefallen sind. Was das Projekt *tut*, steht im README; hier steht, *warum*
es das so tut.

## 1. Rollen

| Beteiligter | Rolle |
|---|---|
| WARP4 | lädt, regelt, signalisiert seinen Zustand über die drei LED-PWM-Ausgänge am Front Connector |
| ESP32-S2 | spiegelt diese PWM auf `L_Charge`, nimmt MQTT für `L_Car`/`L_Home`, liest den RFID-GPIO, regelt die Helligkeit, bietet die Weboberfläche |
| Energiemanager | setzt `L_Car` und `L_Home` über MQTT |
| HMI-Platine | LP5024 mit acht RGB-Modulen, OPT3001-Lichtsensor, NFC-Antenne |

Der ESP32 ist bewusst **nur Anzeige**. Er greift nicht in die Ladesteuerung
ein, und die Abgriffe an der WARP4 sind rein lesend. Das hält die
sicherheitsrelevante Funktion vollständig im WARP4 — der einzige Fehler, den
diese Firmware verursachen kann, ist eine falsche Farbe.

## 2. Spiegeln statt dekodieren

Die zentrale Entscheidung für `L_Charge`: **nicht das Blinkmuster dekodieren,
sondern den Tastgrad laufend mitschreiben.**

Der naheliegende Weg wäre gewesen, die WARP4-Zustände zu kennen — lädt,
wartet, Fehler — und daraus eigene Anzeigen zu bauen. Das hätte bedeutet, jede
Änderung der WARP4-Firmware nachzuziehen, und bei jedem unbekannten Muster
stünde die Anzeige falsch.

Stattdessen misst der ESP32 den Tastgrad der drei Kanäle und gibt ihn aus.
Blinken, Flackern und Atmen entstehen dabei von selbst, ohne dass die Firmware
wissen muss, was sie gerade anzeigt. Eine neue WARP4-Firmware mit neuen Mustern
funktioniert ohne Änderung hier.

Der Preis: die Farbe muss durch die CIE-Kennlinie zurückgerechnet werden, weil
der WARP4 nicht den RGB-Wert ins PWM-Register schreibt (siehe
[HINTERGRUND.md](HINTERGRUND.md#cie-rückrechnung)). Das ist eine Formel, keine
Pflege.

## 3. Farbe und Helligkeit getrennt halten

Im LP5024 sind `OUTx_COLOR` und `LEDx_BRIGHTNESS` eigene Registersätze. Die
Firmware nutzt das als Architekturgrenze: **die Gruppen schreiben nur Farbe,
die Umgebungslichtregelung nur Helligkeit.**

Dadurch brauchen die beiden nichts voneinander zu wissen. Die Regelung kann
jederzeit nachführen, ohne eine laufende Blinkphase zu stören, und ein
MQTT-Befehl kann die Farbe setzen, ohne die Helligkeit zu kennen. Die einzige
Ausnahme ist das optionale Feld `brightness` im MQTT-Befehl, das die Regelung
für genau eine Gruppe übersteuert.

Die vier Gruppen in `src/led_groups.*` sind die zweite Grenze: der Rest der
Firmware kennt keine Einzelmodule. Welches LED-Paar zu welcher Gruppe gehört,
steht an genau einer Stelle.

## 4. Pinbelegung

| GPIO | Funktion |
|---|---|
| 33 / 35 | I²C SDA / SCL, 100 kHz |
| 1 / 2 / 3 | PWM-Eingänge rot / grün / blau vom Front Connector |
| 5 | RFID-Eingang, Open Collector, Low = aktiv |
| 0 | BOOT-Taster, doppelt genutzt als Werksreset |
| 15 | Onboard-LED |

## 5. MQTT-Schema

**Ein Topic je Gruppe**, nicht ein gemeinsames. Dadurch kann der
Energiemanager unabhängig publizieren, und Retained Messages funktionieren pro
Gruppe — bei einem gemeinsamen Topic würde eine Retained Message immer beide
Gruppen setzen.

**Gültigkeitsdauer (`ttl`) ist Teil des Schemas, nicht Beiwerk.** Ohne sie
zeigt die Wallbox nach einem Ausfall des Energiemanagers tagelang einen
Zustand an, den es nicht mehr gibt. Eine Anzeige, der man nicht trauen kann,
ist schlechter als eine dunkle.

**Die Statusausgabe ist der eigentliche Mehrwert des Umbaus.** Der ESP32 misst
ohnehin die Ladezustandsanzeige der WARP4 — also veröffentlicht er sie. Das
Haussystem bekommt den Ladezustand damit als zweiten, unabhängigen Kanal, ohne
die WARP4 selbst abzufragen. Wenn deren API einmal nicht antwortet, steht die
Information trotzdem.

Das vollständige Schema steht im [README](README.md#mqtt-schnittstelle).

## 6. Abhängigkeiten minimal halten

| Zweck | Wahl | Begründung |
|---|---|---|
| Webserver | `WebServer` (im Core) | keine Zusatzabhängigkeit, die Handler sind kurz genug |
| AP-Portal | `DNSServer` + `WiFi` (im Core) | statt WiFiManager: einheitliches Aussehen, keine Fremdbibliothek |
| MQTT | PubSubClient | klein, stabil, seit Jahren unverändert |
| JSON | ArduinoJson v7 | Standard |
| Speicher | `Preferences` (NVS, im Core) | kein Dateisystem nötig |

Damit hängt das Projekt an genau **zwei** externen Bibliotheken. Nach den
Erfahrungen mit der Toolchain war das eine bewusste Entscheidung: jede weitere
Abhängigkeit ist eine weitere Stelle, an der ein Build in zwei Jahren nicht
mehr durchläuft.

**Der ESP32-S2 ist ein Einkerner.** Blockierende Web-Handler halten die
LED-Aktualisierung an. Alle Handler sind deshalb kurz, die LED-Schleife läuft
nicht-blockierend in `loop()`, und längere Testroutinen laufen über einen
Auftragspuffer statt im Handler.

## 7. Diagnose ohne Werkzeug

Sobald die Platine hinter der Frontblende sitzt, gibt es keinen seriellen
Monitor mehr — am Netzteil gibt es nicht einmal einen USB-Host. Das hat drei
Entwurfsentscheidungen erzwungen:

**Betriebszustände auf `L_Home`.** Die Gruppe kommt im Normalbetrieb vom
Energiemanager und ist bei dessen Ausfall ohnehin frei. Kein WLAN, Portal
aktiv, Update läuft — alles sichtbar, ohne das Gehäuse zu öffnen. Die
Betriebsanzeige hat Vorrang; fällt sie in den Normalbetrieb zurück, wird der
zuletzt empfangene MQTT-Zustand wiederhergestellt.

**Die Onboard-LED als zweite, unabhängige Anzeige.** Sie hängt direkt am
Prozessor und zeigt auch dann noch etwas, wenn der I²C-Bus hängt oder die
HMI-Platine gar nicht erreichbar ist. Der Herzschlag aus `loop()` ist dabei
das Wichtigste: bleibt er stehen, hängt die Firmware.

**Das Startprotokoll im NVS.** Die letzten 16 Neustartgründe, in einem eigenen
Namespace, der einen Werksreset übersteht. Damit lässt sich nachträglich
feststellen, was passiert ist, während niemand zugesehen hat — und vor allem,
ob es überhaupt die Firmware war.

## 8. Selbstheilung

Ein Ladepunkt läuft monatelang durch; jeder Handgriff, der sich vermeiden
lässt, ist einer zu viel. Deshalb heilen WLAN, MQTT und I²C-Bus sich selbst,
alle mit ansteigender Wartezeit statt mit festen Intervallen.

Der I²C-Teil kam spät dazu und aus einem konkreten Anlass: bricht die
Versorgung mitten in einer Übertragung weg, hält der Slave danach SDA auf
Masse, und ein Neustart des ESP32 allein befreit den Bus nicht — er setzt den
Slave ja nicht zurück. Ohne Bus-Recovery blieb nur, die Platine von Hand neu zu
initialisieren.

## 9. Was bewusst nicht umgesetzt ist

| Entscheidung | Begründung |
|---|---|
| **Kein Passwortschutz der Weboberfläche** | läuft in einem eigenen VLAN; ein Passwort im Klartext-HTTP wäre Scheinsicherheit |
| **Gruppenzuordnung fest verdrahtet** | sie folgt der Bestückung der Platine und ändert sich nicht |
| **NFC-Bereich ungenutzt** | am I²C-Bus hängt kein Leser; RFID läuft über die WARP4 |
| **Blinkmuster werden nicht dekodiert** | siehe Abschnitt 2 |

## 10. Umsetzungsstand

| Stufe | Inhalt | Stand |
|---|---|---|
| 1 | Konfigurationsspeicher, WLAN mit AP-Portal, mDNS, OTA, Statusmuster | erledigt |
| 2 | Weboberfläche: Status, MQTT-Konfiguration, Test | erledigt |
| 3 | MQTT: Eingänge für `L_Car`/`L_Home`, Statusausgabe, Last Will | erledigt |
| 4 | `L_Charge` aus den PWM-Eingängen mit CIE-Rückrechnung | erledigt |
| 5 | `L_RFID` über GPIO, Nachtabsenkung mit NTP, Seite *Anzeige* | erledigt |
| 6 | Watchdog, Startprotokoll, Selbstheilung des I²C-Busses | erledigt |
| 7 | MQTT-Discovery für Home Assistant | erledigt |

Das serielle Testmenü ist dabei absichtlich erhalten geblieben: zur
Fehlersuche an der Hardware ist es zu nützlich, um es wegzuwerfen. Die
Web-Testseite ruft dieselben Funktionen auf.
