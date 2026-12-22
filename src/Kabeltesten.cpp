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

// Kompensationswerte fuer 2x CD74HC4067M R_ON in Reihe (Gesamt + pro Bank)
float g_muxRonOffset        = DEFAULT_MUX_RON_OFFSET;
static float s_muxRonBankL1 = DEFAULT_MUX_RON_OFFSET;
static float s_muxRonBankL2 = DEFAULT_MUX_RON_OFFSET;

static void reassertMuxPins() {
  constexpr uint8_t selectPins[] = {
    ADC_S0, ADC_S1, ADC_S2, ADC_S3,
    PWR_S0, PWR_S1, PWR_S2, PWR_S3
  };
  for (uint8_t p : selectPins) {
    pinMode(p, OUTPUT);
  }

  constexpr uint8_t enablePins[] = {
    ADC_L1_E, ADC_L2_E, ADC_R1_E, ADC_R2_E, PWR_L1_E, PWR_L2_E
  };
  for (uint8_t p : enablePins) {
    pinMode(p, OUTPUT);
    digitalWrite(p, HIGH);
  }
}

static float readSettledVolt(ADCChannel ch, float& lastVolt) {
  // Nach leitender Messung (C23/C24 + Kabelkapazitaet geladen) laenger entladen lassen
  if (lastVolt > 0.03f) {
    delay(5);
  } else {
    delay(2);
  }

  float u1 = adc.readVolt(ch);
  float u = u1;

  // Bei Signal oder noch laufender Entladung nachwarten und Doppelmessung mitteln
  if (u1 > 0.015f) {
    delay(2);
    float u2 = adc.readVolt(ch);
    float u3 = adc.readVolt(ch);
    u = 0.5f * (u2 + u3);
  }

  lastVolt = u;
  return u;
}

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

  bool adcOk = adc.begin(I2C_SDA, I2C_SCL, ADC_RDY);
  if (adcOk) {
    adc.setGain(GAIN_4_096V);
    adc.setDataRate(RATE_475SPS);
    Kabel_kalibriereMuxOffset();
  }
  return adcOk;
}

static float calibrateSingleBankL(MUX& muxPwr, MUX& muxAdc, float fallback) {
  float sum = 0.0f;
  int count = 0;

  // Kanaele 0..7 direkt durchschalten (ADC_S3 bleibt 0, ADC_R1/R2 bleiben aus)
  for (uint8_t k = 0; k < 8; k++) {
    Kabel_disableAll();
    muxPwr.setChannel(k);
    muxAdc.setChannel(k);
    muxPwr.enable();
    muxAdc.enable();
    delay(3);

    float u = adc.readVolt(CH_A0);
    int8_t err = adc.getError();
    if (err == ADC_OK && u > 0.5f && u < V_SUPPLY_3V0) {
      float rRaw = R_KNOWN_L * (V_SUPPLY_3V0 - u) / u;
      if (rRaw >= 40.0f && rRaw <= 300.0f) {
        sum += rRaw;
        count++;
      }
    }
  }

  Kabel_disableAll();
  return (count > 0) ? (sum / static_cast<float>(count)) : fallback;
}

float Kabel_kalibriereMuxOffset() {
  if (!adc.isConnected()) {
    s_muxRonBankL1 = DEFAULT_MUX_RON_OFFSET;
    s_muxRonBankL2 = DEFAULT_MUX_RON_OFFSET;
    g_muxRonOffset = DEFAULT_MUX_RON_OFFSET;
    return g_muxRonOffset;
  }

  Kabel_disableAll();
  s_muxRonBankL1 = calibrateSingleBankL(muxPWR_L1, muxADC_L1, DEFAULT_MUX_RON_OFFSET);
  s_muxRonBankL2 = calibrateSingleBankL(muxPWR_L2, muxADC_L2, s_muxRonBankL1);
  g_muxRonOffset = 0.5f * (s_muxRonBankL1 + s_muxRonBankL2);
  return g_muxRonOffset;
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
    // Striktes Break-Before-Make auch innerhalb derselben Bank
    muxADC_R1.disable();
    muxADC_R2.disable();
    if (i < M1) {
      muxADC_R1.setChannel(i);
      muxADC_R1.enable();
    } else {
      muxADC_R2.setChannel(16 - PinAnzahl + i);
      muxADC_R2.enable();
    }

    float lastVolt = 1.0f; // Erster Messpunkt nach Pin-Wechsel bekommt volle Einschwingzeit
    for (uint8_t j = 0; j < PinAnzahl; j++) {
      muxPWR_L1.disable();
      muxPWR_L2.disable();
      if (j < M1) {
        muxPWR_L1.setChannel(j);
        muxPWR_L1.enable();
      } else {
        muxPWR_L2.setChannel(16 - PinAnzahl + j);
        muxPWR_L2.enable();
      }

      float U_mess = readSettledVolt(CH_A1, lastVolt);
      float rOff = 0.5f * ((j < M1) ? s_muxRonBankL1 : s_muxRonBankL2) + 0.5f * g_muxRonOffset;
      // j = PWR_L (Pin_In / Links), i = ADC_R (Pin_Out / Rechts)
      if (j < in_out.size() && i < in_out[j].size()) {
        in_out[j][i] = Spannungsteiler(U_mess, R_KNOWN_R, V_SUPPLY_3V0, rOff);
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
    // Striktes Break-Before-Make auch innerhalb derselben Bank
    muxADC_L1.disable();
    muxADC_L2.disable();
    if (i < M1) {
      muxADC_L1.setChannel(i);
      muxADC_L1.enable();
    } else {
      muxADC_L2.setChannel(16 - PinAnzahl + i);
      muxADC_L2.enable();
    }

    float lastVolt = 1.0f; // Erster Messpunkt nach Pin-Wechsel bekommt volle Einschwingzeit
    for (uint8_t j = i + 1; j < PinAnzahl; j++) {
      muxPWR_L1.disable();
      muxPWR_L2.disable();
      if (j < M1) {
        muxPWR_L1.setChannel(j);
        muxPWR_L1.enable();
      } else {
        muxPWR_L2.setChannel(16 - PinAnzahl + j);
        muxPWR_L2.enable();
      }

      float U_mess = readSettledVolt(CH_A0, lastVolt);
      float rOff = 0.5f * (((i < M1) ? s_muxRonBankL1 : s_muxRonBankL2) +
                           ((j < M1) ? s_muxRonBankL1 : s_muxRonBankL2));
      size_t col = static_cast<size_t>(j - i - 1);
      if (i < in_in.size() && col < in_in[i].size()) {
        in_in[i][col] = Spannungsteiler(U_mess, R_KNOWN_L, V_SUPPLY_3V0, rOff);
      }
    }
  }

  Kabel_disableAll();
}

float Spannungsteiler(float U_mess, float R, float vSupply, float rOffset) {
  if (rOffset < 0.0f) {
    rOffset = g_muxRonOffset;
  }
  if (isnan(U_mess) || U_mess <= 0.0005f || R <= 0.0f) {
    return 1e9f;
  }
  if (U_mess >= vSupply) {
    return 0.0f;
  }

  float rTotal = R * (vSupply - U_mess) / U_mess;
  float rDiff = rTotal - rOffset;
  if (rDiff <= 0.0f) {
    return 0.0f;
  }

  // Bei aktivierter MUX-Kompensation (rOffset > 0): Kanal-zu-Kanal dR_ON-Streuung
  // und Kontaktwiderstaende (MUX_RON_TOLERANCE_OHM) sauber in "Leitend" (<= 0.90 Ohm)
  // abbilden, ohne echte Widerstaende (>= 17 Ohm) zu verschlucken.
  if (rOffset > 0.0f) {
    if (rDiff <= MUX_RON_TOLERANCE_OHM) {
      return rDiff * (0.90f / MUX_RON_TOLERANCE_OHM);
    }
    return 0.90f + (rDiff - MUX_RON_TOLERANCE_OHM);
  }

  return rDiff;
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
  // Sicherstellen, dass alle Select- und Enable-Pins im definierten OUTPUT-Zustand sind
  reassertMuxPins();

  // Modi konsistent mit display.h / werteausgabe.h / abspeichern.h:
  //   1 = in_in (Stecker L Bruecken)
  //   2 = in_out (End-to-End)
  //   3 = beides
  // KEIN Serial.* hier, da UART0 bei aktivem MUX (GPIO1/GPIO3) deaktiviert ist!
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
