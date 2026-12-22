#include <Arduino.h>
#include <vector>
#include <stdio.h>
#include "hw_pins.h"
#include "Kabeltesten.h"
#include "abspeichern.h"
#include "display.h"
#include "werteausgabe.h"

enum State : uint8_t {
  STATE_MODUS_WAEHLEN,
  STATE_KABEL_EINSTECKEN,
  STATE_TESTEN,
  STATE_AUSGABE,
  STATE_SPEICHERN
};

// Globale Messwert-Matrizen (referenziert von Kabeltesten.cpp)
std::vector<std::vector<float>> in_out;
std::vector<std::vector<float>> in_in;

// Globale Zustandsvariablen
static State   currentState = STATE_MODUS_WAEHLEN;
static int     moduszahl    = 2;  // Standard: in_out (End-to-End)
static int     pinAnzahl    = 8;  // Standard: 8 Pins
static bool    speicherErfolg = false;
static char    letzterDateiname[16] = "";

static const char* modusKurzname(int modus) {
  switch (modus) {
    case 1: return "in_in";
    case 2: return "in_out";
    case 3: return "beides";
    default: return "?";
  }
}

void setup() {
  // 1) Alle MUX-Enable-Pins sofort sicher deaktivieren (aktiv LOW -> HIGH)
  constexpr uint8_t enablePins[] = {
    ADC_L1_E, ADC_L2_E, ADC_R1_E, ADC_R2_E, PWR_L1_E, PWR_L2_E
  };
  for (uint8_t p : enablePins) {
    pinMode(p, OUTPUT);
    digitalWrite(p, HIGH);
  }

  // 2) UART0 freigeben, da GPIO 1 (TXD0) = ADC_S3 und GPIO 3 (RXD0) = ADC_RDY
  Serial.end();

  // 3) Display, Encoder, Taster und LED genau einmal initialisieren
  ui_init();
  ui_print2("Kabeltester V4", "Init Hardware...");

  // 4) MUX-Pins und ADS1115 ADC initialisieren (+ R_ON-Kalibrierung)
  bool adcOk = Kabel_ini();
  if (!adcOk) {
    ui_print2("ADC 0x48 Fehler!", "Taste -> Weiter");
    while (ui_pollButtonClick() == UI_BTN_NONE) {
      delay(10);
    }
  }
}

void loop() {
  switch (currentState) {

    // --------------------------------------------------------
    // Zustand 1: Modus waehlen (1=in_in, 2=in_out, 3=beides)
    // --------------------------------------------------------
    case STATE_MODUS_WAEHLEN: {
      ui_setLed(false);
      moduszahl = Modus_Auswaehlen(moduszahl);
      currentState = STATE_KABEL_EINSTECKEN;
      break;
    }

    // --------------------------------------------------------
    // Zustand 2: Pin-Anzahl (1..32) waehlen & Kabel einstecken
    // --------------------------------------------------------
    case STATE_KABEL_EINSTECKEN: {
      pinAnzahl = Pinzahl_Auswaehlen(moduszahl, pinAnzahl);
      Kabel_Einstecken();

      in_out.assign(static_cast<size_t>(pinAnzahl),
                    std::vector<float>(static_cast<size_t>(pinAnzahl), 1e9f));
      in_in.clear();
      if (pinAnzahl >= 2) {
        in_in.reserve(static_cast<size_t>(pinAnzahl - 1));
        for (int i = pinAnzahl - 1; i >= 1; --i) {
          in_in.push_back(std::vector<float>(static_cast<size_t>(i), 1e9f));
        }
      }

      currentState = STATE_TESTEN;
      break;
    }

    // --------------------------------------------------------
    // Zustand 3: Messung einmalig ausfuehren
    // --------------------------------------------------------
    case STATE_TESTEN: {
      char line1[17];
      snprintf(line1, sizeof(line1), "%s, %d Pins", modusKurzname(moduszahl), pinAnzahl);
      ui_print2("Messung laeuft..", line1);

      ui_setLed(true);
      matrix_scanner(static_cast<uint8_t>(pinAnzahl), static_cast<uint8_t>(moduszahl));
      ui_setLed(false);

      currentState = STATE_AUSGABE;
      break;
    }

    // --------------------------------------------------------
    // Zustand 4: Messdaten anzeigen & mit Encoder blaettern
    // --------------------------------------------------------
    case STATE_AUSGABE: {
      WerteAusgeben(moduszahl, pinAnzahl, in_out, in_in);
      ui_setLed(false);
      currentState = STATE_SPEICHERN;
      break;
    }

    // --------------------------------------------------------
    // Zustand 5: Optional auf SD-Karte speichern
    // --------------------------------------------------------
    case STATE_SPEICHERN: {
      if (Speichern_Abfragen()) {
        ui_print2("Speichere SD...", "Bitte warten");
        letzterDateiname[0] = '\0';
        speicherErfolg = parameterspeichern(
            pinAnzahl,
            moduszahl,
            in_out,
            in_in,
            letzterDateiname,
            sizeof(letzterDateiname));

        if (speicherErfolg) {
          ui_print2("Gespeichert!", letzterDateiname);
        } else {
          ui_print2("SD-Fehler!", "Karte pruefen");
        }

        uint32_t start = millis();
        while ((millis() - start) < 1500) {
          if (ui_pollButtonClick() != UI_BTN_NONE) {
            break;
          }
          delay(10);
        }
      }

      currentState = STATE_MODUS_WAEHLEN;
      break;
    }
  }
}
