#pragma once
#include <Arduino.h>
#include <vector>

struct MessEintrag {
    const char* typ;       // "E2E", "L", oder "R"
    uint8_t pinA;          // 1..32 (1-basiert für Anzeige)
    uint8_t pinB;          // 1..32
    float widerstand;      // Widerstand in Ohm
    const char* kategorie; // "Leitend", "Schluss", "Hochohmig", "Isolierend"
};

// Formatiert eine Messzeile fürs Display, z.B.: "Pin 1-1: 0.5 Ohm, Leitend"
inline void formatMessZeile(const MessEintrag& e, char* buffer, size_t bufferSize) {
    if (e.widerstand > 100000.0f) {
        if (strcmp(e.typ, "E2E") == 0) {
            snprintf(buffer, bufferSize, "Pin %u-%u: >100k Ohm, %s", e.pinA, e.pinB, e.kategorie);
        } else {
            snprintf(buffer, bufferSize, "%s Pin %u-%u: >100k Ohm, %s", e.typ, e.pinA, e.pinB, e.kategorie);
        }
    } else {
        if (strcmp(e.typ, "E2E") == 0) {
            snprintf(buffer, bufferSize, "Pin %u-%u: %.1f Ohm, %s", e.pinA, e.pinB, e.widerstand, e.kategorie);
        } else {
            snprintf(buffer, bufferSize, "%s Pin %u-%u: %.1f Ohm, %s", e.typ, e.pinA, e.pinB, e.widerstand, e.kategorie);
        }
    }
}