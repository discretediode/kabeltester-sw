#include "abspeichern.h"
#include "hw_pins.h"
#include "Kabeltesten.h"
#include <Arduino.h>
#include <SPI.h>
#include <SD.h>
#include <stdio.h>
#include <string.h>

bool parameterspeichern(
    int anzahl,
    int modus,
    const std::vector<std::vector<float>>& in_out,
    const std::vector<std::vector<float>>& in_in,
    char* outFilename,
    size_t outFilenameSize) {

  if (anzahl < 1 || anzahl > 32) {
    return false;
  }

  SD.end();
  SPI.begin(PIN_SPI_SCK, PIN_SPI_MISO, PIN_SPI_MOSI, PIN_SPI_CS);
  if (!SD.begin(PIN_SPI_CS)) {
    return false;
  }


  // Eindeutigen 8.3-FAT-Dateinamen generieren (/data1.txt .. /data9999.txt)
  char filename[16];
  bool foundFree = false;
  for (int N = 1; N <= 9999; N++) {
    snprintf(filename, sizeof(filename), "/data%d.txt", N);
    if (!SD.exists(filename)) {
      foundFree = true;
      break;
    }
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
        float dispVal = (val > 999999.99f) ? 999999.99f : val;
        char line[96];
        snprintf(line, sizeof(line), "%d|/|%d|%.2f|%s\n", r + 1, c + 1, dispVal, Klassifizierung(val));
        dataFile.print(line);
      }
    }
  }

  // Modus 1 oder 3: Steckerseitig L (in_in)
  if ((modus == 1 || modus == 3) && anzahl >= 2) {
    for (int r = 0; r <= anzahl - 2; r++) {
      if (static_cast<size_t>(r) >= in_in.size()) break;
      int maxCol = anzahl - 2 - r;
      for (int c = 0; c <= maxCol; c++) {
        if (static_cast<size_t>(c) >= in_in[r].size()) break;
        float val = in_in[r][c];
        float dispVal = (val > 999999.99f) ? 999999.99f : val;
        char line[96];
        snprintf(line, sizeof(line), "%d|%d|/|%.2f|%s\n", r + 1, r + c + 2, dispVal, Klassifizierung(val));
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
