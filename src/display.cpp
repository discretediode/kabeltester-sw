#include "display.h"
#include "hw_pins.h"
#include <Wire.h>
#include <Encoder.h>
#include <LiquidCrystal_I2C.h>
#include <math.h>
#include <stdio.h>

static LiquidCrystal_I2C* s_lcd = nullptr;
static Encoder*           s_enc = nullptr;
static int32_t            s_lastEncRaw = 0;

static uint8_t detectLcdAddress() {
  Wire.beginTransmission(LCD_I2C_ADDR);
  if (Wire.endTransmission() == 0) {
    return LCD_I2C_ADDR;
  }
  Wire.beginTransmission(LCD_I2C_ADDR_ALT);
  if (Wire.endTransmission() == 0) {
    return LCD_I2C_ADDR_ALT;
  }
  return LCD_I2C_ADDR;
}

static int wrapIndex(int val, int minVal, int maxVal) {
  int range = maxVal - minVal + 1;
  if (range <= 0) return minVal;
  int offset = (val - minVal) % range;
  if (offset < 0) offset += range;
  return minVal + offset;
}

void ui_init() {
  // UI-Pins (GPIO 34..39 sind input-only ohne interne Pull-Ups; ext. 10k R5..R8)
  pinMode(PIN_ENC_SW, INPUT);
  pinMode(PIN_EXT_SW, INPUT);
  pinMode(PIN_LED_RED, OUTPUT);
  digitalWrite(PIN_LED_RED, LOW);

  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);

  if (s_lcd == nullptr) {
    uint8_t lcdAddr = detectLcdAddress();
    s_lcd = new LiquidCrystal_I2C(lcdAddr, 16, 2);
    s_lcd->init();
    s_lcd->backlight();
    s_lcd->clear();
  }

  if (s_enc == nullptr) {
    // Heap-Allokation verhindert verwaiste ISR-Zeiger auf Stack-Objekte
    s_enc = new Encoder(PIN_ENC_CLK, PIN_ENC_DT);
    s_lastEncRaw = s_enc->read();
  }
}

void ui_printLine(uint8_t row, const char* text) {
  if (s_lcd == nullptr || row > 1) return;
  char buf[17];
  snprintf(buf, sizeof(buf), "%-16.16s", (text != nullptr) ? text : "");
  s_lcd->setCursor(0, row);
  s_lcd->print(buf);
}

void ui_print2(const char* line0, const char* line1) {
  ui_printLine(0, line0);
  ui_printLine(1, line1);
}

void ui_resetEncoder() {
  if (s_enc == nullptr) return;
  s_lastEncRaw = s_enc->read();
}

int ui_readEncoderDelta() {
  if (s_enc == nullptr) return 0;
  int32_t raw = s_enc->read();
  int32_t diff = raw - s_lastEncRaw;
  int delta = static_cast<int>(diff / 4);
  if (delta != 0) {
    s_lastEncRaw += static_cast<int32_t>(delta) * 4;
  }
  return delta;
}

void ui_waitButtonsReleased() {
  uint32_t stableSince = millis();
  while (true) {
    if (digitalRead(PIN_ENC_SW) == HIGH && digitalRead(PIN_EXT_SW) == HIGH) {
      if ((millis() - stableSince) >= 25) {
        return;
      }
    } else {
      stableSince = millis();
    }
    delay(2);
  }
}

UiButton ui_pollButtonClick() {
  bool encLow = (digitalRead(PIN_ENC_SW) == LOW);
  bool extLow = (digitalRead(PIN_EXT_SW) == LOW);
  if (!encLow && !extLow) {
    return UI_BTN_NONE;
  }

  delay(25); // Entprellzeit
  if (digitalRead(PIN_ENC_SW) == LOW) {
    ui_waitButtonsReleased();
    return UI_BTN_ENC;
  }
  if (digitalRead(PIN_EXT_SW) == LOW) {
    ui_waitButtonsReleased();
    return UI_BTN_EXT;
  }
  return UI_BTN_NONE;
}

void ui_formatResistance(float rOhm, char* buf, size_t bufSize) {
  if (buf == nullptr || bufSize == 0) return;

  if (isnan(rOhm) || rOhm < 0.0f) {
    snprintf(buf, bufSize, "unbekannt");
  } else if (rOhm > 100000.0f) {
    snprintf(buf, bufSize, ">100 kOhm");
  } else if (rOhm >= 1000.0f) {
    snprintf(buf, bufSize, "%.2f kOhm", rOhm / 1000.0f);
  } else if (rOhm < 10.0f) {
    snprintf(buf, bufSize, "%.2f Ohm", rOhm);
  } else {
    snprintf(buf, bufSize, "%.1f Ohm", rOhm);
  }
}

void ui_setLed(bool on) {
  digitalWrite(PIN_LED_RED, on ? HIGH : LOW);
}

int Modus_Auswaehlen(int startModus) {
  int modus = wrapIndex(startModus, 1, 3);
  bool dirty = true;
  ui_resetEncoder();

  while (true) {
    int delta = ui_readEncoderDelta();
    if (delta != 0) {
      modus = wrapIndex(modus + delta, 1, 3);
      dirty = true;
    }

    if (dirty) {
      const char* line1 = "";
      switch (modus) {
        case 1: line1 = "> in_in (L)";      break;
        case 2: line1 = "> in_out (L->R)";  break;
        case 3: line1 = "> beides";         break;
      }
      ui_print2("Modus waehlen:", line1);
      dirty = false;
    }

    UiButton btn = ui_pollButtonClick();
    if (btn != UI_BTN_NONE) {
      return modus;
    }

    delay(10);
  }
}

int Pinzahl_Auswaehlen(int modus, int startPins) {
  int minPins = (modus == 1) ? 2 : 1;
  int maxPins = 32;
  int pins = wrapIndex(startPins, minPins, maxPins);
  bool dirty = true;
  ui_resetEncoder();

  while (true) {
    int delta = ui_readEncoderDelta();
    if (delta != 0) {
      pins = wrapIndex(pins + delta, minPins, maxPins);
      dirty = true;
    }

    if (dirty) {
      char line1[17];
      snprintf(line1, sizeof(line1), "> %d Pins", pins);
      ui_print2("Pinzahl waehlen:", line1);
      dirty = false;
    }

    UiButton btn = ui_pollButtonClick();
    if (btn != UI_BTN_NONE) {
      return pins;
    }

    delay(10);
  }
}

void Kabel_Einstecken() {
  ui_print2("Kabel einstecken", "Taste = Starten");
  while (true) {
    UiButton btn = ui_pollButtonClick();
    if (btn != UI_BTN_NONE) {
      return;
    }
    delay(10);
  }
}

bool Speichern_Abfragen() {
  int auswahl = 1; // 1 = Ja (Standard), 0 = Nein
  bool dirty = true;
  ui_resetEncoder();

  while (true) {
    int delta = ui_readEncoderDelta();
    if (delta != 0) {
      auswahl = wrapIndex(auswahl + delta, 0, 1);
      dirty = true;
    }

    if (dirty) {
      ui_print2("Auf SD sichern?", (auswahl == 1) ? "> Ja" : "> Nein");
      dirty = false;
    }

    UiButton btn = ui_pollButtonClick();
    if (btn != UI_BTN_NONE) {
      return (auswahl == 1);
    }

    delay(10);
  }
}
