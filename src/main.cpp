// ---------------------------------------------------------------------------
// LP5024 Testprogramm  --  LOLIN S2 Mini (ESP32-S2)
//
// Verdrahtung (Defaults, aenderbar in platformio.ini):
//
//   S2 Mini            LP5024
//   -------            ------
//   3V3        ------  VCC          (100 nF nach GND, dicht am Chip)
//   GND        ------  GND
//   GPIO33     ------  SDA          + 4k7 Pullup nach 3V3
//   GPIO35     ------  SCL          + 4k7 Pullup nach 3V3
//   3V3        ------  EN           (oder GPIO, dann LP_EN_PIN setzen)
//              ------  ADDR0 -> high  (auf dieser Platine)
//              ------  ADDR1 -> GND    => Adresse 0x29
//              ------  IREF  -> R nach GND (Kennlinie Fig. 6-2 im Datenblatt)
//              ------  VCAP  -> 1 uF nach GND
//
//   LED-Anoden an VLED, Kathoden an OUT0..OUT23.
//   Modul n belegt OUT(3n), OUT(3n+1), OUT(3n+2).
//
// Bedienung: seriellen Monitor oeffnen (115200) und 'h' fuer die Hilfe.
// ---------------------------------------------------------------------------

#include <Arduino.h>
#include <Wire.h>
#include "LP5024.h"
#include "i2c_explorer.h"
#include "pwm_meter.h"
#include "OPT3001.h"
#include "auto_brightness.h"
#include "led_groups.h"
#include "config.h"
#include "net_wifi.h"
#include "web_ui.h"
#include "status_led.h"
#include "app.h"
#include "web_pages.h"
#include "display.h"
#include "mqtt_client.h"
#include "charge_mirror.h"
#include "rfid_input.h"
#include "timekeeper.h"
#include "watchdog.h"
#include "board_led.h"
#include "version.h"

#ifndef LP_SDA_PIN
#define LP_SDA_PIN 33
#endif
#ifndef LP_SCL_PIN
#define LP_SCL_PIN 35
#endif
#ifndef LP_I2C_HZ
#define LP_I2C_HZ 400000
#endif
#ifndef LP_I2C_ADDR
#define LP_I2C_ADDR 0x29   // Fallback, echter Wert kommt aus platformio.ini
#endif
#ifndef LP_EN_PIN
#define LP_EN_PIN -1
#endif

// --- PWM-Messeingaenge (EVSE Front Connector P108, Pin 2/3/4 gegen Pin 6) ---
// Je 10k Pull-up nach 3V3 des ESP32. GPIO1..3 koennen auch ADC1, falls spaeter
// doch ein RC-Tiefpass dazukommt.
#ifndef PWM_PIN_R
#define PWM_PIN_R 1
#endif
#ifndef PWM_PIN_G
#define PWM_PIN_G 2
#endif
#ifndef PWM_PIN_B
#define PWM_PIN_B 3
#endif

static const PwmMeter::Channel kPwmChannels[] = {
    { PWM_PIN_R, "rot"   },
    { PWM_PIN_G, "gruen" },
    { PWM_PIN_B, "blau"  },
};

// Auf 6 aendern, wenn du stattdessen einen LP5018 verwendest
static constexpr uint8_t MODULES = 8;

LP5024 lp(LP_I2C_ADDR, MODULES);

#ifndef OPT_I2C_ADDR
#define OPT_I2C_ADDR 0x44
#endif
OPT3001 opt(OPT_I2C_ADDR);
static bool optOk = false;

// Werksreset: BOOT-Taster (GPIO0) beim Einschalten gedrueckt halten
#ifndef FACTORY_RESET_PIN
#define FACTORY_RESET_PIN 0
#endif
#define FACTORY_RESET_HOLD_MS 3000

// Umgebungslicht-Kopplung fuer die Testroutinen
static bool     autoBright     = false;
static uint32_t autoLastUpdate = 0;
static float    lastLux        = 0.0f;
static bool     optContinuous  = false;

static bool  chipOk    = false;
static bool  autoLoop  = false;   // Dauerlauf des Regenbogens
// Sanftanlauf: die LEDs starten dunkel und werden erst hell, wenn das WLAN
// steht. Scan und Anmeldung sind der stromhungrigste Moment im ganzen Ablauf;
// faellt die Spitze der LEDs mit hinein, reicht das an einem schwachen
// Netzteil fuer eine Abschaltung. 48 statt 255 spart dort rund 80 Prozent.
static uint8_t testBrightness = 48;

// ---------------------------------------------------------------------------
// Hilfsfunktionen
// ---------------------------------------------------------------------------
static void banner() {
    Serial.println();
    Serial.println(F("==========================================="));
    Serial.println(F("  Elli-HMI  --  LOLIN S2 Mini"));
    // Als Erstes die Firmware-Kennung: nach einem OTA-Update ist das die
    // Zeile, an der sich ablesen laesst, ob der neue Stand wirklich laeuft.
    Serial.printf ("  Stand  %s (%s)\n", Version::commit(), Version::branch());
    Serial.printf ("  gebaut %s\n", Version::buildTime());
    Serial.printf ("  SDA=GPIO%d  SCL=GPIO%d  %lu Hz  Adr 0x%02X\n",
                   LP_SDA_PIN, LP_SCL_PIN, (unsigned long)LP_I2C_HZ, LP_I2C_ADDR);
    Serial.println(F("==========================================="));
}

static void help() {
    Serial.println();
    Serial.println(F("  h  Hilfe"));
    Serial.println(F("  s  I2C-Bus scannen"));
    Serial.println(F("  r  Register auslesen"));
    Serial.println(F("  i  Chip neu initialisieren (Reset + Init)"));
    Serial.println(F("  ---- Tests ----"));
    Serial.println(F("  1  Kanaltest    OUT0..OUT23 einzeln nacheinander"));
    Serial.println(F("  2  Modultest    jede LED R / G / B / weiss"));
    Serial.println(F("  3  Dimmrampe    LEDx_BRIGHTNESS 0..255 pro Modul"));
    Serial.println(F("  4  Bank-Atmen   alle 8 Module gemeinsam faden"));
    Serial.println(F("  5  Regenbogen   Farbverlauf ueber alle Module"));
    Serial.println(F("  6  Log vs. Linear (Kennlinie vergleichen)"));
    Serial.println(F("  7  Alles weiss  (Stromaufnahme messen)"));
    Serial.println(F("  a  Alle Tests nacheinander"));
    Serial.println(F("  l  Regenbogen-Dauerlauf an/aus"));
    Serial.println(F("  0  Alles aus"));
    Serial.println(F("  +/- Testhelligkeit aendern"));
    Serial.println(F("  ---- I2C-Explorer ----"));
    Serial.println(F("  p  fremde Bausteine identifizieren (ID-Register abklopfen)"));
    Serial.println(F("  d  Registerdump einer Adresse"));
    Serial.println(F("  w  Rohlesen ohne Registerzeiger"));
    Serial.println(F("  x  Lesearten an einer Adresse durchprobieren"));
    Serial.println(F("  y  16-Bit-Registerdump (fuer Sensoren wie OPT3001)"));
    Serial.println(F("  ---- Lichtsensor OPT3001 ----"));
    Serial.println(F("  c  Zustand und Konfiguration anzeigen"));
    Serial.println(F("  e  Einzelmessung"));
    Serial.println(F("  o  fortlaufende Helligkeitsanzeige"));
    Serial.println(F("  ---- Umgebungslicht-Kopplung ----"));
    Serial.println(F("  u  Live-Demo: LED-Helligkeit folgt dem Sensor"));
    Serial.println(F("  t  Kopplung fuer die Testroutinen an/aus"));
    Serial.println(F("  ---- LED-Gruppen der HMI-Platine ----"));
    Serial.println(F("  g  Gruppentest (L_Charge / L_Car / L_Home / L_RFID)"));
    Serial.println(F("  z  Zustand der Gruppen anzeigen"));
    Serial.println(F("  ---- Netzwerk ----"));
    Serial.println(F("  v  Netz- und Konfigurationsinfo"));
    Serial.println(F("  f  Konfigurationsportal (Access Point) starten"));
    Serial.println(F("  j  L_Car/L_Home ohne MQTT testen (gruen, 20 s, blinkend)"));
    Serial.println(F("  k  Ladezustandsspiegelung: Zustand anzeigen"));
    Serial.println(F("  R  RFID-Eingang: Zustand anzeigen"));
    Serial.println(F("  T  RFID-Anzeige 10 s erzwingen (Test ohne WARP4)"));
    Serial.println(F("  B  Onboard-LED: Zustand anzeigen"));
    Serial.println(F("  N  Onboard-LED an/aus"));
    Serial.println(F("  O  Onboard-LED: Selbsttest (HIGH/LOW/Blinken)"));
    Serial.println(F("  S  Startprotokoll leeren"));
    Serial.println(F("  q  Ladezustandsspiegelung an/aus"));
    Serial.println(F("  x  --- (siehe oben)  |  L  Log_Scale_EN umschalten"));
    Serial.println(F("  ---- PWM-Messung (Front Connector) ----"));
    Serial.println(F("  m  einmalige Messung: Duty und Frequenz je Kanal"));
    Serial.println(F("  b  Blinkmuster ueber 5 s analysieren"));
    Serial.println(F("  n  laufende Anzeige"));
    Serial.println();
}

static void i2cScan() {
    Serial.println(F("\nScanne I2C-Bus ..."));
    uint8_t found = 0;
    for (uint8_t a = 1; a < 127; a++) {
        // Jede nicht belegte Adresse laeuft in einen I2C-Timeout. Bei
        // schwachen Pull-ups summiert sich das ueber 126 Adressen auf
        // mehrere Sekunden -- genug, um den Watchdog auszuloesen.
        if ((a & 0x0F) == 0) Watchdog::feed();
        Wire.beginTransmission(a);
        if (Wire.endTransmission() == 0) {
            Serial.printf("  gefunden: 0x%02X", a);
            if (a >= 0x28 && a <= 0x2B) Serial.print(F("  <- LP5018/LP5024"));
            if (a == 0x0C)              Serial.print(F("  <- LP50xx Broadcast"));
            Serial.println();
            found++;
        }
    }
    if (!found) {
        Serial.println(F("  nichts gefunden."));
        Serial.println(F("  Pruefen: Pullups (4k7), EN auf High, ADDR0/ADDR1 nicht offen, GND gemeinsam."));
    }
}

static void dumpRegs() {
    if (!chipOk) { Serial.println(F("Chip nicht erreichbar.")); return; }
    Serial.println(F("\nRegister:"));
    Serial.printf("  0x00 DEVICE_CONFIG0  = 0x%02X   (Chip_EN %s)\n",
                  lp.readReg(LP5024::DEVICE_CONFIG0),
                  (lp.readReg(LP5024::DEVICE_CONFIG0) & LP5024::CHIP_EN) ? "an" : "AUS");
    uint8_t c1 = lp.readReg(LP5024::DEVICE_CONFIG1);
    Serial.printf("  0x01 DEVICE_CONFIG1  = 0x%02X\n", c1);
    Serial.printf("         Log_Scale       %s\n", (c1 & LP5024::CFG1_LOG_SCALE_EN)   ? "an" : "aus");
    Serial.printf("         Power_Save      %s\n", (c1 & LP5024::CFG1_POWER_SAVE_EN)  ? "an" : "aus");
    Serial.printf("         Auto_Increment  %s\n", (c1 & LP5024::CFG1_AUTO_INCR_EN)   ? "an" : "aus");
    Serial.printf("         PWM_Dithering   %s  (%s)\n",
                  (c1 & LP5024::CFG1_PWM_DITHER_EN) ? "an" : "aus",
                  (c1 & LP5024::CFG1_PWM_DITHER_EN) ? "12 Bit" : "9 Bit");
    Serial.printf("         Max_Current     %s\n", (c1 & LP5024::CFG1_MAX_CURRENT_35) ? "35 mA" : "25,5 mA");
    Serial.printf("         LED_Global_Off  %s\n", (c1 & LP5024::CFG1_LED_GLOBAL_OFF) ? "AN (alles dunkel!)" : "aus");
    Serial.printf("  0x02 LED_CONFIG0     = 0x%02X   (Bank-Maske)\n", lp.readReg(LP5024::LED_CONFIG0));
    Serial.printf("  0x03 BANK_BRIGHTNESS = 0x%02X\n", lp.readReg(LP5024::BANK_BRIGHTNESS));

    Serial.print(F("  0x07 LEDx_BRIGHTNESS ="));
    for (uint8_t i = 0; i < MODULES; i++) Serial.printf(" %3u", lp.readReg(LP5024::LED0_BRIGHTNESS + i));
    Serial.println();

    Serial.println(F("  0x0F OUTx_COLOR:"));
    for (uint8_t m = 0; m < MODULES; m++) {
        Serial.printf("         LED%u -> OUT%-2u/%-2u/%-2u = %3u %3u %3u\n",
                      m, m * 3, m * 3 + 1, m * 3 + 2,
                      lp.readReg(LP5024::OUT0_COLOR + m * 3),
                      lp.readReg(LP5024::OUT0_COLOR + m * 3 + 1),
                      lp.readReg(LP5024::OUT0_COLOR + m * 3 + 2));
    }
}

static bool initChip() {
    Serial.print(F("\nInitialisiere LP5024 ... "));
    lp.reset();
    chipOk = lp.begin(Wire, LP_EN_PIN);
    if (chipOk) {
        lp.setAllBrightness(testBrightness);
        Serial.println(F("ok"));
    } else {
        Serial.println(F("FEHLGESCHLAGEN -- keine Antwort auf der Adresse."));
    }
    return chipOk;
}

// ---------------------------------------------------------------------------
// Tests
// ---------------------------------------------------------------------------

// 1 -- jeder Kanal einzeln. Findet Verdrahtungs- und Lotfehler.
static void testChannels() {
    Serial.println(F("\n[1] Kanaltest: OUT0..OUT23 nacheinander"));
    static const char *const chanName[3] = {"rot", "gruen", "blau"};
    lp.allOff();
    lp.setAllBrightness(testBrightness);
    for (uint8_t ch = 0; ch < MODULES * 3; ch++) {
        Serial.printf("    OUT%-2u  (LED%u, %s)\n",
                      ch, ch / 3, chanName[ch % 3]);
        lp.setChannel(ch, 255);
        delay(350);
        lp.setChannel(ch, 0);
    }
    Serial.println(F("    -> Wenn eine Farbe an der falschen LED aufleuchtet, stimmt die Verdrahtung nicht."));
}

// 2 -- pro Modul rot, gruen, blau, weiss
static void testModules() {
    Serial.println(F("\n[2] Modultest: rot / gruen / blau / weiss pro LED"));
    lp.allOff();
    lp.setAllBrightness(testBrightness);
    const uint8_t cols[4][3] = {{255,0,0}, {0,255,0}, {0,0,255}, {255,255,255}};
    const char *names[4]     = {"rot", "gruen", "blau", "weiss"};
    for (uint8_t m = 0; m < MODULES; m++) {
        for (uint8_t c = 0; c < 4; c++) {
            Serial.printf("    LED%u %s\n", m, names[c]);
            lp.setColor(m, cols[c][0], cols[c][1], cols[c][2]);
            delay(300);
        }
        lp.setColor(m, 0, 0, 0);
    }
}

// 3 -- LEDx_BRIGHTNESS hoch- und runterfahren, Farbregister bleiben konstant
static void testBrightnessRamp() {
    Serial.println(F("\n[3] Dimmrampe ueber LEDx_BRIGHTNESS (Farbe bleibt weiss)"));
    lp.allOff();
    for (uint8_t m = 0; m < MODULES; m++) lp.setColor(m, 255, 255, 255);
    lp.setAllBrightness(0);

    for (uint8_t m = 0; m < MODULES; m++) {
        Serial.printf("    LED%u\n", m);
        for (int v = 0; v <= 255; v += 3)   { lp.setBrightness(m, v); delay(4); }
        for (int v = 255; v >= 0; v -= 3)   { lp.setBrightness(m, v); delay(4); }
        lp.setBrightness(m, 0);
    }
    lp.allOff();
    lp.setAllBrightness(testBrightness);
}

// 4 -- Bank-Modus: ein einziger Schreibzugriff faded alle 8 Module
static void testBank() {
    Serial.println(F("\n[4] Bank-Atmen: alle Module ueber BANK_BRIGHTNESS"));
    lp.allOff();
    lp.setBankMask(0xFF);                 // alle 8 Module in den Bank-Modus
    lp.setBankColor(255, 40, 0);          // warmes Orange
    for (uint8_t cycle = 0; cycle < 3; cycle++) {
        for (int v = 0; v <= 255; v += 2) { lp.setBankBrightness(v); delay(5); }
        for (int v = 255; v >= 0; v -= 2) { lp.setBankBrightness(v); delay(5); }
    }
    lp.setBankBrightness(0);
    lp.setBankMask(0x00);                 // zurueck auf Einzelsteuerung
    lp.allOff();
    Serial.println(F("    -> Das lief mit einem Byte pro Schritt, nicht mit 24."));
}

// 5 -- Farbverlauf ueber alle Module, ein Durchlauf
static void rainbowStep(uint16_t phase) {
    for (uint8_t m = 0; m < MODULES; m++) {
        uint16_t hue = (phase + (uint16_t)m * (360 / MODULES)) % 360;
        lp.setColorHSV(m, hue, 255, 255);
    }
}

static void testRainbow() {
    Serial.println(F("\n[5] Regenbogen ueber alle Module"));
    lp.setAllBrightness(testBrightness);
    for (uint16_t phase = 0; phase < 360; phase += 2) {
        rainbowStep(phase);
        delay(15);
    }
    lp.allOff();
}

// 6 -- gleiche Rampe einmal logarithmisch, einmal linear
static void testScale() {
    Serial.println(F("\n[6] Log- vs. Linear-Kennlinie, jeweils eine Rampe"));
    lp.allOff();
    for (uint8_t m = 0; m < MODULES; m++) lp.setColor(m, 255, 255, 255);

    for (uint8_t pass = 0; pass < 2; pass++) {
        const bool log = (pass == 0);
        Serial.println(log ? F("    logarithmisch (Default)") : F("    linear"));
        lp.setLogScale(log);
        for (int v = 0; v <= 255; v += 1) { lp.setAllBrightness(v); delay(8); }
        for (int v = 255; v >= 0; v -= 1) { lp.setAllBrightness(v); delay(8); }
        delay(400);
    }
    lp.setLogScale(true);
    lp.allOff();
    Serial.println(F("    -> Die logarithmische Rampe wirkt fuers Auge gleichmaessiger."));
}

// 7 -- Volllast, um den Strom zu messen
static void testWhite() {
    Serial.println(F("\n[7] Alle Kanaele auf 100 % -- jetzt Stromaufnahme messen."));
    Serial.println(F("    Beenden mit einer beliebigen Taste."));
    lp.setAllBrightness(255);
    lp.setAllChannels(255);
    const uint32_t whiteDeadline = millis() + 120000;   // Notbremse
    while (!Serial.available() && (int32_t)(millis() - whiteDeadline) < 0) {
        Watchdog::feed();
        delay(20);
    }
    while (Serial.available()) Serial.read();
    lp.allOff();
}

// Wie testWhite(), aber mit fester Dauer statt Warten auf eine Taste.
// Aus dem Web aufgerufen, wo es keinen Tastendruck gibt.
static void testWhiteFor(uint32_t ms) {
    Serial.printf("\n[7] Alle Kanaele auf 100 %% fuer %lu ms\n", (unsigned long)ms);
    lp.setAllBrightness(255);
    lp.setAllChannels(255);
    delay(ms);
    lp.allOff();
    lp.setAllBrightness(testBrightness);
}

static void runAll() {
    testChannels();       Watchdog::feed();
    testModules();        Watchdog::feed();
    testBrightnessRamp(); Watchdog::feed();
    testBank();           Watchdog::feed();
    testRainbow();        Watchdog::feed();
    testScale();          Watchdog::feed();
    Serial.println(F("\nAlle Tests durch."));
}


// ---------------------------------------------------------------------------
// Lichtsensor
// ---------------------------------------------------------------------------
static bool initOpt() {
    Serial.print(F("\nSuche OPT3001 ... "));
    optOk = opt.begin(Wire);
    if (optOk) {
        Serial.println(F("gefunden."));
    } else if (opt.isPresent()) {
        Serial.printf("Adresse 0x%02X antwortet, aber die IDs passen nicht.\n", OPT_I2C_ADDR);
    } else {
        Serial.printf("nichts auf 0x%02X.\n", OPT_I2C_ADDR);
    }
    return optOk;
}

static void optStatus() {
    if (!optOk && !initOpt()) return;
    uint16_t m = 0, d = 0;
    opt.readReg(OPT3001::MANUF_ID, m);
    opt.readReg(OPT3001::DEVICE_ID, d);
    Serial.printf("\nOPT3001 auf 0x%02X\n", OPT_I2C_ADDR);
    Serial.printf("  Hersteller-ID 0x%04X   Device-ID 0x%04X\n", m, d);
    OPT3001::printConfig(opt.readReg(OPT3001::CONFIG));
    uint16_t raw = 0;
    if (opt.readRaw(raw))
        Serial.printf("  RESULT = 0x%04X  ->  %.2f lx\n", raw, OPT3001::rawToLux(raw));
}

// Grobe Einordnung, damit die Zahl greifbar wird
static const char *luxHint(float lx) {
    if (lx <   1)    return "dunkel";
    if (lx <  50)    return "Daemmerung / Nachtbeleuchtung";
    if (lx < 200)    return "gedaempfte Innenbeleuchtung";
    if (lx < 600)    return "normales Zimmerlicht";
    if (lx < 2000)   return "helles Buero";
    if (lx < 15000)  return "bedeckter Tag";
    return "direktes Tageslicht";
}

static void optSingle() {
    if (!optOk && !initOpt()) return;
    Serial.println(F("\nEinzelmessung (800 ms) ..."));
    float lx = 0;
    if (!opt.singleShot(lx, OPT3001::CT_800MS)) {
        Serial.println(F("  keine Wandlung zustande gekommen."));
        return;
    }
    Serial.printf("  %.2f lx   (%s)\n", lx, luxHint(lx));
    if (opt.overflow()) Serial.println(F("  ! Messbereich ueberschritten"));
}

static void optMonitor() {
    if (!optOk && !initOpt()) return;
    if (!opt.startContinuous(OPT3001::CT_100MS)) {
        Serial.println(F("  Dauermessung liess sich nicht starten."));
        return;
    }
    Serial.println(F("\nDauermessung, 100 ms. Beliebige Taste beendet.\n"));
    const uint32_t monDeadline = millis() + 300000;
    while (!Serial.available() && (int32_t)(millis() - monDeadline) < 0) {
        Watchdog::feed();
        float lx = 0;
        if (opt.conversionReady() && opt.readLux(lx)) {
            // logarithmischer Balken, 1 lx bis 100000 lx
            int bars = 0;
            if (lx > 0.1f) bars = (int)(log10f(lx) * 8.0f) + 8;
            bars = constrain(bars, 0, 40);
            Serial.printf("  %9.2f lx  |", lx);
            for (int i = 0; i < bars; i++) Serial.print('#');
            for (int i = bars; i < 40; i++) Serial.print(' ');
            Serial.printf("| %s\n", luxHint(lx));
        }
        delay(120);
    }
    while (Serial.available()) Serial.read();
    Serial.println(F("  beendet."));
}




// ---------------------------------------------------------------------------
// Sanftanlauf
// ---------------------------------------------------------------------------
static bool     softStartDone  = false;
static uint32_t softStartBegin = 0;

static void softStartTick() {
    if (softStartDone) return;
    // Freigabe, sobald das Netz steht -- oder nach 8 s, damit die Anzeige
    // ohne WLAN nicht dauerhaft dunkel bleibt.
    if (Net::state() != Net::State::Connected && millis() - softStartBegin < 8000) return;

    softStartDone = true;
    if (!chipOk) return;

    if (autoBright) {
        // Von unten hochregeln lassen statt springen.
        AutoBrightness::reset(testBrightness);
    } else {
        testBrightness = Cfg::get().brightnessMax;
        LedGroups::setBrightness(lp, testBrightness);
    }
    Serial.println(F("[led] Sanftanlauf beendet"));
}

// ---------------------------------------------------------------------------
// I2C-Selbstheilung
// ---------------------------------------------------------------------------
// Bei Spannungseinbruechen oder Einstreuungen verschwindet der LP5024
// zeitweise vom Bus. Bisher half nur "s" und "i" von Hand -- in einer
// verbauten Wallbox ist das keine Option. Diese Pruefung uebernimmt das:
// sie merkt, wenn der Chip nicht mehr antwortet, befreit den Bus und setzt
// die abhaengigen Module neu auf.
static uint32_t healthLast   = 0;
static uint8_t  healthFails  = 0;
static bool     healthQuiet  = false;   // Dauerfehler nur einmal melden

static void reattachModules() {
    StatusLed::begin(&lp);
    Display::begin(&lp);
    ChargeMirror::begin(&lp);
    RfidInput::begin(&lp);
    LedGroups::setBrightness(lp, testBrightness);
}

static void i2cHealthTick() {
    if (millis() - healthLast < 5000) return;
    healthLast = millis();

    if (chipOk) {
        if (lp.isPresent()) { healthFails = 0; return; }
        // Erst nach drei Fehlschlägen in Folge aufgeben: ein einzelner
        // gestoerter Transfer ist kein Grund, alles neu aufzusetzen.
        if (++healthFails < 3) return;
        Serial.println(F("[i2c] LP5024 antwortet nicht mehr -- versuche Neustart"));
        chipOk      = false;
        healthFails = 0;
        healthQuiet = false;
        return;
    }

    // Chip ist weg: Bus befreien und Neuanlauf versuchen
    if (I2CExplorer::recoverBus(LP_SDA_PIN, LP_SCL_PIN))
        Wire.begin(LP_SDA_PIN, LP_SCL_PIN, LP_I2C_HZ);

    if (!lp.isPresent()) {
        if (!healthQuiet) {
            Serial.println(F("[i2c] LP5024 nicht erreichbar, versuche es weiter"));
            healthQuiet = true;      // nicht alle 5 s wiederholen
        }
        return;
    }

    if (initChip()) {
        reattachModules();
        healthQuiet = false;
        Serial.println(F("[i2c] LP5024 wieder da, Anzeige laeuft"));
    }
    if (!optOk) initOpt();
}

// ---------------------------------------------------------------------------
// Netzwerk
// ---------------------------------------------------------------------------
static void netInfo() {
    Cfg::print();
    Serial.printf("\nFirmware: %s\n", Version::line().c_str());
    Serial.println(F("\nNetzwerk:"));
    Serial.printf("  Zustand   %s\n", Net::stateText());
    Serial.printf("  Netz      %s\n", Net::ssid().c_str());
    Serial.printf("  IP        %s\n", Net::ip().toString().c_str());
    if (Net::isConnected()) Serial.printf("  Signal    %d dBm\n", (int)Net::rssi());
    Serial.printf("  MAC       %s\n", Net::mac().c_str());
    Serial.printf("  Web       http://%s.local/\n", Cfg::hostname());
    Serial.printf("  Uhrzeit   %s%s\n", Timekeeper::text().c_str(),
                  Timekeeper::isNight() ? "   (Nachtabsenkung aktiv)" : "");
    Serial.printf("  Anzeige   %s\n", StatusLed::text(StatusLed::get()));
    Serial.printf("  LED       %s\n", BoardLed::patternText());
    Serial.printf("  Watchdog  %s, letzter Neustart: %s\n",
                  Watchdog::enabled() ? "aktiv" : "aus", Watchdog::lastResetReason());
    Serial.printf("  MQTT      %s", MqttClient::stateText());
    if (MqttClient::isEnabled())
        Serial.printf("  (%lu Nachrichten empfangen)", (unsigned long)MqttClient::messagesReceived());
    Serial.println();
}

// Beim Start gedrueckter BOOT-Taster setzt alles zurueck
static void checkFactoryReset() {
    pinMode(FACTORY_RESET_PIN, INPUT_PULLUP);
    if (digitalRead(FACTORY_RESET_PIN) != LOW) return;

    Serial.print(F("\nWerksreset: Taster loslassen zum Abbrechen "));
    const uint32_t t0 = millis();
    bool held = false;
    while (digitalRead(FACTORY_RESET_PIN) == LOW) {
        if (millis() - t0 >= FACTORY_RESET_HOLD_MS) { held = true; break; }
        Serial.print('.');
        delay(250);
    }
    if (!held) { Serial.println(F(" abgebrochen.")); return; }

    // Erst loeschen, wenn der Pin wieder hochgeht. Ein echter Tastendruck
    // endet; eine dauerhaft auf Masse liegende Leitung -- Verdrahtungsfehler,
    // Einstreuung im Gehaeuse -- nicht. Ohne diese Pruefung wuerde so ein
    // Fehler bei jedem Start stillschweigend die Konfiguration wegwerfen.
    Serial.println(F("\n  Taster jetzt loslassen, um den Reset auszuloesen."));
    const uint32_t t1 = millis();
    while (digitalRead(FACTORY_RESET_PIN) == LOW) {
        if (millis() - t1 >= 10000) {
            Serial.println(F("  GPIO liegt dauerhaft auf Masse -- kein Reset. "
                             "Verdrahtung pruefen."));
            return;
        }
        delay(50);
    }

    Serial.println(F("  -> Konfiguration wird geloescht, Neustart."));
    Cfg::factoryReset();
    delay(300);
    ESP.restart();
}

// Netzzustand auf die Statusanzeige abbilden
static void statusFromNet() {
    if (WebUi::updateInProgress()) {
        StatusLed::set(StatusLed::State::Updating);
        BoardLed::set(StatusLed::State::Updating);
        return;
    }
    switch (Net::state()) {
        case Net::State::Connected:
            // Broker konfiguriert, aber keine Verbindung -> eigene Anzeige
            if (MqttClient::isEnabled() && !MqttClient::isConnected())
                 StatusLed::set(StatusLed::State::NoMqtt);
            else StatusLed::set(StatusLed::State::Ok);
            break;
        case Net::State::Portal:     StatusLed::set(StatusLed::State::Portal);       break;
        case Net::State::Connecting: StatusLed::set(StatusLed::State::Connecting);   break;
        default:                     StatusLed::set(StatusLed::State::Disconnected); break;
    }
    BoardLed::set(StatusLed::get());
}

// ---------------------------------------------------------------------------
// Umgebungslicht-Kopplung
// ---------------------------------------------------------------------------
static void autoLine(float lx, uint8_t b) {
    int bars = 0;
    if (lx > 0.1f) bars = (int)(log10f(lx) * 6.0f) + 6;
    bars = constrain(bars, 0, 30);
    Serial.printf("  %9.2f lx |", lx);
    for (int i = 0; i < bars; i++)  Serial.print('#');
    for (int i = bars; i < 30; i++) Serial.print(' ');
    Serial.printf("|  Helligkeit %3u %s\n", b,
                  AutoBrightness::isSettling() ? "(faehrt nach)" : "");
}

// Live-Demo: alle acht Module im Bank-Modus, Helligkeit folgt dem Sensor
static void autoDemo() {
    if (!chipOk)             { Serial.println(F("LED-Treiber nicht bereit.")); return; }
    if (!optOk && !initOpt()) return;
    if (!opt.startContinuous(OPT3001::CT_100MS)) {
        Serial.println(F("  Dauermessung liess sich nicht starten."));
        return;
    }

    AutoBrightness::printCurve();
    Serial.println(F("\nLeuchte mit einer Taschenlampe auf den Sensor."));
    Serial.println(F("Beliebige Taste beendet.\n"));

    // Bank-Modus: ein Byte steuert die Helligkeit aller acht Module
    lp.setBankMask(0xFF);
    lp.setBankColor(255, 255, 255);
    AutoBrightness::reset(0);
    lp.setBankBrightness(0);

    const uint32_t demoDeadline = millis() + 300000;
    while (!Serial.available() && (int32_t)(millis() - demoDeadline) < 0) {
        Watchdog::feed();
        float lx = 0;
        if (opt.conversionReady() && opt.readLux(lx)) {
            const uint8_t b = AutoBrightness::update(lx);
            lp.setBankBrightness(b);
            autoLine(lx, b);
        }
        delay(120);
    }
    while (Serial.available()) Serial.read();

    lp.setBankBrightness(0);
    lp.setBankMask(0x00);
    lp.allOff();
    lp.setAllBrightness(testBrightness);
    Serial.println(F("  beendet."));
}

// Dauerkopplung: haelt testBrightness nach, sodass alle Testroutinen sie erben
static void autoToggle() {
    if (!autoBright) {
        if (!optOk && !initOpt()) return;
        App::setAutoBrightness(true);
        Serial.println(F("Die Testroutinen uebernehmen die geregelte Helligkeit"));
        Serial.println(F("beim naechsten Start."));
    } else {
        App::setAutoBrightness(false);   // Sensor laeuft weiter, nur die Regelung ruht
        Serial.printf("Helligkeit bleibt bei %u.\n", testBrightness);
    }
}

static void autoTick() {
    if (!optOk) return;

    // Der Sensor laeuft dauerhaft im Messbetrieb, damit Statusseite und
    // Regelung denselben aktuellen Wert sehen. 800 ms ist das rauschaermere
    // Fenster und reicht fuer eine Beleuchtungsregelung voellig.
    if (!optContinuous) {
        if (!opt.startContinuous(OPT3001::CT_800MS)) return;
        optContinuous = true;
    }

    if (millis() - autoLastUpdate < 200) return;
    autoLastUpdate = millis();

    float lx = 0;
    if (!opt.conversionReady() || !opt.readLux(lx)) return;
    lastLux = lx;

    if (!autoBright || !chipOk || !softStartDone) return;

    uint8_t b = AutoBrightness::update(lx);

    // Konfigurierte Grenzen, danach die Nachtabsenkung als harter Deckel.
    // Die Lichtregelung allein reicht nicht: eine eingeschaltete
    // Aussenbeleuchtung wuerde die Wallbox sonst die halbe Nacht hell halten.
    const Config &cc = Cfg::get();
    b = (uint8_t)constrain((int)b, (int)cc.brightnessMin, (int)cc.brightnessMax);
    if (Timekeeper::isNight() && b > cc.nightMax) b = cc.nightMax;

    if (b == testBrightness) return;
    testBrightness = b;
    LedGroups::setBrightness(lp, testBrightness);
}


// ---------------------------------------------------------------------------
// Schnittstelle fuer die Weboberflaeche (app.h)
// ---------------------------------------------------------------------------
namespace App {

static const JobInfo kJobs[] = {
    { Job::Channels,       "Kanaltest OUT0..OUT23",       11 },
    { Job::Modules,        "Modultest rot/gruen/blau",    12 },
    { Job::BrightnessRamp, "Dimmrampe je Modul",          18 },
    { Job::Bank,           "Bank-Atmen",                   9 },
    { Job::Rainbow,        "Regenbogen",                   4 },
    { Job::Scale,          "Log- gegen Linear-Kennlinie", 10 },
    { Job::Groups,         "Gruppentest",                  8 },
    { Job::WhiteTimed,     "Alles weiss (10 s)",          11 },
    { Job::AllOff,         "Alles aus",                    1 },
    { Job::RunAll,         "Alle Tests nacheinander",     65 },
};

static Job  s_pending = Job::None;
static Job  s_running = Job::None;

uint8_t        jobCount()            { return sizeof(kJobs) / sizeof(kJobs[0]); }
const JobInfo &jobAt(uint8_t i)      { return kJobs[i < jobCount() ? i : 0]; }

const JobInfo *jobById(Job id) {
    for (uint8_t i = 0; i < jobCount(); i++) if (kJobs[i].id == id) return &kJobs[i];
    return nullptr;
}

bool        ledDriverOk()       { return chipOk; }
bool        lightSensorOk()     { return optOk; }
float       lastLux()           { return ::lastLux; }
uint8_t     brightness()        { return testBrightness; }
bool        autoBrightnessOn()  { return autoBright; }
bool        jobRunning()        { return s_running != Job::None; }

const char *runningJobLabel() {
    const JobInfo *j = jobById(s_running);
    return j ? j->label : "";
}

void setAutoBrightness(bool on) {
    if (on == autoBright) return;
    if (on) AutoBrightness::reset(testBrightness);
    autoBright = on;

    // Bewusste Umschaltung ueberlebt den Neustart
    if (Cfg::get().autoBrightness != on) {
        Cfg::get().autoBrightness = on;
        Cfg::save();
    }
    Serial.printf("[app] Umgebungslicht-Kopplung %s\n", on ? "an" : "aus");
}

bool request(Job job) {
    if (s_running != Job::None || s_pending != Job::None) return false;
    s_pending = job;
    return true;
}

void processJobs() {
    if (s_pending == Job::None) return;
    const Job job = s_pending;
    s_pending = Job::None;
    s_running = job;

    if (chipOk) LedGroups::setBrightness(lp, testBrightness);
    Watchdog::feed();

    switch (job) {
        case Job::Channels:       testChannels();        break;
        case Job::Modules:        testModules();         break;
        case Job::BrightnessRamp: testBrightnessRamp();  break;
        case Job::Bank:           testBank();            break;
        case Job::Rainbow:        testRainbow();         break;
        case Job::Scale:          testScale();           break;
        case Job::Groups:         if (chipOk) LedGroups::selfTest(lp); break;
        case Job::WhiteTimed:     testWhiteFor(10000);   break;
        case Job::AllOff:         if (chipOk) { LedGroups::allOff(lp); autoLoop = false; } break;
        case Job::RunAll:         runAll();              break;
        default: break;
    }

    Watchdog::feed();
    s_running = Job::None;
}

void sensorTick() { autoTick(); }

} // namespace App

// ---------------------------------------------------------------------------
// Zweistellige Hexzahl von der Konsole einlesen
// ---------------------------------------------------------------------------
static bool readHexByte(const __FlashStringHelper *prompt, uint8_t &out) {
    Serial.print(prompt);
    Serial.print(F(" (2 Hexziffern, q bricht ab): "));
    uint8_t  nibbles = 0;
    uint8_t  value   = 0;
    const uint32_t t0 = millis();
    while (nibbles < 2) {
        if (millis() - t0 > 20000) { Serial.println(F("\n  Zeit abgelaufen.")); return false; }
        if (!Serial.available()) { delay(5); continue; }
        const char c = Serial.read();
        if (c == 'q' || c == 'Q') { Serial.println(F("\n  abgebrochen.")); return false; }
        uint8_t d;
        if      (c >= '0' && c <= '9') d = c - '0';
        else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
        else continue;
        Serial.print(c);
        value = (uint8_t)((value << 4) | d);
        nibbles++;
    }
    Serial.println();
    out = value;
    return true;
}

// ---------------------------------------------------------------------------
// setup / loop
// ---------------------------------------------------------------------------
void setup() {
    Serial.begin(115200);

    // Ohne das blockiert eine Ausgabe, sobald kein USB-Host mehr mitliest --
    // Laptop im Standby, Terminal geschlossen, Betrieb am Netzteil. Ein
    // einziger blockierter printf haelt loop() an: LEDs bleiben stehen, kein
    // Webserver, kein AP. Mit Zeitlimit 0 werden Ausgaben dann verworfen.
#if ARDUINO_USB_CDC_ON_BOOT
    Serial.setTxTimeoutMs(0);
#endif

    const uint32_t t0 = millis();
    while (!Serial && millis() - t0 < 3000) delay(10);   // USB-CDC braucht einen Moment

    banner();

    // Nach einem unsauberen Neustart kann ein Slave den Bus blockieren.
    // Das muss VOR Wire.begin() passieren, sonst uebernimmt der Treiber
    // einen bereits haengenden Bus.
    I2CExplorer::recoverBus(LP_SDA_PIN, LP_SCL_PIN);
    Wire.begin(LP_SDA_PIN, LP_SCL_PIN, LP_I2C_HZ);

    PwmMeter::begin(kPwmChannels, sizeof(kPwmChannels) / sizeof(kPwmChannels[0]));
    Serial.printf("PWM-Messeingaenge: rot GPIO%d, gruen GPIO%d, blau GPIO%d\n",
                  PWM_PIN_R, PWM_PIN_G, PWM_PIN_B);

    Watchdog::begin(30);
    checkFactoryReset();
    Cfg::load();

    // Vor allem anderen, damit die LED schon waehrend der Initialisierung
    // etwas anzeigt -- sie haengt direkt am Prozessor und braucht weder I2C
    // noch Netzwerk.
    BoardLed::begin();
    BoardLed::set(StatusLed::State::Boot);

    // Der Watchdog laeuft ab hier, wird aber sonst nur in loop() gefuettert.
    // Mit angeschlossener HMI-Platine dauert der Start deutlich laenger --
    // der I2C-Scan geht ueber 126 Adressen, dazu Chip- und Sensorinit. Ohne
    // diese feed()-Aufrufe schlaegt er mitten im Startvorgang zu, und das
    // Geraet haengt in einer Neustartschleife, sobald die Platine dranhaengt.
    Watchdog::feed();
    i2cScan();
    Watchdog::feed();
    initChip();
    Watchdog::feed();
    initOpt();
    Watchdog::feed();

    if (chipOk) {
        StatusLed::begin(&lp);
        StatusLed::set(StatusLed::State::Boot);
    }

    // Umgebungslicht-Kopplung aus der Konfiguration uebernehmen (ab Werk an)
    autoBright = Cfg::get().autoBrightness && optOk;
    AutoBrightness::reset(testBrightness);
    Serial.printf("Umgebungslicht-Kopplung %s\n",
                  autoBright ? "an" : (optOk ? "aus" : "aus (kein Sensor)"));

    if (chipOk) {
        Display::begin(&lp);
        ChargeMirror::begin(&lp);
        RfidInput::begin(&lp);
        // Log_Scale_EN im LP5024: bei aktiver Spiegelung besser aus, sonst
        // wirkt die Wahrnehmungskorrektur zweimal -- einmal durch die
        // CIE-Rueckrechnung, einmal im Chip.
        lp.setLogScale(Cfg::get().lp5024LogScale);
        Serial.printf("LP5024 Log_Scale_EN %s\n",
                      Cfg::get().lp5024LogScale ? "an" : "aus");
    }

    Watchdog::feed();
    softStartBegin = millis();
    Net::begin();
    WebPages::begin();      // Routen anmelden, bevor der Server startet
    WebUi::begin();
    MqttClient::begin();
    Watchdog::feed();
    if (chipOk) dumpRegs();
    help();
}

void loop() {
    if (Serial.available()) {
        const char c = Serial.read();
        if (c == '\r' || c == '\n') return;

        if (!chipOk && c != 's' && c != 'i' && c != 'h' &&
                       c != 'p' && c != 'd' && c != 'w' &&
                       c != 'm' && c != 'b' && c != 'n' &&
                       c != 'x' && c != 'y' &&
                       c != 'c' && c != 'e' && c != 'o' &&
                       c != 'u' && c != 't' && c != 'z' &&
                       c != 'v' && c != 'f' && c != 'j' &&
                       c != 'k' && c != 'q' && c != 'L' &&
                       c != 'R' && c != 'T' && c != 'B' && c != 'N' && c != 'S' &&
                       c != 'O') {
            Serial.println(F("Chip nicht bereit -- erst 's' (Scan) und 'i' (Init)."));
            return;
        }

        switch (c) {
            case 'h': help();                break;
            case 's': i2cScan();             break;
            case 'r': dumpRegs();            break;
            case 'i': initChip();            break;
            case '1': testChannels();        break;
            case '2': testModules();         break;
            case '3': testBrightnessRamp();  break;
            case '4': testBank();            break;
            case '5': testRainbow();         break;
            case '6': testScale();           break;
            case '7': testWhite();           break;
            case 'a': runAll();              break;
            case 'p': I2CExplorer::identifyAll();  break;
            case 'm': PwmMeter::measureAll();      break;
            case 'b': PwmMeter::analyzeBlinkAll(); break;
            case 'n': PwmMeter::monitorRaw();      break;
            case 'd': {
                uint8_t a;
                if (readHexByte(F("Adresse"), a)) I2CExplorer::dump(a);
                break;
            }
            case 'w': {
                uint8_t a, n;
                if (readHexByte(F("Adresse"), a) && readHexByte(F("Anzahl Bytes"), n))
                    I2CExplorer::rawRead(a, n);
                break;
            }
            case 'x': {
                uint8_t a, r;
                if (readHexByte(F("Adresse"), a) && readHexByte(F("Register"), r))
                    I2CExplorer::probeReadStyles(a, r);
                break;
            }
            case 'c': optStatus();  break;
            case 'e': optSingle();  break;
            case 'o': optMonitor(); break;
            case 'u': autoDemo();   break;
            case 'g':
                if (chipOk) { LedGroups::setBrightness(lp, testBrightness);
                              LedGroups::selfTest(lp); }
                break;
            case 'z': LedGroups::printState(); break;
            case 'v': netInfo();        break;
            case 'f': Net::startPortal(); break;
            case 'k': ChargeMirror::printState(); break;
            case 'R': RfidInput::printState(); break;
            case 'T': RfidInput::forceActive(true, 10000); break;
            case 'B': BoardLed::printState(); Watchdog::printState(); break;
            case 'N': BoardLed::setEnabled(!BoardLed::enabled()); break;
            case 'O': BoardLed::selfTest(); Watchdog::feed(); break;
            case 'S': Watchdog::clearHistory(); break;
            case 'q': ChargeMirror::setEnabled(!ChargeMirror::enabled()); break;
            case 'L': {
                Config &cc = Cfg::get();
                cc.lp5024LogScale = !cc.lp5024LogScale;
                Cfg::save();
                if (chipOk) lp.setLogScale(cc.lp5024LogScale);
                Serial.printf("LP5024 Log_Scale_EN %s\n", cc.lp5024LogScale ? "an" : "aus");
                break;
            }
            case 'j': {
                // Prueft den Weg MQTT -> Display -> LP5024 ohne Broker
                Display::Command a; a.g = 255; a.ttlSec = 20;
                Display::Command b; b.r = 255; b.b = 255; b.blinkMs = 400; b.ttlSec = 20;
                Display::setCommand(LedGroups::CAR,  a);
                Display::setCommand(LedGroups::HOME, b);
                Serial.println(F("L_Car gruen, L_Home magenta blinkend, beide 20 s."));
                if (StatusLed::get() != StatusLed::State::Ok)
                    Serial.println(F("  Hinweis: L_Home zeigt gerade die Betriebsanzeige und hat Vorrang."));
                break;
            }
            case 't': autoToggle(); break;
            case 'y': {
                uint8_t a;
                if (readHexByte(F("Adresse"), a)) I2CExplorer::dump16(a);
                break;
            }
            case '0': lp.allOff(); autoLoop = false; Serial.println(F("aus")); break;
            case 'l':
                autoLoop = !autoLoop;
                if (!autoLoop) lp.allOff();
                else           lp.setAllBrightness(testBrightness);
                Serial.printf("Dauerlauf %s\n", autoLoop ? "an" : "aus");
                break;
            case '+':
                if (autoBright) { autoBright = false;
                                  Serial.println(F("Kopplung aus (manuelle Vorgabe).")); }
                testBrightness = (testBrightness > 235) ? 255 : testBrightness + 20;
                lp.setAllBrightness(testBrightness);
                Serial.printf("Helligkeit %u\n", testBrightness);
                break;
            case '-':
                if (autoBright) { autoBright = false;
                                  Serial.println(F("Kopplung aus (manuelle Vorgabe).")); }
                testBrightness = (testBrightness < 20) ? 0 : testBrightness - 20;
                lp.setAllBrightness(testBrightness);
                Serial.printf("Helligkeit %u\n", testBrightness);
                break;
            default:
                Serial.printf("unbekannt: '%c'  ('h' fuer Hilfe)\n", c);
                break;
        }
    }

    Watchdog::feed();

    Net::loop();
    WebUi::loop();
    MqttClient::loop();
    statusFromNet();
    StatusLed::tick();
    BoardLed::tick();
    Display::tick();
    ChargeMirror::tick();
    RfidInput::tick();
    Timekeeper::loop();

    softStartTick();
    i2cHealthTick();
    App::processJobs();
    autoTick();

    if (autoLoop) {
        static uint16_t phase = 0;
        static uint32_t last  = 0;
        if (millis() - last >= 20) {
            last = millis();
            rainbowStep(phase);
            phase = (phase + 2) % 360;
        }
    }
}
