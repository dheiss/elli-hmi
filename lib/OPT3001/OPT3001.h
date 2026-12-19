// ---------------------------------------------------------------------------
// OPT3001.h -- Treiber fuer den TI OPT3001 Umgebungslichtsensor
//
// Datenblatt: SBOS681  https://www.ti.com/lit/ds/symlink/opt3001.pdf
//
// Der Sensor hat ausschliesslich 16-Bit-Register, MSB zuerst. Ein Lesezugriff
// mit nur einem Byte wird mit NACK quittiert -- deshalb scheitert ein
// klassischer Byte-Registerdump an diesem Baustein.
//
// Adressen: 0x44 (ADDR auf GND), 0x45 (VDD), 0x46 (SDA), 0x47 (SCL).
// Nur die unteren vier Adressbits des Registerzeigers werden dekodiert, der
// Registersatz wiederholt sich also alle 16 Adressen.
//
// Nach dem Einschalten steht der Sensor im Shutdown und misst nicht. Erst
// startContinuous() oder singleShot() liefert Werte.
// ---------------------------------------------------------------------------
#pragma once

#include <Arduino.h>
#include <Wire.h>

class OPT3001 {
public:
    enum Reg : uint8_t {
        RESULT     = 0x00,
        CONFIG     = 0x01,
        LOW_LIMIT  = 0x02,
        HIGH_LIMIT = 0x03,
        MANUF_ID   = 0x7E,   // 0x5449 = "TI"
        DEVICE_ID  = 0x7F    // 0x3001
    };

    static constexpr uint16_t MANUF_ID_TI     = 0x5449;
    static constexpr uint16_t DEVICE_ID_3001  = 0x3001;
    static constexpr uint16_t CONFIG_RESET    = 0xC810;

    // Bits im Konfigurationsregister
    static constexpr uint16_t CFG_RANGE_MASK  = 0xF000;  // RN[3:0]
    static constexpr uint16_t CFG_RANGE_AUTO  = 0xC000;  // automatische Bereichswahl
    static constexpr uint16_t CFG_CT_800MS    = 0x0800;  // 0 = 100 ms, 1 = 800 ms
    static constexpr uint16_t CFG_MODE_MASK   = 0x0600;  // M[1:0]
    static constexpr uint16_t CFG_MODE_SHUTDN = 0x0000;
    static constexpr uint16_t CFG_MODE_SINGLE = 0x0200;
    static constexpr uint16_t CFG_MODE_CONT   = 0x0600;
    static constexpr uint16_t CFG_OVF         = 0x0100;  // Messbereich ueberschritten
    static constexpr uint16_t CFG_CRF         = 0x0080;  // Conversion Ready, loescht beim Lesen
    static constexpr uint16_t CFG_FLAG_HIGH   = 0x0040;
    static constexpr uint16_t CFG_FLAG_LOW    = 0x0020;
    static constexpr uint16_t CFG_LATCH       = 0x0010;

    enum ConvTime : uint8_t { CT_100MS, CT_800MS };

    explicit OPT3001(uint8_t address = 0x44) : _addr(address) {}

    bool begin(TwoWire &wire = Wire);
    bool isPresent();

    bool     readReg(uint8_t reg, uint16_t &value);
    uint16_t readReg(uint8_t reg);
    bool     writeReg(uint8_t reg, uint16_t value);

    // Identifikation: true nur, wenn Hersteller- UND Device-ID passen
    bool identify(uint16_t &manuf, uint16_t &device);

    bool startContinuous(ConvTime ct = CT_800MS);
    bool shutdown();

    // Eine Einzelmessung anstossen und auf das Ergebnis warten
    bool singleShot(float &lux, ConvTime ct = CT_800MS);

    // Letztes Ergebnis aus dem Result-Register lesen
    bool readLux(float &lux);

    // Rohwert lesen und selbst umrechnen
    bool readRaw(uint16_t &raw);
    static float rawToLux(uint16_t raw);

    bool conversionReady();
    bool overflow();

    uint16_t address() const { return _addr; }

    // Konfigurationsregister in Klartext ausgeben
    static void printConfig(uint16_t cfg);

private:
    uint8_t  _addr;
    TwoWire *_wire = nullptr;
};
