#include "werteausgabe.h"
#include "display.h"
#include <Arduino.h>
#include <math.h>
#include <stdio.h>

static int wrapRange(int val, int minVal, int maxVal) {
  int range = maxVal - minVal + 1;
  if (range <= 0) return minVal;
  int offset = (val - minVal) % range;
  if (offset < 0) offset += range;
  return minVal + offset;
}

static float getInOut(const std::vector<std::vector<float>>& in_out, int pinL, int pinR) {
  int r = pinL - 1;
  int c = pinR - 1;
  if (r < 0 || c < 0) return 1e9f;
  if (static_cast<size_t>(r) >= in_out.size()) return 1e9f;
  if (static_cast<size_t>(c) >= in_out[r].size()) return 1e9f;
  return in_out[r][c];
}

static float getInIn(const std::vector<std::vector<float>>& in_in, int p1, int p2) {
  if (p1 == p2 || p1 < 1 || p2 < 1) return 1e9f;
  int lo = (p1 < p2) ? p1 : p2;
  int hi = (p1 < p2) ? p2 : p1;
  int r = lo - 1;
  int c = hi - lo - 1;
  if (r < 0 || c < 0) return 1e9f;
  if (static_cast<size_t>(r) >= in_in.size()) return 1e9f;
  if (static_cast<size_t>(c) >= in_in[r].size()) return 1e9f;
  return in_in[r][c];
}

static const char* shortKat(float r) {
  if (isnan(r) || r < 0.0f) return "Unbek.";
  if (r <= 1.0f)            return "Leitend";
  if (r <= 1000.0f)         return "Schluss";
  if (r <= 100000.0f)       return "Hochohm.";
  return "Isolier.";
}

// Liefert den k-ten Partnerpin (0-basiert, 0..anzahl-2) != pin
static int partnerPinForIndex(int pin, int idx) {
  int p = idx + 1;
  if (p >= pin) p++;
  return p;
}

static bool showSummaryScreen(
    int modus,
    int anzahl,
    const std::vector<std::vector<float>>& in_out,
    const std::vector<std::vector<float>>& in_in) {

  int leitendOut = 0;
  int schlussOut = 0;
  int brueckenIn = 0;

  if (modus == 2 || modus == 3) {
    for (int l = 1; l <= anzahl; l++) {
      for (int r = 1; r <= anzahl; r++) {
        float val = getInOut(in_out, l, r);
        if (val <= 1.0f) leitendOut++;
        else if (val <= 1000.0f) schlussOut++;
      }
    }
  }

  if ((modus == 1 || modus == 3) && anzahl >= 2) {
    for (int a = 1; a <= anzahl; a++) {
      for (int b = a + 1; b <= anzahl; b++) {
        float val = getInIn(in_in, a, b);
        if (val <= 1000.0f) brueckenIn++;
      }
    }
  }

  char l0[17];
  char l1[17];
  if (modus == 1) {
    snprintf(l0, sizeof(l0), "Bruecken: %d", brueckenIn);
    snprintf(l1, sizeof(l1), "Enc=Pins Ext=End");
  } else if (modus == 2) {
    snprintf(l0, sizeof(l0), "OK:%d Schl:%d", leitendOut, schlussOut);
    snprintf(l1, sizeof(l1), "Enc=Pins Ext=End");
  } else {
    snprintf(l0, sizeof(l0), "O:%d S:%d B:%d", leitendOut, schlussOut, brueckenIn);
    snprintf(l1, sizeof(l1), "Enc=Pins Ext=End");
  }

  ui_setLed(false);
  ui_print2(l0, l1);

  while (true) {
    UiButton btn = ui_pollButtonClick();
    if (btn == UI_BTN_EXT) {
      return false; // Direkt weiter zu STATE_SPEICHERN
    }
    if (btn == UI_BTN_ENC) {
      return true;  // In Detailansicht wechseln
    }
    delay(10);
  }
}

void WerteAusgeben(
    int modus,
    int anzahl,
    const std::vector<std::vector<float>>& in_out,
    const std::vector<std::vector<float>>& in_in) {

  if (anzahl < 1) {
    ui_setLed(false);
    return;
  }

  if (!showSummaryScreen(modus, anzahl, in_out, in_in)) {
    ui_setLed(false);
    return;
  }

  // activeMode: 1 = in_in, 2 = in_out
  int activeMode = (modus == 1) ? 1 : 2;
  bool chooseMode = (modus == 3);

  while (true) {
    // --- Ebene 1: Modus waehlen (nur bei modus == 3) ---
    if (chooseMode) {
      bool hasInIn = (anzahl >= 2);
      int maxOpt = hasInIn ? 3 : 2;
      int opt = 1; // 1 = in_out, (2 = in_in), letztes = Weiter/Ende
      bool dirty = true;
      ui_setLed(false);
      ui_resetEncoder();

      while (true) {
        int delta = ui_readEncoderDelta();
        if (delta != 0) {
          opt = wrapRange(opt + delta, 1, maxOpt);
          dirty = true;
        }

        if (dirty) {
          const char* line1 = "> Weiter (Ende)";
          if (opt == 1) {
            line1 = "> in_out zeigen";
          } else if (hasInIn && opt == 2) {
            line1 = "> in_in zeigen";
          }
          ui_print2("Ausgabe waehlen:", line1);
          dirty = false;
        }

        UiButton btn = ui_pollButtonClick();
        if (btn == UI_BTN_EXT) {
          ui_setLed(false);
          return;
        }
        if (btn == UI_BTN_ENC) {
          if (opt == 1) {
            activeMode = 2;
            break;
          } else if (hasInIn && opt == 2) {
            activeMode = 1;
            break;
          } else {
            ui_setLed(false);
            return;
          }
        }
        delay(10);
      }
    }

    // Bei in_in mit < 2 Pins gibt es keine Paare
    if (activeMode == 1 && anzahl < 2) {
      ui_setLed(false);
      if (!chooseMode) return;
      continue;
    }

    // --- Ebene 2: Pin auswaehlen (0 = Zurueck/Ende, 1..anzahl = Pin) ---
    bool exitPinLoop = false;
    int selectedPin = 1;

    while (!exitPinLoop) {
      bool dirty = true;
      ui_setLed(false);
      ui_resetEncoder();

      while (true) {
        int delta = ui_readEncoderDelta();
        if (delta != 0) {
          selectedPin = wrapRange(selectedPin + delta, 0, anzahl);
          dirty = true;
        }

        if (dirty) {
          const char* hdr = (activeMode == 2) ? "Pin L->R waehl.:" : "Pin L-L waehlen:";
          char line1[17];
          if (selectedPin == 0) {
            snprintf(line1, sizeof(line1), chooseMode ? "< Zurueck >" : "< Weiter/Ende >");
          } else {
            snprintf(line1, sizeof(line1), "> Pin %d", selectedPin);
          }
          ui_print2(hdr, line1);
          dirty = false;
        }

        UiButton btn = ui_pollButtonClick();
        if (btn == UI_BTN_EXT) {
          ui_setLed(false);
          return;
        }
        if (btn == UI_BTN_ENC) {
          break;
        }
        delay(10);
      }

      if (selectedPin == 0) {
        if (chooseMode) {
          exitPinLoop = true; // Zurueck zur Modusauswahl
          continue;
        } else {
          ui_setLed(false);
          return;
        }
      }

      // --- Ebene 3: Partner-Messwerte durchblaettern ---
      int partnerIdx = (activeMode == 2) ? selectedPin : 0; // 1..anzahl bzw. 0..anzahl-2
      bool dirtyMeas = true;
      ui_resetEncoder();

      while (true) {
        int delta = ui_readEncoderDelta();
        if (delta != 0) {
          if (activeMode == 2) {
            partnerIdx = wrapRange(partnerIdx + delta, 1, anzahl);
          } else {
            partnerIdx = wrapRange(partnerIdx + delta, 0, anzahl - 2);
          }
          dirtyMeas = true;
        }

        if (dirtyMeas) {
          char l0[17];
          char l1[17];
          char rBuf[14];
          float val = 1e9f;

          if (activeMode == 2) {
            int pinR = partnerIdx;
            val = getInOut(in_out, selectedPin, pinR);
            snprintf(l0, sizeof(l0), "L%d->R%d %s", selectedPin, pinR, shortKat(val));
          } else {
            int pin2 = partnerPinForIndex(selectedPin, partnerIdx);
            val = getInIn(in_in, selectedPin, pin2);
            snprintf(l0, sizeof(l0), "L%d-L%d %s", selectedPin, pin2, shortKat(val));
          }

          ui_formatResistance(val, rBuf, sizeof(rBuf));
          snprintf(l1, sizeof(l1), "R: %s", rBuf);
          ui_print2(l0, l1);
          ui_setLed(!isnan(val) && val <= 1.0f);
          dirtyMeas = false;
        }

        UiButton btn = ui_pollButtonClick();
        if (btn == UI_BTN_EXT) {
          ui_setLed(false);
          return;
        }
        if (btn == UI_BTN_ENC) {
          ui_setLed(false);
          break; // Zurueck zur Pin-Auswahl
        }
        delay(10);
      }
    }
  }
}
