#pragma once

#include <Arduino.h>
#include <stddef.h>

enum UiButton : uint8_t {
  UI_BTN_NONE = 0,
  UI_BTN_ENC  = 1,
  UI_BTN_EXT  = 2
};

// Persistente Initialisierung & Hilfsfunktionen (nur einmal in setup() initialisieren!)
void ui_init();
void ui_printLine(uint8_t row, const char* text);
void ui_print2(const char* line0, const char* line1);
void ui_resetEncoder();
int  ui_readEncoderDelta();
void ui_waitButtonsReleased();
UiButton ui_pollButtonClick();
void ui_formatResistance(float rOhm, char* buf, size_t bufSize);
void ui_setLed(bool on);

// Menue-Bildschirme
int  Modus_Auswaehlen(int startModus = 2);
int  Pinzahl_Auswaehlen(int modus, int startPins = 8);
void Kabel_Einstecken();
bool Speichern_Abfragen();
