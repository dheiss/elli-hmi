// ---------------------------------------------------------------------------
// LP5024.h -- Treiber fuer TI LP5024 / LP5018
//             24-Kanal (8x RGB) bzw. 18-Kanal (6x RGB) Konstantstrom-LED-Treiber
//
// Datenblatt: SLVSEB8C  https://www.ti.com/lit/ds/symlink/lp5024.pdf
//
// Die gesamte PWM-Erzeugung passiert in Hardware: 12 Bit bei 29 kHz pro Kanal
// (9 Bit echte PWM + 3 Bit Dithering). Der Treiber schreibt nur Register.
// ---------------------------------------------------------------------------
#pragma once

#include <Arduino.h>
#include <Wire.h>

class LP5024 {
public:
    // ---- Registerkarte (Table 7-4 im Datenblatt) --------------------------
    enum Reg : uint8_t {
        DEVICE_CONFIG0   = 0x00,   // Chip_EN
        DEVICE_CONFIG1   = 0x01,   // Log-Scale, PowerSave, AutoIncr, Dithering, IMax, GlobalOff
        LED_CONFIG0      = 0x02,   // Bank-Enable Bit pro RGB-Modul
        BANK_BRIGHTNESS  = 0x03,
        BANK_A_COLOR     = 0x04,
        BANK_B_COLOR     = 0x05,
        BANK_C_COLOR     = 0x06,
        LED0_BRIGHTNESS  = 0x07,   // .. LED7_BRIGHTNESS = 0x0E
        OUT0_COLOR       = 0x0F,   // .. OUT23_COLOR     = 0x26
        RESET            = 0x27    // 0xFF schreiben = alle Register auf Default
    };

    // ---- Bits in DEVICE_CONFIG1 (Default 0x3C) ----------------------------
    static constexpr uint8_t CFG1_LOG_SCALE_EN   = 1 << 5;
    static constexpr uint8_t CFG1_POWER_SAVE_EN  = 1 << 4;
    static constexpr uint8_t CFG1_AUTO_INCR_EN   = 1 << 3;
    static constexpr uint8_t CFG1_PWM_DITHER_EN  = 1 << 2;
    static constexpr uint8_t CFG1_MAX_CURRENT_35 = 1 << 1;   // 0 = 25.5 mA, 1 = 35 mA (VCC >= 3.3 V)
    static constexpr uint8_t CFG1_LED_GLOBAL_OFF = 1 << 0;

    static constexpr uint8_t CHIP_EN             = 1 << 6;   // in DEVICE_CONFIG0

    static constexpr uint8_t BROADCAST_ADDR      = 0x0C;     // schreibt auf alle LP50xx am Bus

    // Reihenfolge der Kanaele innerhalb eines RGB-Moduls.
    // OUT(3n+0/1/2). Falls deine LED anders verdrahtet ist, hier umstellen.
    enum ColorOrder : uint8_t { RGB, RBG, GRB, GBR, BRG, BGR };

    explicit LP5024(uint8_t address = 0x28, uint8_t numModules = 8)
        : _addr(address), _modules(numModules) {}

    // enPin = -1, wenn der EN-Pin fest auf VCC liegt
    bool begin(TwoWire &wire = Wire, int8_t enPin = -1);

    // ---- Grundlegendes -----------------------------------------------------
    bool     writeReg(uint8_t reg, uint8_t value);
    bool     writeRegs(uint8_t startReg, const uint8_t *data, size_t len);  // nutzt Auto-Increment
    bool     readReg(uint8_t reg, uint8_t &value);
    uint8_t  readReg(uint8_t reg);
    bool     isPresent();

    void     reset();                       // Software-Reset, danach chipEnable() noetig
    void     chipEnable(bool on = true);
    void     configure(uint8_t cfg1);       // rohes DEVICE_CONFIG1
    void     setLogScale(bool on);
    void     setDithering(bool on);
    void     setPowerSave(bool on);
    void     setMaxCurrent35mA(bool on);
    void     setGlobalOff(bool off);

    // ---- Einzelne Kanaele (0..23) -----------------------------------------
    void     setChannel(uint8_t channel, uint8_t value);
    void     setAllChannels(uint8_t value);

    // ---- RGB-Module (0..7) -------------------------------------------------
    void     setColorOrder(ColorOrder order) { _order = order; }
    void     setColor(uint8_t module, uint8_t r, uint8_t g, uint8_t b);
    void     setColorHSV(uint8_t module, uint16_t hueDeg, uint8_t sat, uint8_t val);
    void     setBrightness(uint8_t module, uint8_t brightness);   // LEDx_BRIGHTNESS
    void     setAllBrightness(uint8_t brightness);
    void     allOff();

    // ---- Bank-Modus --------------------------------------------------------
    // Module, deren Bit in der Maske gesetzt ist, folgen den BANK_*-Registern
    // statt ihren eigenen. Ideal fuer Faden vieler LEDs mit einem Schreibzugriff.
    void     setBankMask(uint8_t mask);
    void     setBankColor(uint8_t r, uint8_t g, uint8_t b);
    void     setBankBrightness(uint8_t brightness);

    uint8_t  address()    const { return _addr; }
    uint8_t  moduleCount()const { return _modules; }
    uint8_t  channelCount()const{ return _modules * 3; }

    static void hsvToRgb(uint16_t hueDeg, uint8_t sat, uint8_t val,
                         uint8_t &r, uint8_t &g, uint8_t &b);

private:
    uint8_t    _addr;
    uint8_t    _modules;
    TwoWire   *_wire  = nullptr;
    ColorOrder _order = RGB;

    void channelOffsets(uint8_t &i0, uint8_t &i1, uint8_t &i2) const;
};
