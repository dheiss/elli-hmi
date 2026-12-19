# Hintergrund

Vertiefende Technik zu [README.md](README.md): Eigenheiten der verbauten
Bausteine, Messverfahren, Fallstricke, die im Projekt Zeit gekostet haben, und
die Toolchain. Zum Betrieb braucht man davon nichts — zum Weiterentwickeln oder
zum Nachbauen auf anderer Hardware schon.

**Inhalt**

- [Der LP5024](#der-lp5024)
- [Der OPT3001](#der-opt3001)
- [Umgebungslichtregelung](#umgebungslichtregelung)
- [PWM-Messung am Front Connector](#pwm-messung-am-front-connector)
- [CIE-Rückrechnung](#cie-rückrechnung)
- [Fremde Bausteine am Bus identifizieren](#fremde-bausteine-am-bus-identifizieren)
- [Gelöste Fallstricke](#gelöste-fallstricke)
- [Hängt es oder ist es abgestürzt?](#hängt-es-oder-ist-es-abgestürzt)
- [Toolchain](#toolchain)
- [Befunde zur HMI-Platine](#befunde-zur-hmi-platine)
- [Offene Punkte](#offene-punkte)

---

## Der LP5024

Man schreibt nur Bytes, das Timing macht der Chip selbst:

- 12 Bit PWM bei 29 kHz pro Kanal (9 Bit echte Auflösung plus 3 Bit Dithering,
  abschaltbar über `PWM_Dithering_EN` → dann 9 Bit)
- pro Kanal ein 8-Bit-Farbregister, pro RGB-Modul ein 8-Bit-Helligkeitsregister
- wahlweise logarithmische oder lineare Helligkeitskennlinie (`Log_Scale_EN`)
- 3-Phasen-PWM-Shifting, versetzt die Einschaltmomente und senkt die
  Stromspitzen
- Bank-Modus: drei Farbregister plus ein Helligkeitsregister steuern beliebig
  viele Module gleichzeitig — ein Fade über alle acht LEDs kostet ein Byte pro
  Schritt
- Power-Save: unter 10 µA, wenn alle Kanäle länger als 30 ms aus sind

**Adressen** 0x28 bis 0x2B je nach ADDR0/ADDR1, dazu die Broadcast-Adresse 0x0C.

**Zum IREF-Widerstand**: die Kennlinie steht als Figure 6-2 im Datenblatt. IREF
offen lassen ergibt nahezu keinen Ausgangsstrom, IREF direkt auf GND aktiviert
die interne Strombegrenzung ILIM. Zusätzlich gibt es im Register
`DEVICE_CONFIG1` das Bit `Max_Current_Option`: 25,5 mA im gesamten VCC-Bereich
oder 35 mA ab VCC ≥ 3,3 V (`lp.setMaxCurrent35mA(true)`). Bei 35 mA und allen
24 Kanälen sind das über 800 mA allein für die LEDs — relevant für die
Auslegung des Netzteils.

**LED-Anoden an VLED, Kathoden an OUT0…OUT23.** Modul *n* belegt OUT(3n),
OUT(3n+1), OUT(3n+2); der Treiber nimmt per Default R, G, B an, andere
Verdrahtung über `lp.setColorOrder(LP5024::GRB)`.

### Fehlersuche am Chip

**Scan findet nichts.** Pull-ups fehlen — die internen des ESP32 reichen für
I²C nicht aus. Sonst: EN liegt nicht auf High, ADDR-Pins floaten, oder GND ist
nicht gemeinsam.

**Chip antwortet, aber nichts leuchtet.** Meist `Chip_EN` nicht gesetzt (`r`
prüfen), `LED_Global_Off` gesetzt, `LEDx_BRIGHTNESS` auf 0, oder IREF offen.
Bei einer Common-Cathode-LED funktioniert es grundsätzlich nicht — der LP5024
senkt Strom, die Anoden müssen an VLED.

**Bank-Test tut nichts an einzelnen LEDs.** Sobald ein Modul in `LED_CONFIG0`
freigeschaltet ist, ignoriert es sein eigenes Farb- und Helligkeitsregister
vollständig. Test `4` setzt die Maske am Ende wieder auf 0.

## Der OPT3001

Zwei Eigenheiten, die beim Identifizieren Zeit gekostet haben:

**Er hat ausschließlich 16-Bit-Register.** Ein Lesezugriff über ein einzelnes
Byte wird mit NACK quittiert — der Byte-Registerdump (`d`) scheitert an ihm,
nur `y` liefert ein Bild. Außerdem dekodiert er nur die unteren vier
Adressbits, der Registersatz wiederholt sich also alle 16 Adressen.

**Nach dem Einschalten steht er im Shutdown.** `CONFIG` hat den Reset-Wert
0xC810 und das Ergebnisregister bleibt 0. Erst `e` oder `o` weckt ihn auf.

Identifiziert über Hersteller-ID 0x5449 („TI") auf 0x7E und Device-ID 0x3001
auf 0x7F.

Der Messwert kommt als Gleitkommaformat: die oberen vier Bits sind der
Exponent, die unteren zwölf die Mantisse, `lux = 0,01 × 2^Exponent × Mantisse`.
Damit deckt der Sensor 0,01 lx bis 83 000 lx ab, bei automatischer
Bereichswahl.

Auf dieser Platine antwortet er **nur bei 100 kHz Bustakt** zuverlässig, nicht
bei 400 kHz. Deshalb läuft der ganze Bus mit 100 kHz.

## Umgebungslichtregelung

`src/auto_brightness.*` bildet den Lux-Wert auf einen Wert für
`LEDx_BRIGHTNESS` ab. Drei Bausteine:

**Kennlinie.** Sieben Stützstellen von 0,5 lx bis 20 000 lx, dazwischen wird im
Logarithmus der Beleuchtungsstärke interpoliert. Das Auge empfindet Helligkeit
logarithmisch; eine lineare Abbildung wäre unbrauchbar, weil die LEDs zwischen
dunklem Raum und Tageslicht über vier Dekaden regeln müssen.

**Totband.** Erst bei einer Abweichung von mehr als 6 Zählschritten beginnt
eine Nachführung. Ohne das pumpt die Beleuchtung bei jedem Schatten.

**Nachlauf.** Danach wandert der Wert um höchstens 4 Schritte je Regeltakt zum
Ziel — der Übergang wird sichtbar weich statt sprunghaft.

Anpassbar über `AutoBrightness::setCurve()`, `setDeadband()` und `setSlew()`;
die Standardkurve steht als `kDefaultCurve` am Anfang von
`auto_brightness.cpp`.

**Wechselwirkung mit `Log_Scale_EN`:** der LP5024 legt per Default noch eine
eigene logarithmische Kennlinie auf das Helligkeitsregister. Wirkt die Regelung
unten herum zu aggressiv, entweder die Kurve abflachen oder mit
`lp.setLogScale(false)` auf lineare Registerkennlinie umstellen.

Die Nachtabsenkung liegt als **harter Deckel** über der Regelung. Die
Lichtregelung allein reicht nicht: eine eingeschaltete Außenbeleuchtung würde
die Wallbox sonst die halbe Nacht hell halten. Ohne gültige NTP-Zeit greift die
Absenkung nicht, statt zu raten. Das Nachtfenster darf über Mitternacht gehen.

## PWM-Messung am Front Connector

Gemessen wird rein digital durch schnelles Pollen, ohne Analogbeschaltung.

`m` misst in einem 20-ms-Fenster und zählt dabei LOW-Samples und Flanken —
daraus fallen Tastgrad und Frequenz in einem Durchgang an. Die Ausgabe nennt
auch die Anzahl der Samples: liegt die nicht deutlich über dem Zehnfachen der
Flankenzahl, wird untersampelt und die Frequenzangabe ist unbrauchbar. Ab etwa
20 kHz PWM ist die Grenze erreicht. Die WARP4 fährt rund 1,5 kHz, das passt
bequem.

`b` beobachtet 5 s lang in 20-ms-Schritten und ermittelt daraus den
Plateau-Tastgrad und die Ein- und Aus-Phasen des Blinkmusters. `n` zeigt die
Tastgrade fortlaufend an.

Im Normalbetrieb misst `charge_mirror` **reihum**: ein Kanal je Durchlauf mit
10 ms Fenster (bei 1,5 kHz etwa 15 Perioden), ein voller Umlauf dauert gut
45 ms. Ausgegeben wird erst nach einem vollständigen Umlauf — sonst mischten
sich Messungen aus verschiedenen Blinkphasen zu einer Falschfarbe. Statusseite
und MQTT-Meldung greifen auf diese gepufferten Werte zu, statt selbst zu
messen; vorher hat jeder Seitenaufbau drei 20-ms-Fenster blockiert.

## CIE-Rückrechnung

Der WARP4 schreibt nicht den RGB-Wert ins PWM-Register, sondern
`led_cie1931[rgb]` — eine wahrnehmungskorrigierte Kennlinie. Um die
Originalfarbe zu treffen, wird sie umgekehrt, analytisch statt per Tabelle:

```
Y   = Tastgrad (0..1)
L*  = (Y <= 0.008856) ? Y * 903.3 : 116 * Y^(1/3) - 16
rgb = L* / 100 * 255
```

Das ist die Standard-CIE-Helligkeitsfunktion, dieselbe, aus der die Tabelle im
WARP4-Quelltext erzeugt wurde. Stichproben gegen die Tabelle: Index 1 → 28,
Index 10 → 285, Index 255 → 65535.

**Doppelte Korrektur vermeiden.** Der LP5024 legt per Default eine eigene
logarithmische Kennlinie auf das Register. Zusammen mit der CIE-Rückrechnung
wirkt die Wahrnehmungskorrektur dann zweimal, und dunkle Farben kommen zu
dunkel heraus. Umschalten mit `L` oder über die Konfiguration; welche Variante
besser aussieht, lässt sich nur am realen Aufbau beurteilen.

## Fremde Bausteine am Bus identifizieren

Die Platine kam ohne Unterlagen — die folgenden Befehle sind dabei entstanden
und bleiben für jede unbekannte I²C-Platine nützlich.

`p` klopft bei jeder gefundenen Adresse die bekannten ID-Register ab:
Hersteller- und Device-ID bei TI-Sensoren, CRC-geprüfte Statusabfragen bei
Sensirion, die klassischen WHO_AM_I-Register bei Bosch und Invensense — und
nennt sonst die üblichen Kandidaten für die Adresse.

`d` liest alle 256 Register einer Adresse als Hexdump. Das verrät auch dann
etwas, wenn keine ID passt: liefern alle 256 Register denselben Wert, hat der
Baustein gar keinen Registerzeiger (typisch für I/O-Expander wie den PCF8574A),
und antwortet er auf keinen Lesezugriff, ist es vermutlich ein reines
Schreibziel wie ein Displaycontroller.

`w` liest ohne vorherigen Registerzeiger, was kommandobasierte Bausteine
brauchen.

`x` probiert alle gängigen Zugriffsarten an einer Adresse durch — Repeated
Start gegen STOP zwischen Zeiger und Lesen, ein oder zwei Byte, mit und ohne
Wartezeit, dazu Lesen ganz ohne Zeiger. Damit findet man Bausteine, die sich
dem Standardzugriff verweigern: antwortet nur die 2-Byte-Variante, hat der Chip
16-Bit-Register; geht nur „ohne Zeiger", ist er kommandobasiert.

`y` dumpt dieselben 256 Registeradressen als 16-Bit-Wörter — für Sensoren wie
den OPT3001 oder TMP117.

**Alle diese Befehle arbeiten ausschließlich lesend.** Ein Schreibzugriff auf
ein unbekanntes Bauteil kann Ausgänge schalten oder Kalibrierdaten
überschreiben, deshalb tut der Explorer das nicht.

## Gelöste Fallstricke

Nicht wieder einbauen.

**Die MAC-Adresse ist beim Start noch nicht verfügbar.** `WiFi.macAddress()`
liefert Nullen, solange der WLAN-Stack nicht läuft — und der
Konfigurationsspeicher wird vorher geladen. `src/config.cpp` liest die Adresse
deshalb über `esp_read_mac()` direkt aus den eFuses. Ohne das hieße jedes Gerät
`warp-hmi-000000`.

**Der Hostname muss zwischen `mode()` und `begin()` gesetzt werden.** Bei einem
Moduswechsel legt der Core das Netzwerk-Interface neu an und verwirft einen
vorher gesetzten Hostnamen. Steht `setHostname()` davor, meldet sich das Gerät
beim DHCP-Server unter dem Vorgabenamen `esp32s2-XXXXXX`.

**Der `dirty`-Merker in `display.cpp`.** Die Gruppen werden nur beschrieben,
wenn sich etwas geändert hat — sonst liefe bei jedem Schleifendurchlauf ein
I²C-Zugriff. Die naheliegende Prüfung „hat sich die Blinkphase geändert?"
reicht dafür nicht: bei Dauerlicht ist die Phase immer gleich, und der
allererste Aufruf nach einem neuen Befehl fällt durch die Prüfung, ohne die
Farbe je geschrieben zu haben. Deshalb setzt `setCommand()` einen Merker, der
genau ein Schreiben erzwingt.

**Derselbe Fehler noch einmal, bei L_RFID.** Nach dem Blinken steht der Merker
auf `false`, sodass der Ausschaltbefehl nie käme und die Gruppe blau stehen
bliebe. `rfid_input.cpp` verfolgt deshalb zusätzlich, ob die Gruppe gerade
etwas anzeigt.

**Blinken bei L_RFID heißt Farbwechsel, nicht ein und aus.** Weiß lässt alle
drei Kanäle leuchten und wirkt dadurch deutlich heller als Blau; bei gleicher
Dauer nimmt das Auge fast nur Weiß wahr. Voreingestellt sind daher 20 % weiß
und 80 % blau.

**Werksreset braucht ein Loslassen.** `checkFactoryReset()` löscht die
Konfiguration erst, wenn GPIO0 nach den drei Sekunden wieder hochgeht. Ein
echter Tastendruck endet; eine dauerhaft auf Masse liegende Leitung nicht. Ohne
diese Prüfung würde ein Verdrahtungsfehler im Gehäuse bei jedem Start
stillschweigend die WLAN-Zugangsdaten wegwerfen — und das sieht von außen aus
wie „startet nicht und ist nicht im WLAN".

**Neue Konfigurationsfelder gehören ans Ende der Struktur.** `config.cpp` liest
auch einen älteren, kürzeren Block: der gemeinsame Anfang wird übernommen, neue
Felder behalten ihre Vorgabewerte. Nur so überlebt eine Erweiterung die
gespeicherten WLAN- und MQTT-Daten.

**Tests laufen über einen Auftragspuffer, nicht im HTTP-Handler.** Die
Testroutinen blockieren mehrere Sekunden; der ESP32-S2 hat nur einen Kern, der
Webserver nähme währenddessen nichts an und die Verbindung liefe in einen
Zeitfehler. Der Handler merkt den Test deshalb nur vor (`App::request()`) und
antwortet sofort mit einer Seite, die sich nach der geschätzten Dauer selbst
neu lädt. Ausgeführt wird in `loop()` über `App::processJobs()`. Die
Schnittstelle in `src/app.h` ist der einzige Weg, auf dem die Weboberfläche die
Anwendungslogik anspricht.

**Retained Discovery-Nachrichten überleben das Gerät, das sie gesendet hat.**
Sie liegen unter `homeassistant/`, also außerhalb des eigenen Topic-Baums, und
bleiben im Broker, auch wenn die HMI nie wieder auftaucht. Wird die Discovery
abgeschaltet oder das Präfix geändert, muss deshalb noch mit dem **alten**
Präfix abgemeldet werden — eine leere Nutzlast mit gesetztem retained-Flag
löscht die Nachricht beim Broker. Das passiert in `handleMqttSave()`, bevor die
neue Einstellung gespeichert wird; danach wäre der alte Wert verloren.

**Discovery muss vor der ersten Statusmeldung raus.** Home Assistant verwirft
eine Statusmeldung, zu der es noch keine Entitäten kennt. In `connectNow()`
steht `HaDiscovery::announce()` deshalb vor `publishStatus()`.

**Ein blockierter I²C-Bus braucht neun Takte, keinen Neustart.** Bricht die
Versorgung mitten in einer Übertragung weg, bleibt der Slave im Byte stehen und
hält SDA auf Masse. Der Bus ist dann tot, und ein Neustart des ESP32 hilft
nicht — er setzt den Slave nicht zurück. `I2CExplorer::recoverBus()` gibt
deshalb neun Takte auf SCL aus, damit der Slave sein Byte zu Ende schieben
kann, gefolgt von einer STOP-Bedingung. Aufgerufen vor jedem `Wire.begin()`,
auch im Wiederanlauf von `i2cHealthTick()`.

**Ein Stützkondensator hilft bei Einschaltproblemen nicht.** Er erhöht den
Einschaltstrom und damit genau das Problem. Das gilt für `PWR`-Neustarts
(Versorgung setzt ganz aus); bei echtem `BROWN` wäre die Abwägung eine andere.

## Hängt es oder ist es abgestürzt?

Der LP5024 hält seinen letzten Registerinhalt eigenständig. **Leuchten die LEDs
nach einem Ausfall weiter, hängt der ESP32 — er stürzt nicht ab.** Bei einem
Absturz startet das Gerät neu, `initChip()` setzt den Chip dabei zurück, die
LEDs gehen also aus. Diese Unterscheidung spart viel Suchzeit.

**USB-CDC blockiert ohne Gegenstelle.** Der S2 Mini hat keinen Seriell-Wandler,
`Serial` läuft über natives USB. Fällt der Host weg — Laptop im Standby,
Terminal geschlossen, Betrieb am Netzteil — blockiert ein `Serial.printf()`,
bis wieder jemand liest. Ein einziger blockierter Aufruf hält `loop()` an: LEDs
stehen, kein Webserver, kein AP. `Serial.setTxTimeoutMs(0)` direkt nach
`Serial.begin()` verwirft Ausgaben stattdessen. Das ist die wichtigste Zeile in
diesem Abschnitt.

**Begrenzte Warteschleifen.** Die interaktiven Routinen (`7`, `o`, `u`, `n`)
warteten ursprünglich unbegrenzt auf einen Tastendruck. Wurde eine davon
ausgelöst und nie beendet, stand die Schleife — und Test `7` lässt dabei alle
Kanäle auf weiß stehen. Sie haben jetzt Zeitlimits von zwei bis fünf Minuten.

**Task-Watchdog**, Zeitlimit 30 s. Kehrt `loop()` nicht zurück, startet das
Gerät neu. Die Testroutinen dürfen länger blockieren und melden sich
zwischendurch mit `Watchdog::feed()`. Wichtiger als der Neustart ist die
Diagnose danach: der Grund steht im Startprotokoll.

**OTA-Update braucht Watchdog-Fütterung.** Der gesamte Upload läuft in *einem*
`handleClient()`-Aufruf; solange er läuft, kommt `loop()` nie dran und damit
auch `Watchdog::feed()` nicht. Nach 30 s startet der Watchdog mitten im
Flash-Schreiben neu, die Zielpartition bleibt halb beschrieben zurück, und das
Gerät hängt in der Neustartschleife. Gelöst durch `Watchdog::feed()` in jedem
Schreibblock von `handleUpdateUpload()`.

Aus einer solchen Schleife hilft nur USB: der Arduino-Core aktiviert kein
automatisches Zurückrollen auf die alte Partition. BOOT gedrückt halten, kurz
RST, loslassen, dann `pio run -t upload`.

**Sendeleistung als Gegenmaßnahme bei Unterspannung.** Die Sendespitzen sind
die größte Einzellast des ESP32. Zeigt das Protokoll `BROWN`, lässt sich die
Leistung unter *Anzeige* begrenzen (8 bis 19 dBm, 0 = voll). Das ist eine
Linderung, keine Lösung — und bei schwachem Empfang kontraproduktiv, weil
Wiederholungen die Ersparnis auffressen.

## Toolchain

Gebaut wird mit dem **pioarduino-Fork** von PlatformIO, nicht mit dem
klassischen Core. Grund: das Projekt nutzt die pioarduino-Platform mit
Arduino-Core 3.x, und der klassische PlatformIO-Core kommt mit deren ZIP-Layout
nicht zurecht — er bricht mit `MissingPackageManifestError` ab. Dasselbe gilt
im CI: `.github/workflows/build.yml` installiert **`pioarduino`**, nicht
`platformio`. Wer den Workflow anpasst, sollte diese Zeile in Ruhe lassen.

In VSCode darf nur die Extension **pioarduino IDE** installiert sein. Beide
Extensions registrieren dieselben Kommando-IDs (`platformio-ide.build`,
`platformio-ide.upload`, …); sind beide da, scheitert eine bei der Aktivierung
und ihre Befehle fehlen kommentarlos — das äußert sich als
`Command platformio-ide.upload not found`.

**`MissingPackageManifestError` trotz richtiger Extension** kam im Projekt
einmal von einem halb installierten Paketverzeichnis:
`packages/framework-arduinoespressif32-libs` existierte ohne Manifest. Löschen
des Verzeichnisses hat es behoben. Die andere mögliche Ursache ist ein Proxy,
der statt der ZIP eine HTML-Seite ausliefert — dann zusätzlich den
PlatformIO-Cache leeren.

**`PermissionError [WinError 5/32]`** beim Installieren der Toolchain heißt,
dass ein Prozess Dateien offen hält: meist ein hängengebliebener
`xtensa-esp-elf-gdb`, die C/C++-Extension beim Indizieren, oder ein
Virenscanner, der frisch entpackte `.exe`-Dateien prüft. VSCode schließen,
Prozesse beenden, die halb installierten Verzeichnisse löschen und den Build
einmal außerhalb von VSCode anstoßen.

**Was nicht ins Repository gehört:** `.gitignore` hält `.pio/` und die
generierten VSCode-Dateien draußen. WLAN- und MQTT-Zugangsdaten stehen nirgends
im Quellcode — sie liegen zur Laufzeit im NVS und werden über die Weboberfläche
gesetzt. Nichts davon fest in `config.h` eintragen, auch nicht zum
Ausprobieren.

Die `.elf` aus dem CI-Artefakt wird gebraucht, falls im seriellen Monitor ein
Stacktrace auftaucht — der Exception-Decoder löst damit die Adressen auf. Sie
gehört zum selben Build wie die `.bin`, deshalb liegen beide zusammen.

## Befunde zur HMI-Platine

Die Platine kam ohne Unterlagen; das hier ist durch Messen entstanden.

- **LP5024 auf 0x29** steuert alle acht LEDs. ADDR0 liegt high, ADDR1 auf GND.
  Die Gehäusebeschriftung lautet `LP 5024 / TI 048 / A22E` — ein originaler
  TI-Baustein, kein Nachbau.
- **0x3C ist kein eigener Baustein**, sondern eine Zweitadresse desselben
  Chips. Nachgewiesen, indem im Regenbogenlauf (`l`) die OUT-Register unter
  0x3C mitwandern. **Warum er auf diese Adresse antwortet, ist ungeklärt** —
  das Datenblatt nennt nur 0x28…0x2B und den Broadcast 0x0C, und auf 0x0C
  antwortet er hier gerade nicht. Für den Betrieb ohne Bedeutung, solange man
  0x29 verwendet; beim Scannen aber ein Stolperstein, weil es nach einem
  zweiten Treiber aussieht.
- **0x44 ist ein OPT3001**, hinter der transparenten Gehäuseaussparung.
- **Der zweite Sechspoler rechts** (Beschriftung „UL26" o. ä.) bleibt
  unidentifiziert und hängt nicht am I²C-Bus. Vermutlich ein Spannungsregler
  oder Lastschalter für die LED-Versorgung. Für den Umbau ohne Bedeutung,
  solange die 5 V stehen.
- **Die NFC-Antenne** ist vorhanden, aber am I²C-Bus hängt kein Leser — der saß
  offenbar an einem anderen Bus oder wurde nicht bestückt. Wer sie nutzen will,
  müsste prüfen, wohin ihre beiden Leitungen führen; ein Leser-IC ließe sich am
  selben Bus nachrüsten.

## Offene Punkte

- ADDR0 nachmessen: sauber VCC oder nur Leckstrom-High?
- Kennlinie der Umgebungslichtregelung nach längerem Praxistest anpassen
  (`kDefaultCurve` in `src/auto_brightness.cpp`)
- Home-Assistant-Discovery: Lichtsensor, RFID-Eingang und Ladezustand würden
  sich automatisch als Entitäten registrieren, geschätzt etwa 60 Zeilen
- Für einen LP5018 (18 Kanäle, 6 Module) wäre in `src/main.cpp` `MODULES = 6`
  zu setzen — nicht getestet
