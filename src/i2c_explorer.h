// ---------------------------------------------------------------------------
// i2c_explorer.h -- Unbekannte I2C-Bausteine identifizieren
//
// Arbeitet ausschliesslich lesend. Es wird nichts in fremde Bausteine
// geschrieben, ausser den Registerzeigern und den paar Lesekommandos, die
// manche Sensoren zwingend brauchen (SHT3x/SHT4x). Ein Schreibzugriff auf ein
// unbekanntes Bauteil kann Ausgaenge schalten oder Kalibrierdaten
// ueberschreiben -- deshalb macht dieser Code das nicht.
// ---------------------------------------------------------------------------
#pragma once

#include <Arduino.h>
#include <Wire.h>

namespace I2CExplorer {

// Bus scannen und pro Adresse die plausiblen Kandidaten nennen
void scan(TwoWire &bus = Wire);

// Register 0x00..0xFF eines Bausteins auslesen und als Hexdump ausgeben.
// Erkennt dabei automatisch, ob der Baustein ueberhaupt einen Registerzeiger hat.
void dump(uint8_t addr, TwoWire &bus = Wire);

// Rohes Lesen ohne Registerzeiger -- fuer kommandobasierte Bausteine
void rawRead(uint8_t addr, uint8_t count, TwoWire &bus = Wire);

// Bekannte ID-Register abklopfen und melden, was passt
void identify(uint8_t addr, TwoWire &bus = Wire);

// identify() fuer jede auf dem Bus gefundene Adresse
void identifyAll(TwoWire &bus = Wire);

// Alle gaengigen Lesearten an einer Adresse durchprobieren und melden,
// welche funktioniert: Repeated Start vs. STOP zwischen Zeiger und Lesen,
// 1 oder 2 Byte, mit und ohne Wartezeit. Findet Bausteine, die sich dem
// Standard-Registerzugriff verweigern.
void probeReadStyles(uint8_t addr, uint8_t reg = 0x00, TwoWire &bus = Wire);

// Registerdump mit 16-Bit-Woertern statt Einzelbytes (MSB zuerst).
// Fuer Sensoren mit 16-Bit-Registersatz, z. B. OPT3001 oder TMP117.
void dump16(uint8_t addr, TwoWire &bus = Wire);

} // namespace I2CExplorer
