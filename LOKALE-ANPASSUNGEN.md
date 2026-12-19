# Lokale Anpassungen

Damit bei kuenftigen Updates des Projekts nichts verlorengeht, stehen hier
alle Abweichungen vom urspruenglichen Stand. Vor jedem Neupacken abgleichen.

| # | Datei | Aenderung | Warum |
|---|---|---|---|
| 1 | `platformio.ini` | `platform =` zeigt auf den pioarduino-Fork (Arduino-Core 3.x) statt auf `espressif32` | pioarduino-Setup laeuft |
| 2 | `platformio.ini` | `-DLP_I2C_ADDR=0x29` statt `0x28` | Scan ergab 0x29, ADDR0 liegt high |
| 3 | `platformio.ini` | `upload_speed = 921600`; `upload_port` auskommentiert | feste Portvorgabe nicht mehr noetig, Zeile bleibt als Notnagel stehen |
| 4 | `platformio.ini` | `-DLP_I2C_HZ=100000` statt 400000 | bei 400 kHz antwortet der OPT3001 nicht |
| 5 | `.vscode/extensions.json` | empfiehlt PlatformIO nicht mehr, sondern schliesst es aus | klassische Extension kollidiert mit pioarduino auf denselben Kommando-IDs |

## Umgebung

- VSCode mit Extension **pioarduino IDE**, klassische PlatformIO-Extension deinstalliert
- Board: LOLIN S2 Mini (ESP32-S2FN4R2), I2C auf GPIO33/GPIO35
- Traegerplatine ist die HMI-Platine einer Elli Pro Wallbox (EVBox "ACWB HMI",
  6906-2001-6100), mit NFC-Antenne und 8 RGB-LEDs. Ziel: Platine weiternutzen,
  dahinter neue WARP4-Hardware von Tinkerforge.
- LP5024 auf 0x29 steuert alle 8 LEDs, bestaetigt.
- 0x3C ist KEIN eigener Baustein, sondern eine Zweitadresse desselben
  LP5024 auf 0x29 (nachgewiesen: OUT-Register aendern sich im Regenbogenlauf
  mit). Vermutlich kein originaler TI-Chip, sondern ein registerkompatibler
  Zweithersteller - der antwortet auch nicht auf Broadcast 0x0C.
- 0x44 ist ein **OPT3001** Umgebungslichtsensor (Hersteller-ID 0x5449 "TI",
  Device-ID 0x3001), sitzt hinter der transparenten Gehaeuseaussparung.
  Nur bei 100 kHz Bustakt ansprechbar.

## PWM-Messung am EVSE Front Connector

Abgriff an P108 der EVSE-v4-Platine, **ohne angeschlossene LEDs**:

| P108 | Funktion | ESP32-S2 Mini |
|---|---|---|
| 1 | 5V der Platine | **nicht anschliessen** |
| 2 | Kathode rot (R117 150R, Q101) | GPIO1, dazu 10k nach 3V3 |
| 3 | Kathode gruen (R149 100R, Q104) | GPIO2, dazu 10k nach 3V3 |
| 4 | Kathode blau (R151 100R, Q106) | GPIO3, dazu 10k nach 3V3 |
| 5 | Taster-Eingang | nicht anschliessen |
| 6 | GND | GND |

Ohne LED ist der Knoten bei ausgeschaltetem MOSFET offen, der Pull-up
definiert den Pegel. Signal ist INVERTIERT: LED an = LOW.

## LED-Gruppen (Bestueckung der HMI-Platine)

| Gruppe   | Module      | Quelle                       |
|----------|-------------|------------------------------|
| L_Charge | LED7 + LED0 | PWM vom Front Connector      |
| L_Car    | LED5 + LED1 | MQTT                         |
| L_Home   | LED6 + LED2 | MQTT                         |
| L_RFID   | LED3 + LED4 | GPIO-Eingang, weiss/blau blinkend |

## Geloeste Fallstricke (nicht wieder einbauen)

- MAC nur ueber `esp_read_mac()` lesen, nicht ueber `WiFi.macAddress()` --
  letzteres liefert vor dem Start des WLAN-Stacks Nullen.
- `WiFi.setHostname()` gehoert NACH `WiFi.mode()` und VOR `WiFi.begin()`,
  sonst greift der Name beim DHCP nicht.

## Verdrahtung RFID (Stufe 5)

- WARP4-RFID-Ausgang -> GPIO5, Open Collector 3,3 V (Low = aktiv)
- zusaetzlicher 10k Pull-up nach 3V3 empfohlen
- GPIO laesst sich in der Weboberflaeche unter "Anzeige" aendern (Neustart noetig)

## Diagnose bei Haengern und Startproblemen

- Startprotokoll: `B` auf der Konsole oder Statusseite. Zeigt die letzten
  16 Neustartgruende, ueberlebt Stromausfall und Werksreset.
- Steigt der Startzaehler nach einem Fehlversuch NICHT, kam gar kein Strom an.
- Lauter BROWN = Versorgung bricht unter Last ein.


- Onboard-LED GPIO15: Herzschlag alle 3 s = loop() laeuft. Steht er, haengt es.
- Dauerlicht = haengt noch in setup().
- Grund des letzten Neustarts: Startlog, Statusseite, `v` oder `B`.
  "Task-Watchdog" = Haenger, "Brownout" = Netzteil/Verkabelung pruefen.

## Offene Punkte

- ADDR0 nachmessen: sauber VCC oder nur Leckstrom-High?
- Kennlinie der Umgebungslicht-Kopplung nach Praxistest anpassen
  (`kDefaultCurve` in `src/auto_brightness.cpp`)
- Zweiter Sechspoler rechts ("UL26") weiterhin unbekannt, haengt offenbar
  nicht am I2C-Bus
- PWM-Frequenz der EVSE-LED-Ausgaenge messen (`m`), danach entscheiden, ob
  ein RC-Tiefpass + ADC noetig ist oder die digitale Messung reicht

## Robustheit gegen Stoerungen auf dem I2C-Bus (Dez. 2026)

Drei Massnahmen, nachdem sich zeigte, dass alle Neustarts `ESP_RST_POWERON`
waren, die Versorgung also komplett wegbrach:

1. **Bus-Recovery** (`I2CExplorer::recoverBus`): wird vor jedem `Wire.begin()`
   aufgerufen. Bricht die Versorgung mitten in einer Uebertragung weg, haelt
   der Slave danach SDA auf Masse und der Bus ist tot -- ein Neustart des
   ESP32 allein hilft nicht, weil er den Slave nicht zuruecksetzt. Neun Takte
   auf SCL plus STOP befreien ihn.
2. **Selbstheilung** (`i2cHealthTick`): prueft alle 5 s, ob der LP5024 noch
   antwortet. Nach drei Fehlschlaegen in Folge wird der Bus befreit und der
   Chip neu aufgesetzt, inklusive der abhaengigen Module. Damit entfaellt das
   manuelle `s` + `i`, das in einer verbauten Wallbox ohnehin ausfaellt.
3. **Sanftanlauf** (`softStartTick`): Starthelligkeit 48 statt 255, Freigabe
   erst wenn das WLAN steht oder nach 8 s. WLAN-Scan und Anmeldung sind der
   stromhungrigste Moment; die LED-Spitze faellt jetzt nicht mehr hinein.

Nicht wieder einbauen: ein Stuetzkondensator hilft hier nicht, sondern erhoeht
den Einschaltstrom und damit genau das Problem.
