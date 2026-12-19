#include "i2c_explorer.h"

namespace I2CExplorer {

// ---------------------------------------------------------------------------
// Low-Level-Helfer
// ---------------------------------------------------------------------------
static bool present(uint8_t addr, TwoWire &bus) {
    bus.beginTransmission(addr);
    return bus.endTransmission() == 0;
}

// 8-Bit-Register lesen (Registerzeiger schreiben, Repeated Start, 1 Byte lesen)
static bool read8(uint8_t addr, uint8_t reg, uint8_t &out, TwoWire &bus) {
    bus.beginTransmission(addr);
    bus.write(reg);
    if (bus.endTransmission(false) != 0) return false;
    if (bus.requestFrom((int)addr, 1) != 1) return false;
    out = bus.read();
    return true;
}

// 16-Bit-Register, MSB zuerst (TI-Sensoren, z. B. OPT3001)
static bool read16be(uint8_t addr, uint8_t reg, uint16_t &out, TwoWire &bus) {
    bus.beginTransmission(addr);
    bus.write(reg);
    if (bus.endTransmission(false) != 0) return false;
    if (bus.requestFrom((int)addr, 2) != 2) return false;
    out = ((uint16_t)bus.read() << 8) | bus.read();
    return true;
}

// Sensirion-CRC8: Polynom 0x31, Startwert 0xFF
static uint8_t crc8_sensirion(const uint8_t *d, uint8_t n) {
    uint8_t crc = 0xFF;
    for (uint8_t i = 0; i < n; i++) {
        crc ^= d[i];
        for (uint8_t b = 0; b < 8; b++)
            crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x31) : (uint8_t)(crc << 1);
    }
    return crc;
}

// ---------------------------------------------------------------------------
// Adressbereiche: was sitzt ueblicherweise wo
// ---------------------------------------------------------------------------
static const char *addressHint(uint8_t a) {
    switch (a) {
        case 0x0C: return "LP50xx Broadcast, AK8963";
        case 0x10: return "VEML7700/VEML6030, BMM150";
        case 0x13: return "VCNL4000";
        case 0x18: case 0x19: return "LIS3DH, MCP9808";
        case 0x1C: case 0x1E: return "LIS3MDL, MMA8451";
        case 0x20: case 0x21: case 0x22: case 0x23:
        case 0x24: case 0x25: case 0x26: case 0x27:
            return (a == 0x23) ? "BH1750, PCF8574 I/O-Expander"
                               : "PCF8574 I/O-Expander, MCP23008/17";
        case 0x28: case 0x29: case 0x2A: case 0x2B:
            return "LP5018/LP5024, TSL2591, TCS34725, VL53L0X, LTR-329, CAP1188";
        case 0x30: return "MMC5983MA";
        case 0x33: return "MLX90640 Thermopile-Array";
        case 0x38: return "AHT10/AHT20, PCF8574A, TCA9534A";
        case 0x39: return "APDS-9960, AS7341, TSL2561";
        case 0x3A: return "MLX90632, PCF8574A";
        case 0x3B: return "PCF8574A, TCA9534A";
        case 0x3C: case 0x3D:
            return "SSD1306/SH1106 Display, PCF8574A / TCA9534A I/O-Expander";
        case 0x3E: case 0x3F: return "PCF8574A, TCA9534A";
        case 0x40: case 0x41: return "INA219/INA226, HDC1080, Si7021, PCA9685";
        case 0x44: case 0x45:
            return "OPT3001 Lichtsensor (TI), SHT3x/SHT4x, HDC302x, ISL29035";
        case 0x46: case 0x47: return "OPT3001 (TI), HDC302x";
        case 0x48: case 0x49: case 0x4A: case 0x4B:
            return "TMP117/TMP102, ADS1115, MAX44009, PCF8591";
        case 0x53: return "ADXL345";
        case 0x57: return "MAX3010x";
        case 0x5A: return "MLX90614, CCS811";
        case 0x5C: return "BH1750 (ADDR high), AM2320";
        case 0x68: case 0x69: return "MPU6050/9250, DS3231 RTC, ICM-20948";
        case 0x70: return "SHTC3, TCA9548A I2C-Multiplexer";
        case 0x76: case 0x77: return "BMP280/BME280/BME680";
        default:   return nullptr;
    }
}

// ---------------------------------------------------------------------------
// Bus-Recovery
// ---------------------------------------------------------------------------
// SDA und SCL werden als Open Drain nachgebildet: LOW aktiv treiben, HIGH
// ueber den Pull-up. Beide aktiv zu treiben waere ein Kurzschluss, sobald ein
// Slave gleichzeitig LOW zieht.
static inline void lineLow(uint8_t pin)   { pinMode(pin, OUTPUT); digitalWrite(pin, LOW); }
static inline void lineRelease(uint8_t pin){ pinMode(pin, INPUT_PULLUP); }

bool recoverBus(uint8_t sdaPin, uint8_t sclPin) {
    lineRelease(sdaPin);
    lineRelease(sclPin);
    delayMicroseconds(10);

    if (digitalRead(sdaPin) == HIGH) return false;   // Bus ist frei

    Serial.println(F("[i2c] SDA haengt auf Masse -- Bus wird befreit"));

    // Neun Takte: acht Datenbits plus das ACK, damit der Slave in jedem Fall
    // fertig wird.
    for (uint8_t i = 0; i < 9 && digitalRead(sdaPin) == LOW; i++) {
        lineLow(sclPin);
        delayMicroseconds(5);
        lineRelease(sclPin);
        delayMicroseconds(5);
    }

    // STOP: SDA geht von LOW auf HIGH, waehrend SCL HIGH ist
    lineLow(sdaPin);
    delayMicroseconds(5);
    lineRelease(sclPin);
    delayMicroseconds(5);
    lineRelease(sdaPin);
    delayMicroseconds(5);

    const bool ok = digitalRead(sdaPin) == HIGH;
    Serial.printf("[i2c] Bus %s\n", ok ? "wieder frei" : "haengt weiterhin");
    return true;
}

// ---------------------------------------------------------------------------
// Scan
// ---------------------------------------------------------------------------
void scan(TwoWire &bus) {
    Serial.println(F("\nI2C-Scan:"));
    uint8_t n = 0;
    for (uint8_t a = 1; a < 127; a++) {
        if (!present(a, bus)) continue;
        n++;
        Serial.printf("  0x%02X", a);
        const char *hint = addressHint(a);
        if (hint) Serial.printf("  moegliche Kandidaten: %s", hint);
        Serial.println();
    }
    if (!n) Serial.println(F("  nichts gefunden."));
    else    Serial.println(F("  'p' identifiziert die gefundenen Bausteine genauer."));
}

// ---------------------------------------------------------------------------
// Registerdump
// ---------------------------------------------------------------------------
void dump(uint8_t addr, TwoWire &bus) {
    if (!present(addr, bus)) {
        Serial.printf("\n0x%02X antwortet nicht.\n", addr);
        return;
    }
    Serial.printf("\nRegisterdump 0x%02X (nur lesend):\n", addr);
    Serial.println(F("      00 01 02 03 04 05 06 07  08 09 0A 0B 0C 0D 0E 0F   ASCII"));

    uint8_t  buf[256];
    bool     ok[256];
    uint16_t good = 0;

    for (uint16_t r = 0; r < 256; r++) {
        uint8_t v = 0;
        ok[r] = read8(addr, (uint8_t)r, v, bus);
        buf[r] = ok[r] ? v : 0xFF;
        if (ok[r]) good++;
        delayMicroseconds(200);
    }

    for (uint16_t row = 0; row < 256; row += 16) {
        Serial.printf("0x%02X  ", row);
        for (uint8_t c = 0; c < 16; c++) {
            if (c == 8) Serial.print(' ');
            if (ok[row + c]) Serial.printf("%02X ", buf[row + c]);
            else             Serial.print(F("-- "));
        }
        Serial.print(F("  "));
        for (uint8_t c = 0; c < 16; c++) {
            const uint8_t v = buf[row + c];
            Serial.print((ok[row + c] && v >= 32 && v < 127) ? (char)v : '.');
        }
        Serial.println();
    }

    // Heuristik: hat der Baustein ueberhaupt einen Registerzeiger?
    bool allSame = true;
    for (uint16_t r = 1; r < 256 && allSame; r++)
        if (buf[r] != buf[0] || ok[r] != ok[0]) allSame = false;

    Serial.println();
    if (good == 0) {
        Serial.println(F("  Keine Leseantwort. Der Baustein ist wahrscheinlich reines"));
        Serial.println(F("  Schreibziel -- typisch fuer Displaycontroller wie den SSD1306."));
    } else if (allSame) {
        Serial.printf ("  Alle 256 'Register' liefern denselben Wert 0x%02X.\n", buf[0]);
        Serial.println(F("  Der Baustein hat also keinen Registerzeiger. Typisch fuer"));
        Serial.println(F("  I/O-Expander (PCF8574/PCF8574A) -- der Wert ist dann der"));
        Serial.println(F("  aktuelle Portzustand. Gegenprobe: Pin am Bauteil auf GND"));
        Serial.println(F("  ziehen, nochmal dumpen, der Wert muss sich aendern."));
    } else {
        Serial.printf ("  %u von 256 Registern lesbar, unterschiedliche Werte ->\n", good);
        Serial.println(F("  echter Registersatz. Konstante, auffaellige Werte in hohen"));
        Serial.println(F("  Registern (0x7E/0x7F, 0xD0, 0xC0) sind oft die Chip-ID."));
    }
}

// ---------------------------------------------------------------------------
// Rohes Lesen ohne Registerzeiger
// ---------------------------------------------------------------------------
void rawRead(uint8_t addr, uint8_t count, TwoWire &bus) {
    if (count == 0 || count > 32) count = 8;
    Serial.printf("\nRohlesen 0x%02X, %u Byte:\n  ", addr, count);
    const int got = bus.requestFrom((int)addr, (int)count);
    if (got <= 0) { Serial.println(F("keine Antwort.")); return; }
    for (int i = 0; i < got; i++) Serial.printf("%02X ", bus.read());
    Serial.println();
}

// ---------------------------------------------------------------------------
// Identifikation ueber bekannte ID-Register
// ---------------------------------------------------------------------------
struct IdProbe {
    uint8_t     reg;        // Registeradresse (inkl. eventuellem Kommandobit)
    uint8_t     expect;     // erwarteter Wert
    uint8_t     mask;       // welche Bits vergleichen
    const char *name;
};

// 8-Bit-ID-Register. Die Kommandobits (0x80 bei TSL/TCS, 0xA0 bei TSL2591)
// sind in reg bereits enthalten.
static const IdProbe kProbes[] = {
    { 0xB2, 0x50, 0xFF, "TSL2591 Lichtsensor" },
    { 0x92, 0x44, 0xFF, "TCS34725 Farbsensor" },
    { 0x92, 0x4D, 0xFF, "TCS34727 Farbsensor" },
    { 0x92, 0xAB, 0xFF, "APDS-9960 Gesten-/Lichtsensor" },
    { 0xC0, 0xEE, 0xFF, "VL53L0X Time-of-Flight" },
    { 0x86, 0xA0, 0xF0, "LTR-329/LTR-303 Lichtsensor" },
    { 0x8A, 0x50, 0xF0, "TSL2561 Lichtsensor" },
    { 0xD0, 0x60, 0xFF, "BME280 (Temp/Feuchte/Druck)" },
    { 0xD0, 0x58, 0xFF, "BMP280 (Temp/Druck)" },
    { 0xD0, 0x61, 0xFF, "BME680" },
    { 0x75, 0x68, 0xFF, "MPU6050 IMU" },
    { 0x0F, 0x33, 0xFF, "LIS3DH Beschleunigungssensor" },
};

void identify(uint8_t addr, TwoWire &bus) {
    Serial.printf("\n--- 0x%02X ---\n", addr);
    if (!present(addr, bus)) { Serial.println(F("  antwortet nicht.")); return; }

    bool hit = false;

    // --- TI-Sensoren mit 16-Bit-Registern: OPT3001/OPT3002/OPT3004 ---------
    if (addr >= 0x44 && addr <= 0x47) {
        uint16_t man = 0, dev = 0;
        if (read16be(addr, 0x7E, man, bus) && read16be(addr, 0x7F, dev, bus)) {
            Serial.printf("  Reg 0x7E = 0x%04X   Reg 0x7F = 0x%04X\n", man, dev);
            if (man == 0x5449) {   // ASCII "TI"
                Serial.println(F("  Hersteller-ID 0x5449 = \"TI\" -> Texas Instruments"));
                switch (dev) {
                    case 0x3001: Serial.println(F("  >> OPT3001  Umgebungslichtsensor")); hit = true; break;
                    case 0x3002: Serial.println(F("  >> OPT3002  Lichtsensor (breitbandig)")); hit = true; break;
                    default:     Serial.printf ("  >> TI-Sensor, Device-ID 0x%04X\n", dev); hit = true; break;
                }
            }
        }
    }

    // --- Sensirion SHT3x: Statusregister 0xF32D mit CRC ---------------------
    if (!hit && (addr == 0x44 || addr == 0x45)) {
        bus.beginTransmission(addr);
        bus.write(0xF3); bus.write(0x2D);
        if (bus.endTransmission() == 0) {
            delay(2);
            if (bus.requestFrom((int)addr, 3) == 3) {
                uint8_t d[3];
                for (uint8_t i = 0; i < 3; i++) d[i] = bus.read();
                if (crc8_sensirion(d, 2) == d[2]) {
                    Serial.printf("  >> SHT3x Temperatur-/Feuchtesensor (Status 0x%02X%02X, CRC ok)\n", d[0], d[1]);
                    hit = true;
                }
            }
        }
    }

    // --- Sensirion SHT4x: Seriennummer 0x89 mit CRC -------------------------
    if (!hit && addr >= 0x44 && addr <= 0x46) {
        bus.beginTransmission(addr);
        bus.write(0x89);
        if (bus.endTransmission() == 0) {
            delay(10);
            if (bus.requestFrom((int)addr, 6) == 6) {
                uint8_t d[6];
                for (uint8_t i = 0; i < 6; i++) d[i] = bus.read();
                if (crc8_sensirion(&d[0], 2) == d[2] && crc8_sensirion(&d[3], 2) == d[5]) {
                    Serial.printf("  >> SHT4x Temperatur-/Feuchtesensor (Serien-Nr %02X%02X%02X%02X)\n",
                                  d[0], d[1], d[3], d[4]);
                    hit = true;
                }
            }
        }
    }

    // --- TMP117: 16-Bit Device-ID in Register 0x0F -------------------------
    if (!hit && addr >= 0x48 && addr <= 0x4B) {
        uint16_t id = 0;
        if (read16be(addr, 0x0F, id, bus) && (id & 0x0FFF) == 0x0117) {
            Serial.println(F("  >> TMP117 Praezisions-Temperatursensor (TI)"));
            hit = true;
        }
    }

    // --- Klassische 8-Bit-ID-Register --------------------------------------
    if (!hit) {
        for (const IdProbe &p : kProbes) {
            uint8_t v = 0;
            if (read8(addr, p.reg, v, bus) && (v & p.mask) == (p.expect & p.mask)) {
                Serial.printf("  Reg 0x%02X = 0x%02X\n", p.reg, v);
                Serial.printf("  >> %s\n", p.name);
                hit = true;
                break;
            }
        }
    }

    if (!hit) {
        Serial.println(F("  Keine bekannte ID gefunden."));
        const char *hint = addressHint(addr);
        if (hint) Serial.printf("  Ueblich auf dieser Adresse: %s\n", hint);
        Serial.println(F("  Weiter mit 'd' (Registerdump) und 'w' (Rohlesen)."));
    }
}

void identifyAll(TwoWire &bus) {
    Serial.println(F("\nIdentifiziere alle gefundenen Bausteine ..."));
    for (uint8_t a = 1; a < 127; a++)
        if (present(a, bus)) identify(a, bus);
    Serial.println(F("\nHinweis: das sind Verdachtsdiagnosen anhand von ID-Registern."));
    Serial.println(F("Die Beschriftung auf dem Chip ist immer die zuverlaessigere Quelle."));
}


// ---------------------------------------------------------------------------
// Lesearten durchprobieren
// ---------------------------------------------------------------------------
// Variante A: Zeiger schreiben, Repeated Start, N Byte lesen  (Standard)
// Variante B: Zeiger schreiben, STOP, kurze Pause, N Byte lesen
// Variante C: ohne Zeiger, direkt N Byte lesen
// ---------------------------------------------------------------------------
static bool tryRepeatedStart(uint8_t addr, uint8_t reg, uint8_t n,
                             uint8_t *out, TwoWire &bus) {
    bus.beginTransmission(addr);
    bus.write(reg);
    if (bus.endTransmission(false) != 0) return false;
    if (bus.requestFrom((int)addr, (int)n) != n) return false;
    for (uint8_t i = 0; i < n; i++) out[i] = bus.read();
    return true;
}

static bool tryStopBetween(uint8_t addr, uint8_t reg, uint8_t n,
                           uint8_t *out, uint16_t waitMs, TwoWire &bus) {
    bus.beginTransmission(addr);
    bus.write(reg);
    if (bus.endTransmission(true) != 0) return false;
    if (waitMs) delay(waitMs);
    if (bus.requestFrom((int)addr, (int)n) != n) return false;
    for (uint8_t i = 0; i < n; i++) out[i] = bus.read();
    return true;
}

static bool tryPlainRead(uint8_t addr, uint8_t n, uint8_t *out, TwoWire &bus) {
    if (bus.requestFrom((int)addr, (int)n) != n) return false;
    for (uint8_t i = 0; i < n; i++) out[i] = bus.read();
    return true;
}

static void showBytes(const char *label, bool ok, const uint8_t *d, uint8_t n) {
    Serial.printf("  %-34s ", label);
    if (!ok) { Serial.println(F("keine Antwort")); return; }
    for (uint8_t i = 0; i < n; i++) Serial.printf("%02X ", d[i]);
    Serial.println();
}

void probeReadStyles(uint8_t addr, uint8_t reg, TwoWire &bus) {
    Serial.printf("\nLesearten an 0x%02X, Register 0x%02X:\n", addr, reg);
    if (!present(addr, bus)) { Serial.println(F("  Adresse antwortet nicht.")); return; }

    uint8_t d[4];
    bool ok;

    ok = tryRepeatedStart(addr, reg, 1, d, bus);
    showBytes("Repeated Start, 1 Byte", ok, d, 1);

    ok = tryRepeatedStart(addr, reg, 2, d, bus);
    showBytes("Repeated Start, 2 Byte", ok, d, 2);

    ok = tryStopBetween(addr, reg, 1, d, 0, bus);
    showBytes("STOP dazwischen, 1 Byte", ok, d, 1);

    ok = tryStopBetween(addr, reg, 2, d, 0, bus);
    showBytes("STOP dazwischen, 2 Byte", ok, d, 2);

    ok = tryStopBetween(addr, reg, 2, d, 20, bus);
    showBytes("STOP + 20 ms Pause, 2 Byte", ok, d, 2);

    ok = tryPlainRead(addr, 1, d, bus);
    showBytes("ohne Zeiger, 1 Byte", ok, d, 1);

    ok = tryPlainRead(addr, 2, d, bus);
    showBytes("ohne Zeiger, 2 Byte", ok, d, 2);

    ok = tryPlainRead(addr, 3, d, bus);
    showBytes("ohne Zeiger, 3 Byte (CRC-Format)", ok, d, 3);

    Serial.println(F("  Funktioniert NUR die 2-Byte-Variante, hat der Baustein"));
    Serial.println(F("  16-Bit-Register -> weiter mit 'y' (16-Bit-Dump)."));
    Serial.println(F("  Geht nur \"ohne Zeiger\", ist er kommandobasiert."));
    Serial.println(F("  Geht gar nichts, probiere 100 kHz Bustakt."));
}

// ---------------------------------------------------------------------------
// 16-Bit-Registerdump
// ---------------------------------------------------------------------------
void dump16(uint8_t addr, TwoWire &bus) {
    if (!present(addr, bus)) {
        Serial.printf("\n0x%02X antwortet nicht.\n", addr);
        return;
    }
    Serial.printf("\n16-Bit-Registerdump 0x%02X (MSB zuerst):\n", addr);

    uint16_t val[256];
    bool     ok[256];
    uint16_t good = 0;

    for (uint16_t r = 0; r < 256; r++) {
        uint16_t v = 0;
        ok[r] = read16be(addr, (uint8_t)r, v, bus);
        val[r] = v;
        if (ok[r]) good++;
        delayMicroseconds(200);
    }

    for (uint16_t row = 0; row < 256; row += 8) {
        bool any = false;
        for (uint8_t c = 0; c < 8; c++) if (ok[row + c] && val[row + c]) any = true;
        if (!any && row >= 0x40) continue;     // leere Bereiche ueberspringen
        Serial.printf("0x%02X  ", row);
        for (uint8_t c = 0; c < 8; c++) {
            if (ok[row + c]) Serial.printf("%04X ", val[row + c]);
            else             Serial.print(F("---- "));
        }
        Serial.println();
    }

    Serial.printf("\n  %u von 256 Registern lesbar.\n", good);
    if (good) {
        Serial.println(F("  Bei TI-Sensoren steht in 0x7E die Hersteller-ID (0x5449 = \"TI\")"));
        Serial.println(F("  und in 0x7F die Device-ID. 'p' wertet das direkt aus."));
    }
}

} // namespace I2CExplorer
