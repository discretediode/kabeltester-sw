#include <Arduino.h>
#include "MUX.h"
#include "ADC.h"
#include <vector>
#include "abspeichern.h"
#pragma once

//MUX enable Pins
#define ADC_L1_E 12
#define ADC_L2_E 26
#define ADC_R1_E 17
#define ADC_R2_E 4

#define PWR_L1_E 14
#define PWR_L2_E 25

//MUX select Pins
#define ADC_S0 13
#define ADC_S1 32
#define ADC_S2 33
#define ADC_S3 1

#define PWR_S0 2
#define PWR_S1 15
#define PWR_S2 16
#define PWR_S3 0

//ADC
#define ADC_RDY 3
#define I2C_SCL 22
#define I2C_SDA 21


// Bekannter Widerstand und Versorgungsspannung für Spannungsteiler definieren
#define R_KNOWN_L 1002.0  // 10k Ohm
#define R_KNOWN_R 1004.2  // 10k Ohm
#define V_SUPPLY 3.3     // Versorgungsspannung in Volt


// put function declarations here:
void Kabel_ini();
uint8_t Kabel_def(uint8_t PinAnzahl);
void Kabel_End2End(uint8_t PinAnzahl);
void Kabel_SteckerL(uint8_t PinAnzahl);
void Kabel_SteckerR(uint8_t PinAnzahl);
float Spannungsteiler(float U_mess, float R );
const char* Klassifizierung(float R_Kabel, uint8_t PinAnzahl);
void matrix_scanner(uint8_t PinAnzahl, uint8_t choice);

// //test
// void testadc();


//MUX Pins definieren
MUX muxADC_L1(ADC_S0, ADC_S1, ADC_S2, ADC_S3, ADC_L1_E);
MUX muxADC_L2(ADC_S0, ADC_S1, ADC_S2, ADC_S3, ADC_L2_E);
MUX muxPWR_L1(PWR_S0, PWR_S1, PWR_S2, PWR_S3, PWR_L1_E);
MUX muxPWR_L2(PWR_S0, PWR_S1, PWR_S2, PWR_S3, PWR_L2_E);
//MUX muxPWR_R1(PWR_S0, PWR_S1, PWR_S2, PWR_S3, PWR_R1_E);
//MUX muxPWR_R2(PWR_S0, PWR_S1, PWR_S2, PWR_S3, PWR_R2_E);
MUX muxADC_R1(ADC_S0, ADC_S1, ADC_S2, ADC_S3, ADC_R1_E);
MUX muxADC_R2(ADC_S0, ADC_S1, ADC_S2, ADC_S3, ADC_R2_E);

// ADC definieren
ADC adc(0x48);

// speicher Vectoren definieren 
extern std::vector<std::vector<float>> in_out;
extern std::vector<std::vector<float>> in_in;


// MUX auf ausgangsstellung setzen
void Kabel_ini(){
  muxADC_L1.ini();
  muxADC_L2.ini();
  muxPWR_L1.ini();
  muxPWR_L2.ini();
  //muxPWR_R1.ini();
  //muxPWR_R2.ini();
  muxADC_R1.ini();
  muxADC_R2.ini();
  adc.begin(I2C_SDA, I2C_SCL, ADC_RDY);
}

uint8_t Kabel_def(uint8_t PinAnzahl){
  uint8_t M1 = PinAnzahl/2;
  if (PinAnzahl%2) M1 ++;
  return M1; 
  
}

//
void Kabel_End2End(uint8_t PinAnzahl){
  uint8_t M1 =Kabel_def(PinAnzahl);
  for(uint8_t i=0; i<PinAnzahl ; i++) {    
    if(i<M1) {
      muxADC_R1.enable();
      muxADC_R2.disable();
      muxADC_R1.setChannel(i);
    }
    else{
      muxADC_R1 .disable();
      muxADC_R2.enable();
      muxADC_R2.setChannel(16-PinAnzahl+i );
    } 
    for(uint8_t j=0; j<PinAnzahl ; j++) {    
      if(j<M1) {
      muxPWR_L1.enable();
      muxPWR_L2.disable();
      muxPWR_L1.setChannel(j);
      }
      else {
      muxPWR_L1.disable();
      muxPWR_L2.enable();
      muxPWR_L2.setChannel(16-PinAnzahl+j);
      } 
      //ADC messen Rechnen Klassifizieren 
      delay(1);
      float U_mess  = adc.readVolt(CH_A1);
      in_out[i][j] = Spannungsteiler(U_mess, R_KNOWN_R);
      

    }
  }


}
void Kabel_SteckerL(uint8_t PinAnzahl){
uint8_t M1 = Kabel_def(PinAnzahl);

  for(uint8_t i=0; i<PinAnzahl ; i++) {    
    if(i<M1) {
      muxADC_L1.enable();
      muxADC_L2.disable();
      muxADC_L1.setChannel(i);
    }
    else{
      muxADC_L1.disable();
      muxADC_L2.enable();
      muxADC_L2.setChannel(16-PinAnzahl+i);
    } 
    for(uint8_t j=i+1; j<PinAnzahl ; j++) {    
      if(j<M1) {
      muxPWR_L1.enable();
      muxPWR_L2.disable();
      muxPWR_L1.setChannel(j);
      }
      else{
      muxPWR_L1.disable();
      muxPWR_L2.enable();
      muxPWR_L2.setChannel(16-PinAnzahl+j);
      }
      //ADC messen Rechnen Klassifizieren 
      delay(1);
      float U_mess  = adc.readVolt(CH_A0);
      in_in[i][j-i] = Spannungsteiler(U_mess, R_KNOWN_L);
       
    }
  }
}



float Spannungsteiler(float U_mess, float R) 
{
  float I_bekannt = U_mess / R; // Strom durch den bekannten Widerstand berechnen
  float R_Kabel = (V_SUPPLY - U_mess) / I_bekannt; // Widerstand des Kabels berechnen
  return R_Kabel;
}

const char* Klassifizierung(float R_Kabel)
{
   if (R_Kabel <= 1.0 )
    {
      return "Leitend";
    }
    else if (R_Kabel > 1.0 && R_Kabel <= 1000.0)
    {
      return "Schluss";
    }
    else if (R_Kabel > 1000.0 && R_Kabel <= 100000.0)
    {
      return "Hochohmig";
    }
    else if (R_Kabel > 100000.0)
    {
      return "Isolierend";
    }
    else
    {
      return "unbekannt";
    }
}

void matrix_scanner(uint8_t PinAnzahl, uint8_t choice)
{
  switch (choice) {
    case 1:
      // Implementierung für die erste Option
      Kabel_End2End(PinAnzahl);
      break;
    case 2:
      // Implementierung für die zweite Option
      Kabel_SteckerL(PinAnzahl);
      //Kabel_SteckerR(PinAnzahl);
      break;
    case 3:
      // Implementierung für die dritte Option
      Kabel_End2End(PinAnzahl);
      Kabel_SteckerL(PinAnzahl);
     // Kabel_SteckerR(PinAnzahl);
      break;
    default:
      // Standardaktion oder Fehlerbehandlung
      Serial.println("Ungültige Wahl. Bitte wählen Sie 1, 2 oder 3.");
      break;
  }
}






