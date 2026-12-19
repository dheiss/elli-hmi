#include "led_groups.h"

namespace LedGroups {

// Modulzuordnung laut Bestueckung der HMI-Platine
static const uint8_t kModules[COUNT][2] = {
    { 7, 0 },   // CHARGE
    { 5, 1 },   // CAR
    { 6, 2 },   // HOME
    { 3, 4 },   // RFID
};

static const char *const kNames[COUNT] = {
    "L_Charge", "L_Car", "L_Home", "L_RFID"
};

static Rgb     s_color[COUNT];
static uint8_t s_brightness = 255;

const char    *name(Group grp)    { return grp < COUNT ? kNames[grp] : "?"; }
const uint8_t *modules(Group grp) { return kModules[grp < COUNT ? grp : 0]; }
Rgb            color(Group grp)   { return grp < COUNT ? s_color[grp] : Rgb{}; }
uint8_t        brightness()       { return s_brightness; }

void setColor(LP5024 &lp, Group grp, const Rgb &c) {
    if (grp >= COUNT) return;
    s_color[grp] = c;
    lp.setColor(kModules[grp][0], c.r, c.g, c.b);
    lp.setColor(kModules[grp][1], c.r, c.g, c.b);
}

void setColor(LP5024 &lp, Group grp, uint8_t r, uint8_t g, uint8_t b) {
    setColor(lp, grp, Rgb{r, g, b});
}

static bool    s_ownBright[COUNT] = { false, false, false, false };
static uint8_t s_groupBright[COUNT] = { 255, 255, 255, 255 };

void setBrightness(LP5024 &lp, uint8_t value) {
    s_brightness = value;
    // Gruppen mit eigener Helligkeit werden von der globalen Regelung ausgespart
    for (uint8_t g = 0; g < COUNT; g++) {
        if (s_ownBright[g]) continue;
        lp.setBrightness(kModules[g][0], value);
        lp.setBrightness(kModules[g][1], value);
    }
}

void setGroupBrightness(LP5024 &lp, Group grp, uint8_t value) {
    if (grp >= COUNT) return;
    s_ownBright[grp]   = true;
    s_groupBright[grp] = value;
    lp.setBrightness(kModules[grp][0], value);
    lp.setBrightness(kModules[grp][1], value);
}

void releaseGroupBrightness(LP5024 &lp, Group grp) {
    if (grp >= COUNT || !s_ownBright[grp]) return;
    s_ownBright[grp] = false;
    lp.setBrightness(kModules[grp][0], s_brightness);
    lp.setBrightness(kModules[grp][1], s_brightness);
}

bool hasGroupBrightness(Group grp) { return grp < COUNT && s_ownBright[grp]; }

void allOff(LP5024 &lp) {
    for (uint8_t i = 0; i < COUNT; i++) setColor(lp, (Group)i, Rgb{0, 0, 0});
}

void selfTest(LP5024 &lp, uint16_t msPerStep) {
    static const Rgb kSteps[] = {
        {255,   0,   0}, {  0, 255,   0}, {  0,   0, 255}, {255, 255, 255}
    };
    static const char *const kStepNames[] = { "rot", "gruen", "blau", "weiss" };

    Serial.println(F("\nGruppentest:"));
    allOff(lp);
    for (uint8_t g = 0; g < COUNT; g++) {
        const Group grp = (Group)g;
        Serial.printf("  %-9s (LED%u + LED%u)  ",
                      name(grp), kModules[g][0], kModules[g][1]);
        for (uint8_t s = 0; s < 4; s++) {
            Serial.printf("%s ", kStepNames[s]);
            setColor(lp, grp, kSteps[s]);
            delay(msPerStep);
        }
        setColor(lp, grp, Rgb{0, 0, 0});
        Serial.println();
    }
    Serial.println(F("  Jede Gruppe muss an ZWEI Stellen gleichzeitig leuchten."));
}

void printState() {
    Serial.println(F("\nLED-Gruppen:"));
    for (uint8_t g = 0; g < COUNT; g++) {
        Serial.printf("  %-9s LED%u+LED%u   RGB %3u %3u %3u\n",
                      kNames[g], kModules[g][0], kModules[g][1],
                      s_color[g].r, s_color[g].g, s_color[g].b);
    }
    Serial.printf("  Helligkeit (global) %u\n", s_brightness);
}

} // namespace LedGroups
