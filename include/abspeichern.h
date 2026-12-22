#pragma once

#include <Arduino.h>
#include <SPI.h>
#include <SD.h>
#include <vector>
#include <string.h>
#include "hw_pins.h"
#include "Kabeltesten.h"

inline bool parameterspeichern(
    int anzahl,
    int modus,
    const std::vector<std::vector<float>>& in_out,
    const std::vector<std::vector<float>>& in_in,
    char* outFilename = nullptr,
    size_t outFilenameSize = 0) {

  if (anzahl < 1 || anzahl > 32) {
    return false;
  }

  SD.end();
  SPI.begin(PIN_SPI_SCK, PIN_SPI_MISO, PIN_SPI_MOSI, PIN_SPI_CS);
  if (!SD.begin(PIN_SPI_CS)) {
    return false;
  }

  // Eindeutigen 8.3-FAT-Dateinamen generieren (/data1.txt .. /data999.txt)
  char filename[16];
  int N = 1;
  bool foundFree = false;
  while (N <= 999) {
    snprintf(filename, sizeof(filename), "/data%d.txt", N);
    if (!SD.exists(filename)) {
      foundFree = true;
      break;
    }
    N++;
  }
  if (!foundFree) {
    return false;
  }

  File dataFile = SD.open(filename, FILE_WRITE);
  if (!dataFile) {
    return false;
  }

  dataFile.print("Pin_In|Pin_In|Pin_Out|Widerstand in Ohm|Kategorie\n");

  // Modus 2 oder 3: End-to-End (in_out)
  if (modus == 2 || modus == 3) {
    for (int r = 0; r < anzahl; r++) {
      if (static_cast<size_t>(r) >= in_out.size()) break;
      for (int c = 0; c < anzahl; c++) {
        if (static_cast<size_t>(c) >= in_out[r].size()) break;
        float val = in_out[r][c];
        char line[96];
        snprintf(line, sizeof(line), "%d|/|%d|%.2f|%s\n", r + 1, c + 1, val, Klassifizierung(val));
        dataFile.print(line);
      }
    }
  }

  // Modus 1 oder 3: Steckerseitig L (in_in)
  if (modus == 1 || modus == 3) {
    for (int r = 0; r < anzahl - 1; r++) {
      if (static_cast<size_t>(r) >= in_in.size()) break;
      int cols = anzahl - 1 - r;
      for (int c = 0; c < cols; c++) {
        if (static_cast<size_t>(c) >= in_in[r].size()) break;
        float val = in_in[r][c];
        char line[96];
        snprintf(line, sizeof(line), "%d|%d|/|%.2f|%s\n", r + 1, r + 2 + c, val, Klassifizierung(val));
        dataFile.print(line);
      }
    }
  }

  dataFile.flush();
  dataFile.close();

  if (outFilename != nullptr && outFilenameSize > 0) {
    strncpy(outFilename, filename, outFilenameSize - 1);
    outFilename[outFilenameSize - 1] = '\0';
  }

  return true;
}
