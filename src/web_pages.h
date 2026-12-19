// ---------------------------------------------------------------------------
// web_pages.h -- Seiten Status, MQTT und Test
//
// Muss nach WebUi::begin() nicht, aber VOR WebUi::begin() aufgerufen werden:
// die Routen werden beim Server angemeldet, bevor er startet.
// ---------------------------------------------------------------------------
#pragma once

namespace WebPages {
void begin();
}
