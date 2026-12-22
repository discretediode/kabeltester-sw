#include "Kabeltesten.h"
#include <math.h>

// MUX-Instanzen
MUX muxADC_L1(ADC_S0, ADC_S1, ADC_S2, ADC_S3, ADC_L1_E);
MUX muxADC_L2(ADC_S0, ADC_S1, ADC_S2, ADC_S3, ADC_L2_E);
MUX muxPWR_L1(PWR_S0, PWR_S1, PWR_S2, PWR_S3, PWR_L1_E);
MUX muxPWR_L2(PWR_S0, PWR_S1, PWR_S2, PWR_S3, PWR_L2_E);
MUX muxADC_R1(ADC_S0, ADC_S1, ADC_S2, ADC_S3, ADC_R1_E);
MUX muxADC_R2(ADC_S0, ADC_S1, ADC_S2, ADC_S3, ADC_R2_E);

// ADC-Instanz (ADS1115 an I2C-Adresse 0x48)
ADC adc(ADS1115_I2C_ADDR);

void Kabel_disableAll() {
  muxADC_L1.disable();
  muxADC_L2.disable();
  muxPWR_L1.disable();
  muxPWR_L2.disable();
  muxADC_R1.disable();
  muxADC_R2.disable();
}

bool Kabel_ini() {
  muxADC_L1.ini();
  muxADC_L2.ini();
  muxPWR_L1.ini();
  muxPWR_L2.ini();
  muxADC_R1.ini();
  muxADC_R2.ini();
  Kabel_disableAll();
  return adc.begin(I2C_SDA, I2C_SCL, ADC_RDY);
}

uint8_t Kabel_def(uint8_t PinAnzahl) {
  uint8_t M1 = PinAnzahl / 2;
  if (PinAnzahl % 2) M1++;
  return M1;
}

void Kabel_End2End(uint8_t PinAnzahl) {
  if (PinAnzahl == 0 || PinAnzahl > 32) return;
  uint8_t M1 = Kabel_def(PinAnzahl);
  Kabel_disableAll();

  for (uint8_t i = 0; i < PinAnzahl; i++) {
    if (i < M1) {
      muxADC_R2.disable();
      muxADC_R1.setChannel(i);
      muxADC_R1.enable();
    } else {
      muxADC_R1.disable();
      muxADC_R2.setChannel(16 - PinAnzahl + i);
      muxADC_R2.enable();
    }

    for (uint8_t j = 0; j < PinAnzahl; j++) {
      if (j < M1) {
        muxPWR_L2.disable();
        muxPWR_L1.setChannel(j);
        muxPWR_L1.enable();
      } else {
        muxPWR_L1.disable();
        muxPWR_L2.setChannel(16 - PinAnzahl + j);
        muxPWR_L2.enable();
      }

      delay(2); // Einstellzeit fuer Kondensator (1nF) + MUX
      float U_mess = adc.readVolt(CH_A1);
      if (i < in_out.size() && j < in_out[i].size()) {
        in_out[i][j] = Spannungsteiler(U_mess, R_KNOWN_R);
      }
    }
  }

  Kabel_disableAll();
}

void Kabel_SteckerL(uint8_t PinAnzahl) {
  if (PinAnzahl < 2 || PinAnzahl > 32) return;
  uint8_t M1 = Kabel_def(PinAnzahl);
  Kabel_disableAll();

  for (uint8_t i = 0; i < PinAnzahl; i++) {
    if (i < M1) {
      muxADC_L2.disable();
      muxADC_L1.setChannel(i);
      muxADC_L1.enable();
    } else {
      muxADC_L1.disable();
      muxADC_L2.setChannel(16 - PinAnzahl + i);
      muxADC_L2.enable();
    }

    for (uint8_t j = i + 1; j < PinAnzahl; j++) {
      if (j < M1) {
        muxPWR_L2.disable();
        muxPWR_L1.setChannel(j);
        muxPWR_L1.enable();
      } else {
        muxPWR_L1.disable();
        muxPWR_L2.setChannel(16 - PinAnzahl + j);
        muxPWR_L2.enable();
      }

      delay(2); // Einstellzeit fuer Kondensator (1nF) + MUX
      float U_mess = adc.readVolt(CH_A0);
      // BUGFIX: j - i - 1 statt j - i (verhindert Out-of-Bounds-Zugriff)
      size_t col = static_cast<size_t>(j - i - 1);
      if (i < in_in.size() && col < in_in[i].size()) {
        in_in[i][col] = Spannungsteiler(U_mess, R_KNOWN_L);
      }
    }
  }

  Kabel_disableAll();
}

float Spannungsteiler(float U_mess, float R, float vSupply, float rOffset) {
  // Offener Stromkreis oder negativer ADS1115-Offset nahe 0V abfangen,
  // um Division durch 0 / inf / negative Widerstaende ("Leitend") zu vermeiden.
  if (isnan(U_mess) || U_mess <= 0.0005f || R <= 0.0f) {
    return 1e9f;
  }
  float rTotal = R * (vSupply - U_mess) / U_mess;
  float rKabel = rTotal - rOffset;
  return (rKabel < 0.0f) ? 0.0f : rKabel;
}

const char* Klassifizierung(float R_Kabel) {
  if (isnan(R_Kabel) || R_Kabel < 0.0f) {
    return "unbekannt";
  } else if (R_Kabel <= 1.0f) {
    return "Leitend";
  } else if (R_Kabel <= 1000.0f) {
    return "Schluss";
  } else if (R_Kabel <= 100000.0f) {
    return "Hochohmig";
  } else {
    return "Isolierend";
  }
}

void matrix_scanner(uint8_t PinAnzahl, uint8_t choice) {
  // BUGFIX: Modi an display.h / werteausgabe.h / abspeichern.h angepasst:
  //   1 = in_in (Stecker L)
  //   2 = in_out (End-to-End)
  //   3 = beides
  // KEIN Serial.println() hier, da UART0 bei aktivem MUX (GPIO1/GPIO3) deaktiviert ist!
  switch (choice) {
    case 1:
      Kabel_SteckerL(PinAnzahl);
      break;
    case 2:
      Kabel_End2End(PinAnzahl);
      break;
    case 3:
      Kabel_End2End(PinAnzahl);
      Kabel_SteckerL(PinAnzahl);
      break;
    default:
      break;
  }
}
