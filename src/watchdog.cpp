#include "watchdog.h"
#include <esp_task_wdt.h>
#include <esp_system.h>
#include <Preferences.h>

namespace Watchdog {

static bool        s_on     = false;
static esp_reset_reason_t s_reason = ESP_RST_UNKNOWN;

// --- Startprotokoll im NVS ------------------------------------------------
// Eigener Namespace, damit ein Werksreset das Protokoll nicht mitloescht --
// gerade nach einem Werksreset will man ja wissen, warum.
static constexpr const char *LOG_NS  = "warp-diag";
static constexpr const char *LOG_KEY = "boots";

struct BootLog {
    uint32_t magic;
    uint32_t count;                      // Starts insgesamt
    uint8_t  n;                          // belegte Eintraege
    uint8_t  reason[BOOT_LOG_SIZE];      // [0] = juengster
};
static constexpr uint32_t LOG_MAGIC = 0x424C4F31;   // "BLO1"

static BootLog s_log = { LOG_MAGIC, 0, 0, {0} };

static const char *reasonText(uint8_t r) {
    switch ((esp_reset_reason_t)r) {
        case ESP_RST_POWERON:  return "Einschalten";
        case ESP_RST_EXT:      return "Reset-Taster";
        case ESP_RST_SW:       return "Software-Neustart";
        case ESP_RST_PANIC:    return "Absturz";
        case ESP_RST_INT_WDT:  return "Interrupt-Watchdog";
        case ESP_RST_TASK_WDT: return "Task-Watchdog";
        case ESP_RST_WDT:      return "Watchdog";
        case ESP_RST_DEEPSLEEP:return "Deep Sleep";
        case ESP_RST_BROWNOUT: return "Unterspannung";
        case ESP_RST_SDIO:     return "SDIO";
        default:               return "unbekannt";
    }
}

static const char *reasonShort(uint8_t r) {
    switch ((esp_reset_reason_t)r) {
        case ESP_RST_POWERON:  return "PWR";
        case ESP_RST_EXT:      return "EXT";
        case ESP_RST_SW:       return "SW";
        case ESP_RST_PANIC:    return "PANIC";
        case ESP_RST_INT_WDT:  return "IWDT";
        case ESP_RST_TASK_WDT: return "TWDT";
        case ESP_RST_WDT:      return "WDT";
        case ESP_RST_BROWNOUT: return "BROWN";
        default:               return "?";
    }
}

static void logLoad() {
    Preferences prefs;
    if (!prefs.begin(LOG_NS, true)) return;
    BootLog tmp{};
    const size_t got = prefs.getBytes(LOG_KEY, &tmp, sizeof(tmp));
    prefs.end();
    if (got == sizeof(tmp) && tmp.magic == LOG_MAGIC && tmp.n <= BOOT_LOG_SIZE)
        s_log = tmp;
}

static void logSave() {
    Preferences prefs;
    if (!prefs.begin(LOG_NS, false)) return;
    prefs.putBytes(LOG_KEY, &s_log, sizeof(s_log));
    prefs.end();
}

static void logPush(uint8_t code) {
    for (int8_t i = BOOT_LOG_SIZE - 1; i > 0; i--) s_log.reason[i] = s_log.reason[i - 1];
    s_log.reason[0] = code;
    if (s_log.n < BOOT_LOG_SIZE) s_log.n++;
    s_log.count++;
    logSave();
}

uint32_t bootCount()    { return s_log.count; }
uint8_t  historyCount() { return s_log.n; }

const char *historyEntry(uint8_t index) {
    if (index >= s_log.n) return "";
    return reasonText(s_log.reason[index]);
}

bool historyAllBrownout() {
    if (s_log.n < 3) return false;        // zu wenig Daten fuer eine Aussage
    for (uint8_t i = 0; i < s_log.n; i++)
        if (s_log.reason[i] != ESP_RST_BROWNOUT) return false;
    return true;
}

void noteEvent(const char *) { logSave(); }

void clearHistory() {
    s_log = { LOG_MAGIC, 0, 0, {0} };
    logSave();
    Serial.println(F("[wdt] Startprotokoll geleert"));
}

String historyLine() {
    String s;
    for (uint8_t i = 0; i < s_log.n; i++) {
        if (i) s += F(" ");
        s += reasonShort(s_log.reason[i]);
    }
    return s.length() ? s : String("(leer)");
}

bool enabled() { return s_on; }

const char *lastResetReason() { return reasonText((uint8_t)s_reason); }

bool lastResetWasWatchdog() {
    return s_reason == ESP_RST_TASK_WDT || s_reason == ESP_RST_INT_WDT ||
           s_reason == ESP_RST_WDT;
}

void begin(uint32_t timeoutSeconds) {
    s_reason = esp_reset_reason();

    logLoad();
    logPush((uint8_t)s_reason);

    Serial.printf("[wdt] Start Nr. %lu, Grund: %s\n",
                  (unsigned long)s_log.count, lastResetReason());
    Serial.printf("[wdt] bisherige Starts: %s\n", historyLine().c_str());

    if (s_reason == ESP_RST_BROWNOUT)
        Serial.println(F("[wdt] Unterspannung -- Netzteil und Verkabelung pruefen!"));
    if (historyAllBrownout())
        Serial.println(F("[wdt] ALLE letzten Starts waren Unterspannung: "
                         "die Stromversorgung bricht unter Last ein."));

#if ESP_IDF_VERSION_MAJOR >= 5
    const esp_task_wdt_config_t cfg = {
        .timeout_ms     = timeoutSeconds * 1000,
        .idle_core_mask = 0,          // Idle-Tasks nicht ueberwachen
        .trigger_panic  = true        // Neustart statt nur Warnung
    };
    esp_err_t err = esp_task_wdt_reconfigure(&cfg);
    if (err == ESP_ERR_INVALID_STATE) err = esp_task_wdt_init(&cfg);
#else
    esp_err_t err = esp_task_wdt_init(timeoutSeconds, true);
#endif

    if (err != ESP_OK) {
        Serial.printf("[wdt] Initialisierung fehlgeschlagen (%d)\n", (int)err);
        return;
    }
    if (esp_task_wdt_add(nullptr) != ESP_OK) {
        Serial.println(F("[wdt] Schleife liess sich nicht anmelden"));
        return;
    }
    s_on = true;
    Serial.printf("[wdt] aktiv, Zeitlimit %lu s\n", (unsigned long)timeoutSeconds);
}

void feed() {
    if (s_on) esp_task_wdt_reset();
}

void printState() {
    Serial.println(F("\nWatchdog und Startprotokoll:"));
    Serial.printf("  Zustand          %s\n", s_on ? "aktiv" : "aus");
    Serial.printf("  Starts insgesamt %lu\n", (unsigned long)s_log.count);
    Serial.printf("  Letzter Neustart %s\n", lastResetReason());
    Serial.println(F("  Verlauf (juengster zuerst):"));
    for (uint8_t i = 0; i < s_log.n; i++)
        Serial.printf("    %2u  %s\n", i + 1, historyEntry(i));
    if (s_log.n == 0) Serial.println(F("    (keine Eintraege)"));
    if (historyAllBrownout())
        Serial.println(F("  -> Alle Eintraege Unterspannung: Netzteil, Kabel "
                         "und Strombedarf pruefen."));
}

} // namespace Watchdog
