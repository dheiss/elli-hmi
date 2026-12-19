#include "LP5024.h"

bool LP5024::begin(TwoWire &wire, int8_t enPin) {
    _wire = &wire;

    if (enPin >= 0) {
        pinMode(enPin, OUTPUT);
        digitalWrite(enPin, LOW);
        delay(2);
        digitalWrite(enPin, HIGH);
        delay(5);               // t_EN: interne Rails hochfahren lassen
    }

    if (!isPresent()) return false;

    chipEnable(true);
    // Default 0x3C: Log-Scale, PowerSave, AutoIncrement und Dithering aktiv
    configure(CFG1_LOG_SCALE_EN | CFG1_POWER_SAVE_EN |
              CFG1_AUTO_INCR_EN | CFG1_PWM_DITHER_EN);
    allOff();
    return true;
}

// ---------------------------------------------------------------------------
// Bus-Zugriffe
// ---------------------------------------------------------------------------
bool LP5024::writeReg(uint8_t reg, uint8_t value) {
    if (!_wire) return false;
    _wire->beginTransmission(_addr);
    _wire->write(reg);
    _wire->write(value);
    return _wire->endTransmission() == 0;
}

bool LP5024::writeRegs(uint8_t startReg, const uint8_t *data, size_t len) {
    if (!_wire || len == 0) return false;
    _wire->beginTransmission(_addr);
    _wire->write(startReg);
    _wire->write(data, len);          // Auto_Incr_EN muss gesetzt sein
    return _wire->endTransmission() == 0;
}

bool LP5024::readReg(uint8_t reg, uint8_t &value) {
    if (!_wire) return false;
    _wire->beginTransmission(_addr);
    _wire->write(reg);
    if (_wire->endTransmission(false) != 0) return false;   // Repeated Start
    if (_wire->requestFrom((int)_addr, 1) != 1) return false;
    value = _wire->read();
    return true;
}

uint8_t LP5024::readReg(uint8_t reg) {
    uint8_t v = 0;
    readReg(reg, v);
    return v;
}

bool LP5024::isPresent() {
    if (!_wire) return false;
    _wire->beginTransmission(_addr);
    return _wire->endTransmission() == 0;
}

// ---------------------------------------------------------------------------
// Konfiguration
// ---------------------------------------------------------------------------
void LP5024::reset() {
    writeReg(RESET, 0xFF);
    delay(5);
}

void LP5024::chipEnable(bool on) {
    writeReg(DEVICE_CONFIG0, on ? CHIP_EN : 0x00);
    delay(1);
}

void LP5024::configure(uint8_t cfg1) {
    writeReg(DEVICE_CONFIG1, cfg1);
}

static inline uint8_t setBit(uint8_t v, uint8_t mask, bool on) {
    return on ? (v | mask) : (v & (uint8_t)~mask);
}

void LP5024::setLogScale(bool on)       { configure(setBit(readReg(DEVICE_CONFIG1), CFG1_LOG_SCALE_EN,   on)); }
void LP5024::setDithering(bool on)      { configure(setBit(readReg(DEVICE_CONFIG1), CFG1_PWM_DITHER_EN,  on)); }
void LP5024::setPowerSave(bool on)      { configure(setBit(readReg(DEVICE_CONFIG1), CFG1_POWER_SAVE_EN,  on)); }
void LP5024::setMaxCurrent35mA(bool on) { configure(setBit(readReg(DEVICE_CONFIG1), CFG1_MAX_CURRENT_35, on)); }
void LP5024::setGlobalOff(bool off)     { configure(setBit(readReg(DEVICE_CONFIG1), CFG1_LED_GLOBAL_OFF, off)); }

// ---------------------------------------------------------------------------
// Kanaele
// ---------------------------------------------------------------------------
void LP5024::setChannel(uint8_t channel, uint8_t value) {
    if (channel >= channelCount()) return;
    writeReg(OUT0_COLOR + channel, value);
}

void LP5024::setAllChannels(uint8_t value) {
    uint8_t buf[24];
    memset(buf, value, sizeof(buf));
    writeRegs(OUT0_COLOR, buf, channelCount());
}

void LP5024::channelOffsets(uint8_t &i0, uint8_t &i1, uint8_t &i2) const {
    switch (_order) {
        case RGB: i0 = 0; i1 = 1; i2 = 2; break;
        case RBG: i0 = 0; i1 = 2; i2 = 1; break;
        case GRB: i0 = 1; i1 = 0; i2 = 2; break;
        case GBR: i0 = 2; i1 = 0; i2 = 1; break;
        case BRG: i0 = 1; i1 = 2; i2 = 0; break;
        case BGR: i0 = 2; i1 = 1; i2 = 0; break;
        default:  i0 = 0; i1 = 1; i2 = 2; break;
    }
}

void LP5024::setColor(uint8_t module, uint8_t r, uint8_t g, uint8_t b) {
    if (module >= _modules) return;
    uint8_t ir, ig, ib;
    channelOffsets(ir, ig, ib);
    uint8_t buf[3];
    buf[ir] = r;
    buf[ig] = g;
    buf[ib] = b;
    writeRegs(OUT0_COLOR + module * 3, buf, 3);
}

void LP5024::setColorHSV(uint8_t module, uint16_t hueDeg, uint8_t sat, uint8_t val) {
    uint8_t r, g, b;
    hsvToRgb(hueDeg, sat, val, r, g, b);
    setColor(module, r, g, b);
}

void LP5024::setBrightness(uint8_t module, uint8_t brightness) {
    if (module >= _modules) return;
    writeReg(LED0_BRIGHTNESS + module, brightness);
}

void LP5024::setAllBrightness(uint8_t brightness) {
    uint8_t buf[8];
    memset(buf, brightness, sizeof(buf));
    writeRegs(LED0_BRIGHTNESS, buf, _modules);
}

void LP5024::allOff() {
    setAllChannels(0);
}

// ---------------------------------------------------------------------------
// Bank-Modus
// ---------------------------------------------------------------------------
void LP5024::setBankMask(uint8_t mask)          { writeReg(LED_CONFIG0, mask); }
void LP5024::setBankBrightness(uint8_t value)   { writeReg(BANK_BRIGHTNESS, value); }

void LP5024::setBankColor(uint8_t r, uint8_t g, uint8_t b) {
    uint8_t ir, ig, ib;
    channelOffsets(ir, ig, ib);
    uint8_t buf[3];
    buf[ir] = r;
    buf[ig] = g;
    buf[ib] = b;
    writeRegs(BANK_A_COLOR, buf, 3);   // Bank A/B/C liegen fortlaufend ab 0x04
}

// ---------------------------------------------------------------------------
// Hilfsfunktion
// ---------------------------------------------------------------------------
void LP5024::hsvToRgb(uint16_t hueDeg, uint8_t sat, uint8_t val,
                      uint8_t &r, uint8_t &g, uint8_t &b) {
    hueDeg %= 360;
    const uint8_t  region    = hueDeg / 60;
    const uint16_t remainder = (hueDeg % 60) * 255 / 60;

    const uint8_t p = (uint16_t)val * (255 - sat) / 255;
    const uint8_t q = (uint16_t)val * (255 - ((uint32_t)sat * remainder) / 255) / 255;
    const uint8_t t = (uint16_t)val * (255 - ((uint32_t)sat * (255 - remainder)) / 255) / 255;

    switch (region) {
        case 0: r = val; g = t;   b = p;   break;
        case 1: r = q;   g = val; b = p;   break;
        case 2: r = p;   g = val; b = t;   break;
        case 3: r = p;   g = q;   b = val; break;
        case 4: r = t;   g = p;   b = val; break;
        default:r = val; g = p;   b = q;   break;
    }
}
