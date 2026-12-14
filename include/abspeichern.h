#pragma once
#include <Arduino.h>
#include <SPI.h>
#include <SD.h>
#include <vector>
#include "MessDaten.h"

const int chipSelect = 5;

bool parameterspeichern(const std::vector<MessEintrag>& ergebnisse, char* savedFilename = nullptr, size_t nameSize = 0) {
    if (!SD.begin(chipSelect)) {
        Serial.println("FEHLER: SD-Karte konnte nicht initialisiert werden!");
        return false;
    }

    int N = 1;
    char filename[16];
    snprintf(filename, sizeof(filename), "/data%d.txt", N);

    while (SD.exists(filename)) {
        N++;
        snprintf(filename, sizeof(filename), "/data%d.txt", N);
    }

    File dataFile = SD.open(filename, FILE_WRITE);
    if (!dataFile) {
        Serial.println("FEHLER: Datei konnte nicht geoeffnet werden!");
        return false;
    }

    dataFile.print("Typ|Pin_A|Pin_B|Widerstand_Ohm|Kategorie\n");

    for (const auto& e : ergebnisse) {
        dataFile.printf("%s|%u|%u|%.1f|%s\n",
                        e.typ, e.pinA, e.pinB, e.widerstand, e.kategorie);
    }

    dataFile.close();

    if (savedFilename != nullptr && nameSize > 0) {
        strncpy(savedFilename, filename, nameSize - 1);
        savedFilename[nameSize - 1] = '\0';
    }

    return true;
}