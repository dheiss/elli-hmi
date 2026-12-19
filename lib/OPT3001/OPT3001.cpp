#include "OPT3001.h"

bool OPT3001::begin(TwoWire &wire) {
    _wire = &wire;
    if (!isPresent()) return false;
    uint16_t m = 0, d = 0;
    return identify(m, d);
}

bool OPT3001::isPresent() {
    if (!_wire) return false;
    _wire->beginTransmission(_addr);
    return _wire->endTransmission() == 0;
}

// ---------------------------------------------------------------------------
// Registerzugriff, immer 16 Bit, MSB zuerst
// ---------------------------------------------------------------------------
bool OPT3001::readReg(uint8_t reg, uint16_t &value) {
    if (!_wire) return false;
    _wire->beginTransmission(_addr);
    _wire->write(reg);
    if (_wire->endTransmission(false) != 0) return false;
    if (_wire->requestFrom((int)_addr, 2) != 2) return false;
    const uint8_t hi = _wire->read();
    const uint8_t lo = _wire->read();
    value = ((uint16_t)hi << 8) | lo;
    return true;
}

uint16_t OPT3001::readReg(uint8_t reg) {
    uint16_t v = 0;
    readReg(reg, v);
    return v;
}

bool OPT3001::writeReg(uint8_t reg, uint16_t value) {
    if (!_wire) return false;
    _wire->beginTransmission(_addr);
    _wire->write(reg);
    _wire->write((uint8_t)(value >> 8));
    _wire->write((uint8_t)(value & 0xFF));
    return _wire->endTransmission() == 0;
}

bool OPT3001::identify(uint16_t &manuf, uint16_t &device) {
    if (!readReg(MANUF_ID, manuf))  return false;
    if (!readReg(DEVICE_ID, device)) return false;
    return manuf == MANUF_ID_TI && device == DEVICE_ID_3001;
}

// ---------------------------------------------------------------------------
// Betriebsarten
// ---------------------------------------------------------------------------
bool OPT3001::startContinuous(ConvTime ct) {
    uint16_t cfg = CFG_RANGE_AUTO | CFG_MODE_CONT | CFG_LATCH;
    if (ct == CT_800MS) cfg |= CFG_CT_800MS;
    return writeReg(CONFIG, cfg);
}

bool OPT3001::shutdown() {
    uint16_t cfg = 0;
    if (!readReg(CONFIG, cfg)) return false;
    cfg = (cfg & ~CFG_MODE_MASK) | CFG_MODE_SHUTDN;
    return writeReg(CONFIG, cfg);
}

bool OPT3001::singleShot(float &lux, ConvTime ct) {
    uint16_t cfg = CFG_RANGE_AUTO | CFG_MODE_SINGLE | CFG_LATCH;
    if (ct == CT_800MS) cfg |= CFG_CT_800MS;
    if (!writeReg(CONFIG, cfg)) return false;

    // Wandlungszeit plus Reserve abwarten, dabei auf das CRF-Bit pollen
    const uint32_t limit = (ct == CT_800MS ? 900 : 200);
    const uint32_t t0    = millis();
    while (millis() - t0 < limit) {
        delay(10);
        uint16_t st = 0;
        if (!readReg(CONFIG, st)) return false;
        if (st & CFG_CRF) return readLux(lux);
    }
    return false;   // keine Wandlung fertig geworden
}

bool OPT3001::readRaw(uint16_t &raw) {
    return readReg(RESULT, raw);
}

float OPT3001::rawToLux(uint16_t raw) {
    const uint8_t  exponent = (raw >> 12) & 0x0F;
    const uint16_t mantissa = raw & 0x0FFF;
    return 0.01f * (float)(1UL << exponent) * (float)mantissa;
}

bool OPT3001::readLux(float &lux) {
    uint16_t raw = 0;
    if (!readRaw(raw)) return false;
    lux = rawToLux(raw);
    return true;
}

bool OPT3001::conversionReady() { return (readReg(CONFIG) & CFG_CRF) != 0; }
bool OPT3001::overflow()        { return (readReg(CONFIG) & CFG_OVF) != 0; }

// ---------------------------------------------------------------------------
// Konfiguration in Klartext
// ---------------------------------------------------------------------------
void OPT3001::printConfig(uint16_t cfg) {
    Serial.printf("  CONFIG = 0x%04X", cfg);
    if (cfg == CONFIG_RESET) Serial.print(F("   (Reset-Wert, Sensor unberuehrt)"));
    Serial.println();

    const uint8_t rn = (cfg & CFG_RANGE_MASK) >> 12;
    Serial.printf("    Messbereich   %s\n",
                  rn == 0x0C ? "automatisch" : "fest eingestellt");
    Serial.printf("    Wandlungszeit %s\n", (cfg & CFG_CT_800MS) ? "800 ms" : "100 ms");

    switch (cfg & CFG_MODE_MASK) {
        case CFG_MODE_SHUTDN: Serial.println(F("    Betriebsart   Shutdown (misst nicht)")); break;
        case CFG_MODE_SINGLE: Serial.println(F("    Betriebsart   Einzelmessung"));          break;
        default:              Serial.println(F("    Betriebsart   Dauermessung"));           break;
    }

    if (cfg & CFG_OVF)       Serial.println(F("    ! Messbereich ueberschritten"));
    if (cfg & CFG_CRF)       Serial.println(F("    Wandlung fertig"));
    if (cfg & CFG_FLAG_HIGH) Serial.println(F("    obere Schwelle ueberschritten"));
    if (cfg & CFG_FLAG_LOW)  Serial.println(F("    untere Schwelle unterschritten"));
}
