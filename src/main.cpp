#include <Arduino.h>
#include <vector>
#include "hardware_test.h"

// Globale Messwert-Matrizen (referenziert von Kabeltesten.cpp und abspeichern.h)
std::vector<std::vector<float>> in_out;
std::vector<std::vector<float>> in_in;

void setup() {
  Serial.begin(115200);
  delay(200);

  hwtest_init();
  hwtest_runAutoSuite();
}

void loop() {
  hwtest_menuLoop();
}
