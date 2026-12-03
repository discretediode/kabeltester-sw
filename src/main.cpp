#include <Arduino.h>
#include "Kabeltesten.h"
#include<string>
#include <SD.h>
#include "abspeichern.h"
#include <vector>

// put function declarations here:
int myFunction(int, int);

void setup() {
  // test
  adc.begin(I2C_SDA, I2C_SCL, ADC_RDY);
  // In setup() (main.cpp):
Serial.begin(115200);
delay(1000);

if (!adc.begin(I2C_SDA, I2C_SCL, ADC_RDY)) {
    Serial.println("FEHLER: ADC unter 0x48 nicht erreichbar! Starte I2C-Scan...");
    for (uint8_t addr = 1; addr < 127; addr++) {
        Wire.beginTransmission(addr);
        if (Wire.endTransmission() == 0) {
            Serial.printf("-> I2C-Geraet gefunden auf Adresse: 0x%02X\n", addr);
        }
    }
} else {
    Serial.println("OK: ADC unter 0x48 gefunden!");
}
  // put your setup code here, to run once:
//  Serial.begin(115200);
  int result = myFunction(3, 3);
  int anzahl;
  int modus;
  std::vector<std::vector<int>> in_out(16, std::vector<int>(16));
  std::vector<std::vector<int>> in_in;
  
  for (int i = 7; i >= 1; --i) {
    in_in.push_back(std::vector<int>(i)); // Jede Zeile bekommt genau 'i' Plätze
  }


  testadc(); 
}

void loop() {
  // put your main code here, to run repeatedly:z
  testadc(); 
}

// put function definitions here:
int myFunction(int x, int y) {
  return x + y;
}
/*void setup() {
  // put your setup code here, to run once:
  Kabel_ini();
  test(5);
  
}*/