#include <Arduino.h>
#include "Kabeltesten.h"
#include <string>
#include <SD.h>
#include "abspeichern.h"
#include <vector>
#include "display.h"
#include "werteausgabe.h"


// enums and structs
enum State{
  STATE_MODUS_WAEHLEN,
  STATE_KABEL_EINSTECKEN,
  STATE_TESTEN,
  STATE_AUSGABE,
  STATE_SPEICHERN
};

enum MessModus : uint8_t {
  MODUS_END_TO_END    = 1,
  MODUS_STECKERSEITIG = 2
};

struct UiEvents {
  int encDelta  = 0;     // -1 = links, 0 = nichts, +1 = rechts
  bool encClick = false; // true genau einmal beim Encoder-Druck
  bool btnClick = false; // true genau einmal beim Push-Button-Druck
};

constexpr uint8_t MIN_PINS       = 1;
constexpr uint8_t MAX_PINS       = 25;
constexpr int     DISPLAY_ZEILEN = 2; // Anzahl gleichzeitig sichtbarer Zeilen auf dem Display
std::vector<std::vector<float>> in_out;
std::vector<std::vector<float>> in_in;

// Globale Zustandsvariablen
State currentState = STATE_MODUS_WAEHLEN;
bool stateEntered = false;
bool displayDirty = true;

MessModus modus = MODUS_END_TO_END;
int scrollIndex = 0;
uint8_t   pinAnzahl    = 1;
uint8_t  moduszahl = 0;

bool      speicherErfolg = false;
char      letzterDateiname[16] = "";


// put function declarations here:
int myFunction(int, int);
void changeState(State nextState);
void uiShowModusWaehlen(MessModus aktuellerModus);
const char* modusName(MessModus m);
void uiShowKabelEinstecken(MessModus aktuellerModus, uint8_t pins);
UiEvents readUiEvents();
void uiShowTesten(MessModus aktuellerModus, uint8_t pins);

//Hilfsfunktionen; später einfach durch echten Display Encoder und Button-Code ersetzen
UiEvents readUiEvents() {
  UiEvents ev;

  if (Serial.available() > 0) {
    char c = Serial.read();
    if (c == 'a' || c == 'A') ev.encDelta = -1;
    else if (c == 'd' || c == 'D') ev.encDelta = +1;
    else if (c == 'e' || c == 'E') ev.encClick = true;
    else if (c == 'b' || c == 'B') ev.btnClick = true;
  }

  return ev;
}

void changeState(State nextState) {
  currentState = nextState;
  stateEntered = false;
  displayDirty = true;
}

const char* modusName(MessModus m) {
  return (m == MODUS_END_TO_END) ? "End-to-End" : "Steckerseitig (L/R)";
}

void uiShowModusWaehlen(MessModus aktuellerModus) {
  Serial.println("\n=== [1] MODUS WAEHLEN ===");
  Serial.printf("  %s End-to-End\n",  aktuellerModus == MODUS_END_TO_END    ? ">" : " ");
  Serial.printf("  %s Steckerseitig (L/R)\n", aktuellerModus == MODUS_STECKERSEITIG ? ">" : " ");
  Serial.println("[a/d] drehen | [e] Encoder-Druck = Weiter");
}

void uiShowKabelEinstecken(MessModus aktuellerModus, uint8_t pins) {
  Serial.println("\n=== [2] KABEL EINSTECKEN ===");
  Serial.printf("  Modus: %s\n", modusName(aktuellerModus));
  Serial.printf("  Pin-Anzahl: %u (1..32)\n", pins);
  Serial.println("[a/d] Pins einstellen | [b] Push-Button = Test starten | [e] Zurueck");
}
void uiShowTesten(MessModus aktuellerModus, uint8_t pins) {
  Serial.println("\n=== [3] TESTEN ===");
  Serial.printf("  Messung laeuft (%s, %u Pins)...\n", modusName(aktuellerModus), pins);
}






void setup() {  
  // put your setup code here, to run once:
  Serial.begin(115200);
  int result = myFunction(3, 3);
  int anzahl;
  int modus;
  std::vector<std::vector<int>> in_out(16, std::vector<int>(16));
  std::vector<std::vector<int>> in_in;
  std::vector<std::vector<int>> out_out;
  
  for (int i = 7; i >= 1; --i) {
    in_in.push_back(std::vector<int>(i)); // Jede Zeile bekommt genau 'i' Plätze
  }


   
}

void loop() {
  // put your main code here, to run repeatedly:z
UiEvents ev = readUiEvents();
  switch (currentState) {

    // --------------------------------------------------------
    // Zustand 1: Modus wählen (End-to-End / Steckerseitig L+R)
    // --------------------------------------------------------
    case STATE_MODUS_WAEHLEN:
      //int modus = Modus_Auswaehlen();
      moduszahl = Modus_Auswaehlen();
      currentState = STATE_KABEL_EINSTECKEN;
      break;

    // --------------------------------------------------------
    // Zustand 2: Kabel einstecken & Pin-Anzahl (1..32) wählen
    // --------------------------------------------------------
    case STATE_KABEL_EINSTECKEN:
      //int pinzahl = Pinzahl_Auswaehlen();
      pinAnzahl = Pinzahl_Auswaehlen(); // wir haben die Pin-Anzahl global gespeichert, damit sie in anderen Zuständen verfügbar ist
      Kabel_Einstecken();
      //in_out.assign(pinzahl, std::vector<float>(pinzahl, 0.0f));
      in_out.assign(pinAnzahl, std::vector<float>(pinAnzahl, 0.0f));
      //for (int i = pinzahl -1; i >= 1; --i) 
      for (int i = pinAnzahl -1; i >= 1; --i){
        in_in.push_back(std::vector<float>(i, 0.0f)); // Jede Zeile bekommt genau 'i' Plätze
      }
      currentState = STATE_TESTEN;
      break;

    // --------------------------------------------------------
    // Zustand 3: Messung einmalig ausführen -> automatisch weiter
    // --------------------------------------------------------
    case STATE_TESTEN:
      matrix_scanner(pinAnzahl,moduszahl);
      // 
      currentState = STATE_AUSGABE;

      break;

    // --------------------------------------------------------
    // Zustand 4: Messdaten anzeigen & mit Encoder scrollen
    // --------------------------------------------------------
    case STATE_AUSGABE:
      WerteAusgeben(moduszahl, pinAnzahl, in_out, in_in);
      currentState = STATE_SPEICHERN;
      break;

    // --------------------------------------------------------
    // Zustand 5: Einmalig auf SD speichern -> warten auf Button
    // --------------------------------------------------------
    case STATE_SPEICHERN:
      constexpr uint8_t PIN_CLK = 36;
      constexpr uint8_t PIN_DT = 39;
      constexpr uint8_t PIN_SW  = 34;
      LiquidCrystal_I2C lcd(0x27,16,2); 

      Encoder myEnc(PIN_CLK, PIN_DT);
      long oldPosition = 0;
      lcd.init();
      lcd.backlight();
      lcd.setCursor(0,0);
      lcd.print("Speichern?");
      int antwort = 1; 

      while (digitalRead(PIN_SW) != LOW){
        long newPosition = myEnc.read() / 4;
        lcd.setCursor(0,1);
        if(newPosition < oldPosition) antwort = 0;
        if(newPosition > oldPosition) antwort = 1;
        if(newPosition != oldPosition) oldPosition = newPosition;
        if(antwort == 0) lcd.print("Nein");
        if(antwort == 1) lcd.print("Ja");
        
      if(antwort == 1)parameterspeichern(pinAnzahl, moduszahl, in_out, in_in);
      currentState = STATE_MODUS_WAEHLEN;
      break;
  }
}

// put function definitions here:
int myFunction(int x, int y) {
  return x + y;
}
