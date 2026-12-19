# LP5024 Testprojekt für LOLIN S2 Mini (ESP32-S2)

> Das Zielbild — HMI-Platine als Anzeigeeinheit für eine WARP4 — steht in
> **[KONZEPT.md](KONZEPT.md)**: Architektur, MQTT-Schema, Weboberfläche,
> Umsetzung in Stufen.

Testfirmware für den TI **LP5024** (24 Konstantstromkanäle = 8 RGB-Module) an einem
ESP32-S2 Mini. Enthält einen eigenständigen Treiber unter `lib/LP5024/` und ein
Testprogramm mit seriellem Menü, das alle 8 RGB-LEDs systematisch durchprüft.

## Import in VSCode

Aktive Konfiguration ist der **pioarduino-Fork** mit Arduino-Core 3.x.
Voraussetzung: die VSCode-Extension **pioarduino IDE**, und die klassische
PlatformIO-Extension darf nicht parallel installiert sein. Beide registrieren
dieselben Kommando-IDs (`platformio-ide.build`, `platformio-ide.upload`, ...);
dann scheitert eine von beiden bei der Aktivierung, und ihre Befehle fehlen
kommentarlos -- das aeussert sich als "Command platformio-ide.upload not found".

1. Ordner entpacken, in VSCode ueber *File -> Open Folder* oeffnen.
2. Beim ersten Build laedt pioarduino Toolchain und Framework (einige Minuten).
3. Upload ueber die Buttons in der Statusleiste, oder im Terminal:
   `pio run -t upload`
4. Nach dem Flashen einmal RST druecken. Das Board meldet sich danach unter
   einer anderen Portnummer -- `pio device list` zeigt die aktuellen Ports.
5. Monitor: `pio device monitor -b 115200`, dann `h` fuer die Hilfe.

Die offizielle PlatformIO-Platform liegt als auskommentiertes Environment
`s2mini_official` in der `platformio.ini` (Arduino-Core 2.0.17, funktioniert
nur mit der klassischen Extension).

Falls das Board nach dem Flashen nicht auftaucht: BOOT (GPIO0) gedrueckt
halten, kurz RST druecken, loslassen -- dann ist der ROM-Bootloader aktiv.

## Verdrahtung

| S2 Mini | LP5024 | Anmerkung |
|---|---|---|
| 3V3 | VCC | 100 nF nach GND, dicht am Chip |
| GND | GND | gemeinsame Masse nicht vergessen |
| GPIO33 | SDA | **4,7 kΩ Pullup nach 3V3** (2,2 kΩ bei 1 MHz) |
| GPIO35 | SCL | **4,7 kΩ Pullup nach 3V3** |
| 3V3 | EN | oder an einen GPIO, dann `LP_EN_PIN` setzen |
| — | ADDR0 → GND | darf nicht floaten |
| — | ADDR1 → GND | ADDR0 liegt bei dieser Platine high → Adresse **0x29** |
| — | IREF → R nach GND | setzt den Maximalstrom aller Kanäle |
| — | VCAP → 1 µF nach GND | |

LED-Anoden an VLED, Kathoden an OUT0…OUT23. Modul *n* belegt OUT(3n), OUT(3n+1),
OUT(3n+2) — der Treiber nimmt per Default die Reihenfolge R, G, B an. Andere
Verdrahtung: `lp.setColorOrder(LP5024::GRB)` o. ä. in `setup()`.

Zum IREF-Widerstand: die Kennlinie steht als Figure 6-2 im Datenblatt. IREF
offen lassen ergibt nahezu keinen Ausgangsstrom, IREF direkt auf GND aktiviert
die interne Strombegrenzung ILIM. Zusätzlich gibt es im Register
`DEVICE_CONFIG1` das Bit `Max_Current_Option`: 25,5 mA im gesamten VCC-Bereich
oder 35 mA ab VCC ≥ 3,3 V (`lp.setMaxCurrent35mA(true)`).

Adressen: 0x28 bis 0x2B je nach ADDR0/ADDR1, dazu die Broadcast-Adresse 0x0C,
über die sich mehrere LP50xx gleichzeitig beschreiben lassen.

## Bedienung

| Taste | Test |
|---|---|
| `h` | Hilfe |
| `s` | I²C-Bus scannen |
| `r` | alle relevanten Register auslesen und dekodiert ausgeben |
| `i` | Chip zurücksetzen und neu initialisieren |
| `1` | **Kanaltest** — OUT0…OUT23 einzeln, findet Verdrahtungs- und Lötfehler |
| `2` | **Modultest** — jede LED rot / grün / blau / weiß |
| `3` | **Dimmrampe** — `LEDx_BRIGHTNESS` 0…255, Farbregister bleiben konstant |
| `4` | **Bank-Atmen** — alle 8 Module gemeinsam über ein einziges Register |
| `5` | **Regenbogen** — Farbverlauf über alle Module |
| `6` | **Log vs. Linear** — dieselbe Rampe mit beiden Kennlinien |
| `7` | alles auf 100 %, um die Stromaufnahme zu messen |
| `a` | alle Tests nacheinander |
| `l` | Regenbogen-Dauerlauf an/aus (nicht blockierend) |
| `0` | alles aus |
| `+` / `-` | Testhelligkeit ändern |
| `p` | **I²C-Explorer** — alle fremden Bausteine am Bus identifizieren |
| `d` | Registerdump einer beliebigen Adresse (0x00…0xFF) |
| `w` | Rohlesen ohne Registerzeiger |
| `x` | Lesearten an einer Adresse durchprobieren |
| `y` | 16-Bit-Registerdump |
| `c` | **OPT3001** — Zustand und Konfiguration anzeigen |
| `e` | Einzelmessung (800 ms) |
| `o` | fortlaufende Helligkeitsanzeige mit Balken |
| `u` | **Live-Demo** — LED-Helligkeit folgt dem Umgebungslicht |
| `t` | Kopplung für die Testroutinen an/aus |
| `g` | **Gruppentest** — L_Charge / L_Car / L_Home / L_RFID |
| `z` | Zustand der LED-Gruppen anzeigen |
| `v` | **Netz- und Konfigurationsinfo** |
| `f` | Konfigurationsportal (Access Point) starten |
| `j` | L_Car/L_Home ohne MQTT testen (grün bzw. magenta blinkend, 20 s) |
| `k` | **Ladezustandsspiegelung** — Zustand anzeigen |
| `q` | Spiegelung an/aus |
| `L` | `Log_Scale_EN` im LP5024 umschalten |
| `R` | **RFID-Eingang** - Zustand anzeigen |
| `T` | RFID-Anzeige 10 s erzwingen (Test ohne WARP4) |
| `B` | **Onboard-LED** - Zustand und Watchdog anzeigen |
| `N` | Onboard-LED an/aus |
| `S` | Startprotokoll leeren |
| `O` | Onboard-LED: Selbsttest (HIGH / LOW / Blinken) |
| `m` | **PWM-Messung** — Duty und Frequenz aller drei Kanäle |
| `b` | Blinkmuster über 5 s analysieren |
| `n` | laufende Anzeige der Tastgrade |

Sinnvolle Reihenfolge bei einer frischen Platine: `s` → `r` → `1` → `2`.
Test 1 ist der wichtigste, weil er jeden Kanal einzeln anspricht und dir zeigt,
ob OUT-Nummer und tatsächlich leuchtende LED zusammenpassen.

## Konfiguration

Alles zentral in der `platformio.ini` unter `build_flags`:

```ini
-DLP_SDA_PIN=33
-DLP_SCL_PIN=35
-DLP_I2C_HZ=400000
-DLP_I2C_ADDR=0x29
-DLP_EN_PIN=-1
```

`upload_port` ist auskommentiert; die Autoerkennung greift normalerweise.
Wenn der Upload den Port nicht findet, die Zeile wieder aktivieren — `pio
device list` zeigt die aktuellen Nummern.

Für einen LP5018 (18 Kanäle, 6 Module) in `src/main.cpp` `MODULES = 6` setzen.

## Was der Chip in Hardware macht

Du schreibst nur Bytes, das Timing macht der LP5024 selbst:

- 12 Bit PWM bei 29 kHz pro Kanal (9 Bit echte Auflösung + 3 Bit Dithering,
  abschaltbar über `PWM_Dithering_EN` → dann 9 Bit)
- pro Kanal ein 8-Bit-Farbregister, pro RGB-Modul ein 8-Bit-Helligkeitsregister
- wahlweise logarithmische oder lineare Helligkeitskennlinie
- 3-Phasen-PWM-Shifting, versetzt die Einschaltmomente und senkt die Stromspitzen
- Bank-Modus: drei Farbregister plus ein Helligkeitsregister steuern beliebig
  viele Module gleichzeitig — ein Fade über alle 8 LEDs kostet ein Byte pro Schritt
- Power-Save: unter 10 µA, wenn alle Kanäle länger als 30 ms aus sind

## Fehlersuche

**Scan findet nichts.** Pullups fehlen — die internen des ESP32 reichen für I²C
nicht aus. Sonst: EN liegt nicht auf High, ADDR-Pins floaten, oder GND ist nicht
gemeinsam.

**Chip antwortet, aber nichts leuchtet.** Meist `Chip_EN` nicht gesetzt (Register
`r` prüfen), `LED_Global_Off` gesetzt, `LEDx_BRIGHTNESS` auf 0, oder IREF offen.
Wenn du eine Common-Cathode-LED verwendet hast, funktioniert das grundsätzlich
nicht — der LP5024 sinkt Strom, die Anoden müssen an VLED.

**Falsche Farben.** `setColorOrder()` anpassen, siehe oben.

**Bank-Test tut nichts an einzelnen LEDs.** Sobald ein Modul in `LED_CONFIG0`
freigeschaltet ist, ignoriert es sein eigenes Farb- und Helligkeitsregister
vollständig. Test 4 setzt die Maske am Ende wieder auf 0.

Datenblatt: <https://www.ti.com/lit/ds/symlink/lp5024.pdf> (SLVSEB8C)

**`MissingPackageManifestError` beim Build.** Entweder ist ein
pioarduino-Environment aktiv, ohne dass die pioarduino-IDE-Extension
installiert ist (siehe oben), oder ein Proxy hat den Download abgefangen und
statt der ZIP eine HTML-Seite geliefert. Im zweiten Fall hilft:
PlatformIO-Cache leeren (`%USERPROFILE%\.platformio\.cache` loeschen) und den
halb heruntergeladenen Platform-Ordner unter `%USERPROFILE%\.platformio\platforms\`
mit entfernen, danach neu bauen.

## Fremde Bausteine am Bus identifizieren

`p` klopft bei jeder gefundenen Adresse die bekannten ID-Register ab —
Hersteller- und Device-ID bei TI-Sensoren, CRC-geprüfte Statusabfragen bei
Sensirion, die klassischen WHO_AM_I-Register bei Bosch und Invensense — und
nennt sonst die üblichen Kandidaten für die Adresse.

`d` liest alle 256 Register einer Adresse und zeigt sie als Hexdump. Das
verrät auch dann etwas, wenn keine ID passt: liefern alle 256 Register
denselben Wert, hat der Baustein gar keinen Registerzeiger (typisch für
I/O-Expander wie den PCF8574A), und antwortet er auf keinen Lesezugriff, ist
es vermutlich ein reines Schreibziel wie ein Displaycontroller.

`w` liest ohne vorherigen Registerzeiger, was kommandobasierte Bausteine
brauchen.

`x` probiert alle gängigen Zugriffsarten an einer Adresse durch — Repeated
Start gegen STOP zwischen Zeiger und Lesen, ein oder zwei Byte, mit und ohne
Wartezeit, dazu Lesen ganz ohne Zeiger. Damit findest du Bausteine, die sich
dem Standardzugriff verweigern: antwortet nur die 2-Byte-Variante, hat der
Chip 16-Bit-Register; geht nur „ohne Zeiger", ist er kommandobasiert.

`y` dumpt dieselben 256 Registeradressen als 16-Bit-Wörter statt als
Einzelbytes — für Sensoren wie den OPT3001 oder TMP117.

Alle drei Befehle arbeiten **ausschließlich lesend**. Ein Schreibzugriff auf
ein unbekanntes Bauteil kann Ausgänge schalten oder Kalibrierdaten
überschreiben, deshalb tut der Explorer das nicht.

**`PermissionError [WinError 5/32]` beim Installieren der Toolchain.** Eine
Datei im Toolchain-Verzeichnis ist noch von einem anderen Prozess gehalten --
meist ein haengengebliebener `xtensa-esp-elf-gdb`, die C/C++-Extension von
VSCode, die das Verzeichnis indiziert, oder ein Virenscanner, der frisch
entpackte `.exe`-Dateien prueft. Siehe Abschnitt unten.

**`Unable to resolve configuration with compilerPath`.** Folgefehler, keine
eigene Ursache: die C/C++-Extension findet `xtensa-esp32s2-elf-gcc.exe` nicht,
weil die Toolchain-Installation abgebrochen ist. Verschwindet, sobald der Build
einmal sauber durchlaeuft.

**`Command platformio-ide.upload not found`.** Die Extension ist nicht fertig
aktiviert. Entweder sind beide Extensions installiert (Kollision auf denselben
Kommando-IDs), oder die Aktivierung bricht beim Aufloesen der Platform ab.
Diagnose ueber die Kommandopalette: *Developer: Show Running Extensions*, und
im Output-Panel den Kanal `Log (Extension Host)`.

## Toolchain-Installation haengt (Windows)

Wenn `idf_tools.py installation failed` mit `PermissionError` kommt, haelt ein
Prozess Dateien offen. In dieser Reihenfolge:

1. **Alle VSCode-Fenster schliessen.** Die C/C++-Extension indiziert das
   Toolchain-Verzeichnis und haelt dabei Handles offen.
2. Haengengebliebene Prozesse beenden, in PowerShell:

   ```powershell
   Get-Process | Where-Object { $_.Path -like "$env:USERPROFILE\.platformio\*" } |
       Stop-Process -Force
   ```

3. Die halb installierten Verzeichnisse loeschen:

   ```powershell
   Remove-Item -Recurse -Force "$env:USERPROFILE\.platformio\tools\toolchain-xtensa-esp-elf*"
   Remove-Item -Recurse -Force "$env:USERPROFILE\.platformio\tools\tool-xtensa-esp-elf-gdb*"
   Remove-Item -Recurse -Force "$env:USERPROFILE\.platformio\packages\toolchain-xtensa-esp-elf*"
   ```

4. Den Build **ausserhalb von VSCode** anstossen, in einer normalen PowerShell:

   ```powershell
   & "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe" run -e s2mini
   ```

   So kann keine Extension dazwischenfunken, waehrend entpackt wird.

Bleibt es dabei, ist meist der Virenscanner die Ursache: er oeffnet jede frisch
entpackte `.exe`, waehrend das Installationsskript den Ordner schon umbenennen
will. Abhilfe ist eine Ausnahme fuer `%USERPROFILE%\.platformio`, die auf
verwalteten Rechnern in der Regel die IT setzen muss.

## PWM-Messung am EVSE Front Connector

Misst Tastgrad, Frequenz und Blinkmuster der drei LED-Ausgänge an P108 der
EVSE-v4-Platine — rein digital, ohne Analogbeschaltung.

Verdrahtung ohne angeschlossene LEDs: P108 Pin 2/3/4 auf GPIO1/2/3, Pin 6 auf
GND, und je ein 10-kΩ-Pull-up von GPIO nach **3V3 des ESP32** (nicht nach den
5 V der Platine). Pin 1 und Pin 5 bleiben frei.

Ohne LED ist der Knoten offen, sobald der MOSFET sperrt — der Pull-up gibt ihm
den High-Pegel. Bei leitendem MOSFET zieht der 150-Ω- bzw. 100-Ω-Vorwiderstand
gegen Masse, es bleiben rund 50 mV. **Das Signal ist damit invertiert:
LED an = LOW.** Alle Duty-Angaben des Moduls beziehen sich auf den
Einschaltanteil der LED, nicht auf den Pegel am Pin.

`m` misst in einem 20-ms-Fenster durch schnelles Pollen und zählt dabei
LOW-Samples und Flanken — daraus fallen Tastgrad und Frequenz in einem
Durchgang an. Die Ausgabe nennt auch die Anzahl der Samples: liegt die nicht
deutlich über dem Zehnfachen der Flankenzahl, wird untersampelt und die
Frequenzangabe ist unbrauchbar. Ab etwa 20 kHz PWM ist die Grenze erreicht.

`b` beobachtet 5 s lang in 20-ms-Schritten, ermittelt den Plateau-Tastgrad und
daraus die Ein- und Aus-Phasen des Blinkmusters.

`n` zeigt die Tastgrade fortlaufend an, bis eine Taste kommt.

**Sicherheit:** die EVSE-Platine hat einen Netzteilbereich. Verdrahte nur im
spannungsfreien Zustand, und versorge den ESP32 bei Messungen unter Spannung
aus einer Powerbank statt aus dem Laptop.

## Lichtsensor OPT3001

Auf der HMI-Platine sitzt hinter der transparenten Gehäuseaussparung ein
**TI OPT3001** auf Adresse 0x44, bestätigt über Hersteller-ID 0x5449 („TI")
und Device-ID 0x3001. Der Treiber liegt in `lib/OPT3001/`.

Zwei Eigenheiten dieses Bausteins:

Er hat **ausschließlich 16-Bit-Register**. Ein Lesezugriff über ein einzelnes
Byte wird mit NACK quittiert, weshalb der Byte-Registerdump (`d`) an ihm
scheitert und nur `y` ein Bild liefert. Außerdem dekodiert er nur die unteren
vier Adressbits, der Registersatz wiederholt sich also alle 16 Adressen.

Nach dem Einschalten steht er im **Shutdown** — `CONFIG` hat dann den
Reset-Wert 0xC810 und das Ergebnisregister bleibt 0. Erst `e` oder `o` weckt
ihn auf.

Der Messwert kommt als Gleitkommaformat: die oberen vier Bits sind der
Exponent, die unteren zwölf die Mantisse, und es gilt
`lux = 0,01 × 2^Exponent × Mantisse`. Damit deckt der Sensor 0,01 lx bis
83 000 lx ab, bei automatischer Bereichswahl.

`e` macht eine Einzelmessung mit 800 ms Wandlungszeit (das rauschärmere
Fenster) und schaltet danach nicht zurück. `o` läuft mit 100 ms im
Dauerbetrieb, zeigt einen logarithmischen Balken und legt den Sensor am Ende
wieder schlafen.

## Umgebungslicht-Kopplung

`src/auto_brightness.*` bildet den Lux-Wert des OPT3001 auf einen Wert für
`BANK_BRIGHTNESS` bzw. `LEDx_BRIGHTNESS` des LP5024 ab. Drei Bausteine:

**Kennlinie.** Sieben Stützstellen von 0,5 lx bis 20 000 lx, dazwischen wird
im Logarithmus der Beleuchtungsstärke interpoliert. Das Auge empfindet
Helligkeit logarithmisch; eine lineare Abbildung wäre unbrauchbar, weil die
LEDs zwischen dunklem Raum und Tageslicht über vier Dekaden regeln müssen.

**Totband.** Erst wenn der Zielwert um mehr als 6 Zählschritte abweicht,
beginnt eine Nachführung. Ohne das pumpt die Beleuchtung bei jedem Schatten.

**Nachlauf.** Danach wandert der Wert um höchstens 4 Schritte je Regeltakt zum
Ziel, der Übergang wird also sichtbar weich statt sprunghaft.

Anpassen lässt sich das über `AutoBrightness::setCurve()`, `setDeadband()` und
`setSlew()`; die Standardkurve steht als `kDefaultCurve` am Anfang von
`auto_brightness.cpp`.

`u` ist die Live-Demo: alle acht Module laufen weiß im Bank-Modus, die
Helligkeit folgt dem Sensor, und die Konsole zeigt Lux, Balken und den
aktuellen Helligkeitswert. Zum Ausprobieren mit einer Taschenlampe.

`t` schaltet die Kopplung dauerhaft ein. Dann wird `testBrightness` im
Hintergrund nachgeregelt, und alle LED-Tests übernehmen die geregelte
Helligkeit. `+` und `-` schalten die Kopplung wieder ab, damit eine manuelle
Vorgabe nicht sofort überschrieben wird.

**Zur Wechselwirkung mit Log_Scale_EN:** der LP5024 legt per Default noch eine
eigene logarithmische Kennlinie auf das Helligkeitsregister. Wirkt die Regelung
unten herum zu aggressiv, entweder die Kurve abflachen oder mit
`lp.setLogScale(false)` auf lineare Registerkennlinie umstellen.

## LED-Gruppen der HMI-Platine

Die acht RGB-Module bilden paarweise vier Anzeigen:

| Gruppe | Module | Quelle |
|---|---|---|
| L_Charge | LED7 + LED0 | PWM vom Front Connector |
| L_Car | LED5 + LED1 | MQTT |
| L_Home | LED6 + LED2 | MQTT |
| L_RFID | LED3 + LED4 | GPIO-Eingang |

`src/led_groups.*` kapselt das: der Rest der Firmware setzt Farben pro Gruppe,
nie pro Modul. Farbe (`OUTx_COLOR`) und Helligkeit (`LEDx_BRIGHTNESS`) sind im
LP5024 getrennte Registersätze — die Gruppen schreiben nur die Farbe, die
Umgebungslichtregelung nur die Helligkeit, beide stören sich nicht.

`g` schaltet jede Gruppe durch Rot, Grün, Blau und Weiß. Jede Gruppe muss
dabei an zwei Stellen gleichzeitig leuchten; tut sie das nicht, stimmt die
Modulzuordnung nicht.

## Stufe 1: Netzwerk, Weboberfläche, OTA

### Erster Start

Ohne hinterlegte Zugangsdaten öffnet der ESP32 einen offenen Access Point
**WARP-HMI-XXXXXX** (XXXXXX = letzte drei MAC-Bytes). Verbinden, das Captive
Portal öffnet sich von selbst, sonst `http://192.168.4.1/` aufrufen. Dort Netz
auswählen, Passwort eingeben, speichern — das Gerät verbindet sich und der
Access Point verschwindet.

Danach ist es unter **`http://warp-hmi-xxxxxx.local/`** erreichbar und meldet
sich beim DHCP-Server unter demselben Namen. Der
Hostname enthält die MAC-Kennung, damit mehrere Geräte im selben Netz
kollisionsfrei laufen; ein eigener Name lässt sich in der WLAN-Seite setzen.

### Selbstheilung

Die Verbindungslogik läuft nicht-blockierend und steuert ihre Wiederholungen
selbst. Bricht das WLAN weg, wird mit ansteigender Wartezeit (5 s bis 60 s)
neu verbunden. Im Portalbetrieb versucht der ESP32 alle drei Minuten im
Hintergrund, doch ins konfigurierte Netz zu kommen — nach einem Routerausfall
kommt die Wallbox also von allein zurück, ohne dass jemand das Gehäuse öffnet.

### Betriebszustände auf den LEDs

Sobald die Platine verbaut ist, sind die LEDs die einzige Rückmeldung ohne
Werkzeug. `src/status_led.*` zeigt den Zustand auf **L_Home** an:

| Anzeige | Bedeutung |
|---|---|
| magenta, langsam pulsierend | Start |
| gelb, 2 Hz | verbindet sich |
| blau, 1 Hz | Access Point offen, Konfiguration nötig |
| rot, langsam | keine Verbindung |
| orange, sehr langsam | kein MQTT (Stufe 3) |
| weiß, schnell | Firmware-Update läuft |
| aus | Normalbetrieb, Gruppe für MQTT freigegeben |

### Firmware-Update über die Weboberfläche

*Firmware-Update* im Menü, die Datei `firmware.bin` aus `.pio/build/s2mini/`
hochladen. Danach startet das Gerät selbst neu. Ab jetzt kommst du ohne
USB-Kabel aus — und damit ohne die Frontblende abzunehmen.

### Werksreset

Zwei Wege: über die Weboberfläche, oder den **BOOT-Taster (GPIO0) beim
Einschalten drei Sekunden gedrückt halten**. Der serielle Monitor zählt dabei
mit und bricht ab, sobald man loslässt.

### Konfigurationsspeicher

Alles liegt als ein Block im NVS, mit Magic und Version davor. Passt beides
nicht, werden die Vorgabewerte geladen statt Müll interpretiert. Die MQTT- und
Anzeigefelder sind schon angelegt, obwohl sie erst in späteren Stufen benutzt
werden — so bleibt das Layout stabil und die WLAN-Zugangsdaten überleben jeden
Ausbauschritt.

### Zwei Fallstricke, die hier gelöst sind

**Die MAC-Adresse ist beim Start noch nicht verfügbar.** `WiFi.macAddress()`
liefert Nullen, solange der WLAN-Stack nicht läuft — und der
Konfigurationsspeicher wird vorher geladen. `src/config.cpp` liest die Adresse
deshalb über `esp_read_mac()` direkt aus den eFuses, was zu jedem Zeitpunkt
funktioniert. Ohne das hieße jedes Gerät `warp-hmi-000000`.

**Der Hostname muss zwischen `mode()` und `begin()` gesetzt werden.** Bei einem
Moduswechsel legt der Core das Netzwerk-Interface neu an und verwirft einen
vorher gesetzten Hostnamen. Steht `setHostname()` davor, meldet sich das Gerät
beim DHCP-Server unter dem Vorgabenamen `esp32s2-XXXXXX`.

## Stufe 2: Status, MQTT-Konfiguration, Test im Browser

Drei neue Seiten im Menü.

**Status** zeigt die vier LED-Gruppen mit Farbfeld und RGB-Wert, die geregelte
Helligkeit, den Lux-Wert, die drei PWM-Eingänge mit Tastgrad und Frequenz,
WLAN- und MQTT-Zustand sowie Kennung, MAC, Hostname und Laufzeit.

**MQTT** speichert Server, Port, Benutzer, Passwort, Basis-Topic und die
Standard-Gültigkeit. Ein leeres Passwortfeld lässt das gespeicherte
unangetastet — sonst würde jedes Speichern es löschen. Der Client selbst kommt
in Stufe 3, die Einstellungen werden aber schon dauerhaft abgelegt.

**Test** ruft dieselben Routinen auf wie die serielle Konsole.

### Warum die Tests über einen Auftragspuffer laufen

Die Testroutinen blockieren mehrere Sekunden. Ein Test direkt im HTTP-Handler
würde die Verbindung in einen Zeitfehler laufen lassen, weil der ESP32-S2 nur
einen Kern hat und der Webserver währenddessen nichts annimmt. Deshalb merkt
der Handler den Test nur vor (`App::request()`) und antwortet sofort mit einer
Seite, die sich nach der geschätzten Dauer selbst neu lädt. Ausgeführt wird der
Test in `loop()` über `App::processJobs()`.

Die Schnittstelle dafür steht in `src/app.h` — sie ist der einzige Weg, auf dem
die Weboberfläche die Anwendungslogik anspricht.

### Lichtsensor läuft jetzt dauerhaft

Der OPT3001 bleibt im Messbetrieb (800 ms, das rauschärmere Fenster), statt
nur für Demos aufzuwachen. So sehen Statusseite und Helligkeitsregelung
denselben aktuellen Wert, und die Statusseite muss keine Einzelmessung
anstoßen, die sie 800 ms blockieren würde.

## Stufe 3: MQTT

Zwei neue Bibliotheken in der `platformio.ini`: PubSubClient und ArduinoJson.

### Eingänge

```
<Basis>/car/set     {"r":0,"g":255,"b":0}
<Basis>/home/set    {"r":255,"g":120,"b":0,"blink":500,"brightness":180,"ttl":300}
```

`blink` ist die Halbperiode in Millisekunden (0 oder fehlend = Dauerlicht).
`brightness` übersteuert die Umgebungslichtregelung **nur für diese Gruppe** —
die anderen folgen weiter dem Sensor. `ttl` ist die Gültigkeit in Sekunden;
fehlt das Feld, gilt die in der Weboberfläche hinterlegte Vorgabe.
Eine leere Nachricht oder `{"off":true}` schaltet die Gruppe dunkel; die leere
Variante löscht zugleich eine retained message im Broker.

### Ausgänge

```
<Basis>/available   "online" / "offline"     retained, mit Last Will
<Basis>/status      Sammelmeldung, retained, alle 10 s
```

Die Statusmeldung enthält den aus den PWM-Eingängen **gespiegelten
Ladezustand** (`charge` als RGB, `charge_active` bei erkanntem Blinken), die
Farben aller vier Gruppen samt Restgültigkeit, Lux, Helligkeit, RSSI, IP und
Laufzeit. Damit bekommt der Energiemanager die Anzeige der Wallbox als
zweiten, unabhängigen Kanal, ohne den WARP4 selbst abfragen zu müssen.

### Gültigkeitsdauer

Kein Beiwerk, sondern der Grund, warum das Schema so aussieht: fällt der
Energiemanager aus, zeigt die Wallbox sonst tagelang einen Zustand an, den es
nicht mehr gibt. Nach Ablauf wird die Gruppe dunkel geschaltet und die
Helligkeitsübersteuerung freigegeben.

### L_Home hat zwei Herren

Die Betriebsanzeige (kein WLAN, Portal, Update) und der MQTT-Befehl teilen
sich L_Home. Die Betriebsanzeige hat Vorrang; sobald sie in den Normalbetrieb
zurückfällt, wird der zuletzt empfangene MQTT-Zustand wiederhergestellt. Ist
ein Broker konfiguriert, aber nicht erreichbar, zeigt die Gruppe das eigene
Muster „kein MQTT" (orange, sehr langsam).

### Verbindungsverhalten

Neuversuche mit ansteigender Wartezeit von 3 bis 60 Sekunden, nur solange das
WLAN steht. Der Sendepuffer ist auf 1 kB gesetzt — die 256 Byte Vorgabe von
PubSubClient reichen für die Statusmeldung nicht. Änderungen in der
MQTT-Konfiguration wirken sofort, ohne Neustart.

### Warum `dirty` in `display.cpp` nötig ist

Die Gruppen werden nur beschrieben, wenn sich etwas geändert hat — sonst
liefe bei jedem Schleifendurchlauf ein I²C-Zugriff, hunderte Male pro Sekunde.
Die naheliegende Prüfung „hat sich die Blinkphase geändert?" reicht dafür aber
nicht: bei Dauerlicht ist die Phase immer gleich, und der allererste Aufruf
nach einem neuen Befehl fällt durch die Prüfung, ohne die Farbe je geschrieben
zu haben. Deshalb setzt `setCommand()` einen `dirty`-Merker, der genau ein
Schreiben erzwingt.

Mit `j` lässt sich der Weg vom Befehl bis zum LP5024 ohne Broker prüfen.

### Umgebungslicht-Kopplung ist ab Werk an

`Config::autoBrightness` steht auf `true`, die Regelung läuft also nach jedem
Start von allein — vorausgesetzt, der OPT3001 wurde gefunden. Ein bewusstes
Umschalten über `t` oder die Web-Testseite wird im NVS gespeichert und
überlebt den Neustart.

`+` und `-` schalten die Regelung ebenfalls ab, aber **nur für diese Sitzung**
und ohne zu speichern. Eine kurze manuelle Korrektur soll die Einstellung
nicht dauerhaft verstellen.

## Stufe 4: L_Charge spiegelt den WARP4

`src/charge_mirror.*` misst laufend den Tastgrad der drei PWM-Eingänge und gibt
ihn auf L_Charge aus. **Das Blinkmuster wird bewusst nicht dekodiert** —
Blinken, Flackern und Atmen entstehen von selbst, und die Firmware bleibt
robust gegen künftige Änderungen der WARP4-Firmware.

### CIE-Rückrechnung

Der WARP4 schreibt nicht den RGB-Wert ins PWM-Register, sondern
`led_cie1931[rgb]` — eine wahrnehmungskorrigierte Kennlinie. Um die
Originalfarbe zu treffen, wird sie hier umgekehrt, analytisch statt per
Tabelle:

```
Y  = Tastgrad (0..1)
L* = (Y <= 0.008856) ? Y * 903.3 : 116 * Y^(1/3) - 16
rgb = L* / 100 * 255
```

Stichproben gegen die Tabelle im WARP4-Quelltext: Index 1 → 28, Index 10 → 285,
Index 255 → 65535.

### `Log_Scale_EN` und die doppelte Korrektur

Der LP5024 legt per Default eine eigene logarithmische Kennlinie auf das
Register. Zusammen mit der CIE-Rückrechnung wirkt die Wahrnehmungskorrektur
dann **zweimal**, und dunkle Farben kommen zu dunkel heraus. Umschalten mit
`L` oder über die Konfiguration; die Wahl wird gespeichert. Welche Variante
besser aussieht, lässt sich nur am realen Aufbau beurteilen — probier beide
mit einem Ladevorgang, bei dem du die Originalfarbe kennst.

### Reihum messen

Gemessen wird ein Kanal je Durchlauf mit 10 ms Fenster (bei rund 1,5 kHz PWM
etwa 15 Perioden), ein voller Umlauf dauert also gut 45 ms. Ausgegeben wird
erst nach einem vollständigen Umlauf — sonst mischten sich Messungen aus
verschiedenen Blinkphasen zu einer Falschfarbe. Auf den I²C-Bus geht nur, was
sich geändert hat.

Statusseite und MQTT-Meldung greifen auf diese gepufferten Werte zu, statt
selbst zu messen. Vorher hat jeder Seitenaufbau drei 20-ms-Fenster
blockiert.

### Konfiguration überlebt Erweiterungen

Mit dieser Stufe kamen zwei Felder in die Konfiguration. Damit das nicht jedes
Mal WLAN- und MQTT-Daten löscht, liest `config.cpp` jetzt auch einen älteren,
kürzeren Block: der gemeinsame Anfang wird übernommen, neue Felder behalten
ihre Vorgabewerte. Voraussetzung ist, dass neue Felder **immer ans Ende** der
Struktur kommen.

## Stufe 5: RFID-Eingang und Nachtabsenkung

### L_RFID

`src/rfid_input.*` liest GPIO5 als **Open Collector**: der WARP4 kann nur nach
Masse ziehen, den High-Pegel stellt ein Pull-up her. Deshalb `INPUT_PULLUP`
und invertierte Auswertung - ein externer 10-kOhm-Widerstand ist zusaetzlich
sinnvoll, weil die internen mit rund 45 kOhm fuer eine Leitung im Gehaeuse
recht weich sind.

Blinken heisst hier **Farbwechsel, nicht ein und aus**. Die Gesamtperiode
betraegt 250 ms (4 Hz), wird aber nicht haelftig geteilt: Weiss laesst alle
drei Kanaele leuchten und wirkt dadurch deutlich heller als Blau, bei gleicher
Dauer nimmt das Auge fast nur Weiss wahr. Voreingestellt sind daher **20 %
weiss und 80 % blau**, einstellbar unter Anzeige. Der Eingang wird mit 30 ms
entprellt; auf den I2C-Bus geht nur der Farbwechsel selbst, nicht jeder
Schleifendurchlauf.

Nach dem Ende der erzwungenen Anzeige oder einer aktiven Phase wird die Gruppe
zuverlaessig ausgeschaltet. Der `dirty`-Merker allein reicht dafuer nicht --
er steht nach dem Blinken auf `false`, sodass der Ausschaltbefehl nie kaeme.
Deshalb verfolgt das Modul zusaetzlich, ob die Gruppe gerade etwas anzeigt.

`T` erzwingt die Anzeige zehn Sekunden lang - damit laesst sich die Gruppe
ohne angeschlossenen WARP4 pruefen. Derselbe Knopf steht auf der
Web-Testseite.

### Nachtabsenkung

`src/timekeeper.*` holt die Zeit per NTP. Die Zeitzone kommt als
POSIX-TZ-Zeichenkette statt als Stundenversatz, damit die Standardbibliothek
die Sommerzeit selbst erledigt - bei einem Geraet, das jahrelang durchlaeuft,
ist das kein Detail. Vorgabe: `CET-1CEST,M3.5.0,M10.5.0/3`.

**Ohne gueltige Zeit greift die Absenkung nicht**, statt zu raten. Das
Nachtfenster darf ueber Mitternacht gehen (22 bis 6 ist der Normalfall).

Die Lichtregelung allein reicht hier nicht: eine eingeschaltete
Aussenbeleuchtung wuerde die Wallbox sonst die halbe Nacht hell halten. Die
Absenkung ist deshalb ein harter Deckel ueber der Regelung, ebenso wie
`brightnessMin` und `brightnessMax`, die jetzt ebenfalls angewendet werden.

### Neue Seite Anzeige

Helligkeitsgrenzen, Nachtabsenkung, NTP-Server und Zeitzone, RFID-GPIO mit
Polaritaet und Blinkdauer, Spiegelung und `Log_Scale_EN` - alles in einem
Formular. Eine Aenderung des RFID-GPIO wirkt erst nach einem Neustart, das
sagt die Seite auch.

## Haenger und Neustarts

### Was ein Haenger von einem Absturz unterscheidet

Der LP5024 haelt seinen letzten Registerinhalt eigenstaendig. **Leuchten die
LEDs nach einem Ausfall weiter, haengt der ESP32 -- er stuerzt nicht ab.** Bei
einem Absturz startet das Geraet neu, und `initChip()` setzt den Chip dabei
zurueck, die LEDs gehen also aus. Diese Unterscheidung spart viel Suchzeit.

### USB-CDC blockiert ohne Gegenstelle

Der S2 Mini hat keinen Seriell-Wandler, `Serial` laeuft ueber natives USB.
Faellt der Host weg -- Laptop im Standby, Terminal geschlossen, Betrieb am
Netzteil -- blockiert ein `Serial.printf()`, bis wieder jemand liest. Ein
einziger blockierter Aufruf haelt `loop()` an: LEDs stehen, kein Webserver,
kein AP.

`Serial.setTxTimeoutMs(0)` direkt nach `Serial.begin()` verwirft Ausgaben
stattdessen. Das ist die wichtigste Zeile in diesem Abschnitt.

### Begrenzte Warteschleifen

Die interaktiven Routinen (`7`, `o`, `u`, `n`) warteten urspruenglich
**unbegrenzt** auf einen Tastendruck. Wurde eine davon ausgeloest und nie
beendet, stand die Schleife -- und Test `7` laesst dabei alle Kanaele auf
weiss stehen. Sie haben jetzt Zeitlimits von zwei bis fuenf Minuten.

### Task-Watchdog

`src/watchdog.*` meldet die Hauptschleife beim Task-Watchdog an, Zeitlimit
30 s. Kehrt `loop()` nicht zurueck, startet das Geraet neu. Die Testroutinen
duerfen laenger blockieren und melden sich zwischendurch mit `Watchdog::feed()`.

Wichtiger als der Neustart ist die Diagnose danach: der Grund des letzten
Neustarts steht im Startlog, auf der Statusseite und bei `v`. Taucht dort
**Task-Watchdog** auf, war es ein Haenger. **Unterspannung (Brownout)** deutet
dagegen auf das Netzteil oder die Verkabelung hin -- bei acht RGB-Modulen an
einem 1-A-Netzteil durchaus moeglich.

## Onboard-LED als zweite Diagnoseanzeige

`src/board_led.*` blinkt auf der blauen LED des S2 Mini (GPIO15) -- eine
Anzeige, die **unabhaengig vom LP5024** ist. Sie haengt direkt am Prozessor
und zeigt auch dann noch etwas, wenn der I2C-Bus haengt oder die HMI-Platine
nicht erreichbar ist.

| Muster | Bedeutung |
|---|---|
| alle 3 s ein Blitz von 120 ms | **Normalbetrieb (Herzschlag)** |
| Dauerlicht | Start, noch in `setup()` |
| schnelles Blinken, etwa 2 Hz | verbindet sich mit dem WLAN |
| 2x blitzen, dann Pause | Access Point offen, Konfiguration noetig |
| 3x blitzen, dann Pause | kein WLAN |
| 4x blitzen, dann Pause | kein MQTT |
| flackert | Firmware-Update laeuft |
| aus | Diagnoseblinken abgeschaltet |

Die Muster sind bewusst an der **Blinkzahl** unterscheidbar, nicht nur an der
Geschwindigkeit: zwei-, drei- oder viermal blitzen laesst sich auch aus der
Entfernung zaehlen, zwei aehnliche Blinkfrequenzen nicht.

### Der Herzschlag ist der wichtigste Zustand

Im Normalbetrieb blitzt die LED alle drei Sekunden kurz auf. Das sieht nach
Beiwerk aus, ist aber die nuetzlichste Anzeige im ganzen Projekt: der Blitz
kommt aus `loop()`. **Bleibt er stehen, haengt die Firmware** -- und das
siehst du ohne Serial, ohne Netzwerk und ohne das Gehaeuse zu oeffnen.

Bleibt die LED dagegen dauerhaft an, steckt das Geraet noch in `setup()`,
haengt also beim Initialisieren von I2C, WLAN oder Dateisystem.

Einstellbar unter Anzeige: abschalten, anderer GPIO, invertierte Polaritaet
fuer Boards, deren LED gegen 3V3 haengt. Eine Aenderung des GPIO wirkt erst
nach einem Neustart.

### Wenn die LED gar nicht leuchtet

`O` auf der Konsole steuert den Pin direkt an, an Muster und Konfiguration
vorbei: zwei Sekunden HIGH, zwei Sekunden LOW, dann schnelles Blinken. Daraus
laesst sich ablesen, woran es liegt:

| Beobachtung | Ursache |
|---|---|
| bei HIGH an | alles richtig, `boardLedInvert` aus lassen |
| bei LOW an | LED haengt gegen 3V3 -> unter Anzeige "invertiert" setzen |
| nur das Blinken sichtbar | Pin stimmt, Polaritaet unklar |
| gar nichts | falscher GPIO oder LED defekt |

Beim LOLIN S2 Mini ist GPIO15 richtig: die Variant-Datei des Arduino-Cores
definiert `LED_BUILTIN = 15`.

Der Herzschlag war anfangs auf 40 ms eingestellt und damit bei Tageslicht
praktisch unsichtbar -- 1,3 % Einschaltdauer. Jetzt sind es 120 ms.

## Startprotokoll: Diagnose ohne seriellen Monitor

Am Netzteil gibt es keinen USB-Host und damit keine serielle Ausgabe. Deshalb
schreibt `src/watchdog.*` bei jedem Start den Neustartgrund ins NVS -- die
letzten 16 Starts, in einem eigenen Namespace, der einen Werksreset
ueberlebt. Nach dem Wiederanschliessen am Rechner oder ueber die Statusseite
steht dort, was in der Zwischenzeit passiert ist.

Die Konsole zeigt den Verlauf beim Start und mit `B`:

```
[wdt] Start Nr. 47, Grund: Unterspannung
[wdt] bisherige Starts: BROWN BROWN BROWN BROWN PWR SW PWR
[wdt] ALLE letzten Starts waren Unterspannung: die Stromversorgung
      bricht unter Last ein.
```

So liest sich das Ergebnis:

| Verlauf | Bedeutung |
|---|---|
| lauter `BROWN` | Versorgung bricht unter Last ein -- Netzteil, Kabel, Strombedarf |
| lauter `PWR`, Zaehler steigt | Versorgung setzt immer wieder ganz aus -- Wackelkontakt, Netzteil schaltet ab |
| `PANIC` oder `TWDT` | Softwarefehler, kein Stromproblem |
| Zaehler steigt gar nicht | Das Geraet startet nicht einmal -- keine Spannung am Board |

Der letzte Fall ist der wichtigste: **steigt der Startzaehler nach einem
Fehlversuch nicht, kam gar kein Strom an.** Dann liegt es nicht an der
Firmware.

`S` leert das Protokoll, damit ein neuer Versuch sauber anfaengt.

### WLAN-Sendeleistung als Gegenmassnahme

Die Sendespitzen sind die groesste Einzellast des ESP32. Zeigt das Protokoll
Unterspannung, laesst sich die Leistung unter Anzeige begrenzen (8 bis
19 dBm, 0 = voll). Das senkt die Spitzen deutlich und kostet im Haus meist
nur wenig Reichweite. Es ist eine Linderung, keine Loesung -- die Versorgung
bleibt zu schwach.

### Werksreset braucht jetzt ein Loslassen

`checkFactoryReset()` loescht die Konfiguration erst, wenn GPIO0 nach den drei
Sekunden wieder hochgeht. Ein echter Tastendruck endet; eine dauerhaft auf
Masse liegende Leitung nicht. Ohne diese Pruefung wuerde ein Verdrahtungs-
fehler oder eine Einstreuung im Gehaeuse bei jedem Start stillschweigend die
WLAN-Zugangsdaten wegwerfen -- und das sieht von aussen aus wie "startet
nicht und ist nicht im WLAN".

## Entwicklung mit Git und GitHub

### Warum der CI-Build pioarduino installiert, nicht platformio

`.github/workflows/build.yml` baut bei jedem Push. Entscheidend ist eine
Zeile: installiert wird **`pioarduino`**, nicht `platformio`. Das Projekt
nutzt die pioarduino-Platform, und der klassische PlatformIO-Core kommt mit
deren ZIP-Layout nicht zurecht -- er bricht mit
`MissingPackageManifestError` ab, genau wie lokal. Wer den Workflow spaeter
anpasst, sollte diese Zeile in Ruhe lassen.

### Fertige Firmware ohne lokalen Build

Jeder gruene Lauf legt `firmware.bin` und `firmware.elf` als Artefakt ab,
30 Tage lang. Damit laeuft der Weg zum Geraet ganz ohne USB-Kabel:

1. Aenderung pushen
2. unter *Actions* den Lauf abwarten
3. Artefakt `firmware-<sha>` herunterladen und entpacken
4. `firmware.bin` ueber *Firmware-Update* in der Weboberflaeche einspielen

Die `.elf` wird gebraucht, falls im seriellen Monitor ein Stacktrace
auftaucht -- der Exception-Decoder loest damit die Adressen auf. Sie gehoert
zum selben Build wie die `.bin`, deshalb liegen beide zusammen im Artefakt.

### Was nicht ins Repository gehoert

Die `.gitignore` haelt `.pio/` und die generierten VSCode-Dateien drausssen.
WLAN- und MQTT-Zugangsdaten stehen nirgends im Quellcode -- sie liegen zur
Laufzeit im NVS des Geraets und werden ueber die Weboberflaeche gesetzt. Das
sollte so bleiben: nichts davon fest in `config.h` eintragen, auch nicht zum
Ausprobieren.

## Welcher Firmware-Stand laeuft gerade?

Nach einem OTA-Update bleibt sonst offen, ob der neue Stand wirklich
uebernommen wurde -- ein fehlgeschlagener Upload faellt erst auf, wenn eine
erwartete Funktion fehlt. `scripts/version.py` baut die Git-Kennung deshalb
beim Kompilieren als Makros in die Firmware ein.

Sie steht an vier Stellen:

| Ort | Anzeige |
|---|---|
| Startlog auf der Konsole | direkt im Banner, noch vor der I2C-Zeile |
| Konsole `v` | vollstaendig mit Branch und Bauzeit |
| **Fusszeile jeder Webseite** | kurz, z. B. `6adac39 (main)` |
| Seite *Firmware-Update* | der laufende Stand ueber dem Formular |
| MQTT `<Basis>/status` | Feld `fw` |

Dass die Kennung in der **Fusszeile jeder Seite** steht, ist Absicht: so
siehst du sie auf der Update-Seite selbst. Steht nach dem Hochladen dieselbe
Kennung wie vorher, wurde die Datei nicht uebernommen.

Ein **Pluszeichen** hinter der Kennung (`6adac39+`) heisst: beim Bauen lagen
nicht eingecheckte Aenderungen vor. Ohne diese Markierung sieht ein lokaler
Testbuild aus wie der saubere Stand aus dem Repository.

Ohne Git oder ohne das Skript steht dort `unbekannt`; die Bauzeit kommt dann
aus `__DATE__`/`__TIME__`.

## OTA-Update startet das Geraet in einer Schleife neu

**Symptom:** waehrend oder nach dem Hochladen der Firmware ueber die
Weboberflaeche startet das Board immer wieder neu, am USB sieht man
connect/disconnect im Wechsel.

**Ursache:** der gesamte Upload laeuft in EINEM `handleClient()`-Aufruf.
Solange er laeuft, kommt `loop()` nie dran -- und damit auch
`Watchdog::feed()` nicht. Nach 30 s schlaegt der Watchdog zu und startet das
Geraet mitten im Flash-Schreiben neu. Die Zielpartition bleibt halb
beschrieben zurueck, und das Geraet haengt in der Neustartschleife.

**Behoben** durch `Watchdog::feed()` in jedem Schreibblock von
`handleUpdateUpload()`. Dazu flackert die Onboard-LED im Takt der
Datenbloecke, damit waehrend des sonst reglosen Uploads ein Lebenszeichen zu
sehen ist.

**Erholung aus der Schleife:** der Arduino-Core aktiviert kein automatisches
Zurueckrollen auf die alte Partition. Ein halb geschriebenes Update laesst
sich nur ueber USB reparieren: BOOT-Taster (GPIO0) gedrueckt halten, kurz RST
druecken, loslassen, dann `pio run -t upload`.

## Onboard-LED bleibt dunkel, obwohl der Selbsttest leuchtet

Dann ist die Hardware in Ordnung und nur das Diagnoseblinken abgeschaltet:
`tick()` prueft `Cfg::get().boardLed`, der Selbsttest `O` geht daran vorbei.

`N` schaltet die Anzeige um **und speichert das dauerhaft** -- ein Tastendruck
beim Ausprobieren reicht also. `B` zeigt den Zustand, und beim Start steht es
auch im Log.

## Neustartschleife, sobald die HMI-Platine beim Start dranhaengt

**Symptom:** mit angeschlossener Platine startet das Geraet immer wieder neu.
Steckt man sie erst nach dem Start an und drueckt `s` und `i`, laeuft alles.

Dafuer gibt es zwei Ursachen, und das Startprotokoll (`B`) unterscheidet sie:

### Verlauf zeigt `TWDT` -- Watchdog waehrend des Starts

Der Watchdog wird in `setup()` registriert, aber sonst nur in `loop()`
gefuettert. Mit angeschlossener Platine dauert der Start deutlich laenger:
der I2C-Scan geht ueber 126 Adressen, und jede unbelegte laeuft in einen
Timeout. Dazu Chip- und Sensorinitialisierung. Ueberschreitet das die 30 s,
startet der Watchdog mitten im Startvorgang neu -- immer wieder.

**Behoben** durch `Watchdog::feed()` an jedem Abschnitt von `setup()` und
alle 16 Adressen im Scan.

### Verlauf zeigt `BROWN` -- Unterspannung

Dann zieht die Platine beim Einschalten mehr Strom, als die Versorgung
liefern kann. Das passt zum Symptom: steckt man sie erst nach dem Start an,
faellt der Einschaltstrom nicht mit dem Hochlauf des ESP32 zusammen.

Gegenmassnahmen: kraeftigeres Netzteil, kuerzeres oder dickeres Kabel,
Stuetzkondensator an der Platine, und die Sendeleistung unter Anzeige
begrenzen.

### So liest du es aus

Ohne Platine starten (dann laeuft es), `B` druecken. Der Verlauf zeigt die
letzten 16 Starts -- die gescheiterten Versuche stehen mit drin, weil das
Protokoll im NVS liegt und einen Stromausfall uebersteht.
