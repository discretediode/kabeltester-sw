#pragma once

#include <Arduino.h>
#include <vector>
#include "hw_pins.h"
#include "MUX.h"
#include "ADC.h"

// Versorgungsspannung fuer Spannungsteiler (U3 LP2950-3.0 laut V4-Schaltplan)
#define V_SUPPLY V_SUPPLY_3V0

// MUX-Instanzen (definiert in src/Kabeltesten.cpp)
extern MUX muxADC_L1;
extern MUX muxADC_L2;
extern MUX muxPWR_L1;
extern MUX muxPWR_L2;
extern MUX muxADC_R1;
extern MUX muxADC_R2;

// Externer 16-Bit I2C-ADC (ADS1115, Adresse 0x48)
extern ADC adc;

// Gemessener/geschätzter Durchlasswiderstand (2x CD74HC4067M in Reihe)
extern float g_muxRonOffset;

// Globale Messwert-Matrizen (definiert in src/main.cpp)
extern std::vector<std::vector<float>> in_out;
extern std::vector<std::vector<float>> in_in;

// Funktionsdeklarationen
void Kabel_disableAll();
bool Kabel_ini();
float Kabel_kalibriereMuxOffset();
uint8_t Kabel_def(uint8_t PinAnzahl);
void Kabel_End2End(uint8_t PinAnzahl);
void Kabel_SteckerL(uint8_t PinAnzahl);
float Spannungsteiler(float U_mess, float R, float vSupply = V_SUPPLY_3V0, float rOffset = -1.0f);
const char* Klassifizierung(float R_Kabel);
void matrix_scanner(uint8_t PinAnzahl, uint8_t choice);
