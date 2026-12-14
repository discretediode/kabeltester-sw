#include <Arduino.h>
#include "Kabeltesten.h"
#include<string>
#include <SD.h>
#include "abspeichern.h"
#include <vector>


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
constexpr uint8_t MAX_PINS       = 32;
constexpr int DISPLAY_ZEILEN = 4; // Anzahl gleichzeitig sichtbarer Zeilen auf dem Display

// Globale Zustandsvariablen
State currentState = STATE_MODUS_WAEHLEN;
bool stateEntered = false;
bool displayDirty = true;

MessModus modus = MODUS_END_TO_END;
int scrollIndex = 0;
uint8_t pinAnzahl    = 1;

std::vector<MessEintrag> ergebnisse;

bool speicherErfolg = false;
char letzterDateiname[16] = "";


// put function declarations here:
int myFunction(int, int);
void changeState(State nextState);
void uiShowModusWaehlen(MessModus aktuellerModus);
const char* modusName(MessModus m);
void uiShowKabelEinstecken(MessModus aktuellerModus, uint8_t pins);
UiEvents readUiEvents();
void uiShowTesten(MessModus aktuellerModus, uint8_t pins);
void uiShowAusgabe(const std::vector<MessEintrag>& daten, int startZeile);
void uiShowSpeichern(bool ok, const char* dateiname);

// Hilfsfunktionen; später einfach durch echten Display Encoder und Button-Code ersetzen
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

void uiShowAusgabe(const std::vector<MessEintrag>& daten, int startZeile) {
  Serial.println("\n=== [4] AUSGABE ===");

  if (daten.empty()) {
    Serial.println("  (Keine Messdaten vorhanden)");
  } else {
    Serial.printf("  Eintraege %d..%d von %u:\n",
                  startZeile + 1,
                  min(startZeile + DISPLAY_ZEILEN, static_cast<int>(daten.size())),
                  static_cast<unsigned>(daten.size()));

    char zeile[64];
    for (int i = 0; i < DISPLAY_ZEILEN; i++) {
      int idx = startZeile + i;
      if (idx >= static_cast<int>(daten.size())) break;

      formatMessZeile(daten[idx], zeile, sizeof(zeile));
      Serial.printf("  %s\n", zeile);
    }
  }

  Serial.println("[a/d] Scrollen | [b] Speichern (SD) | [e] Ohne Speichern zurueck");
}

void uiShowSpeichern(bool ok, const char* dateiname) {
  Serial.println("\n=== [5] SPEICHERN ===");
  if (ok) {
    Serial.printf("  Gespeichert als: %s\n", dateiname);
  } else {
    Serial.println("  FEHLER beim Speichern auf SD-Karte!");
  }
  Serial.println("[b] Push-Button = Zurueck zu Modus waehlen");
}




void setup() {
  // put your setup code here, to run once:
  Serial.begin(115200);
  delay(500);

  Serial.println("Kabeltester gestartet.");
  changeState(STATE_MODUS_WAEHLEN);
}

void loop() {
  // put your main code here, to run repeatedly:z
  UiEvents ev = readUiEvents();
  switch (currentState) 
  {

    // --------------------------------------------------------
    // Zustand 1: Modus wählen (End-to-End / Steckerseitig L+R)
    // --------------------------------------------------------
    case STATE_MODUS_WAEHLEN:
      if (!stateEntered) {
      stateEntered = true;
      displayDirty = true;
      }

      if (ev.encDelta != 0) {
        modus = (modus == MODUS_END_TO_END) ? MODUS_STECKERSEITIG : MODUS_END_TO_END;
        displayDirty = true;
      }

      if (displayDirty) {
        uiShowModusWaehlen(modus);
        displayDirty = false;
      }

      if (ev.encClick) {
        changeState(STATE_KABEL_EINSTECKEN);
      }
      break;

    // --------------------------------------------------------
    // Zustand 2: Kabel einstecken & Pin-Anzahl (1..32) wählen
    // --------------------------------------------------------
    case STATE_KABEL_EINSTECKEN:
      if (!stateEntered) {
        stateEntered = true;
        displayDirty = true;
      }

      if (ev.encDelta != 0) {
        int neu = static_cast<int>(pinAnzahl) + ev.encDelta;
        if (neu < MIN_PINS) neu = MIN_PINS;
        if (neu > MAX_PINS) neu = MAX_PINS;

        if (neu != pinAnzahl) {
          pinAnzahl = static_cast<uint8_t>(neu);
          displayDirty = true;
        }
      }

      if (displayDirty) {
        uiShowKabelEinstecken(modus, pinAnzahl);
        displayDirty = false;
      }

      if (ev.btnClick) {
        changeState(STATE_TESTEN);
      } else if (ev.encClick) {
        changeState(STATE_MODUS_WAEHLEN); // Zurück zur Moduswahl
      }
      break;

    // --------------------------------------------------------
    // Zustand 3: Messung einmalig ausführen -> automatisch weiter
    // --------------------------------------------------------
    case STATE_TESTEN:
       if (!stateEntered) {
        stateEntered = true;
        uiShowTesten(modus, pinAnzahl);

        matrix_scanner(pinAnzahl, static_cast<uint8_t>(modus), ergebnisse);

        scrollIndex = 0;
        changeState(STATE_AUSGABE);
      }   
      break;

    // --------------------------------------------------------
    // Zustand 4: Messdaten anzeigen & mit Encoder scrollen
    // --------------------------------------------------------
    case STATE_AUSGABE:
      if (!stateEntered) {
      stateEntered = true;
      displayDirty = true;
      }

      if (ev.encDelta != 0 && !ergebnisse.empty()) {
        int maxScroll = static_cast<int>(ergebnisse.size()) - 1;
        int neu = scrollIndex + ev.encDelta;
        if (neu < 0) neu = 0;
        if (neu > maxScroll) neu = maxScroll;

        if (neu != scrollIndex) {
          scrollIndex = neu;
          displayDirty = true;
        }
      }

      if (displayDirty) {
        uiShowAusgabe(ergebnisse, scrollIndex);
        displayDirty = false;
      }

      if (ev.btnClick) {
        changeState(STATE_SPEICHERN);
      } else if (ev.encClick) {
        changeState(STATE_MODUS_WAEHLEN); // Ohne Speichern zurück
      }
      break;

    // --------------------------------------------------------
    // Zustand 5: Einmalig auf SD speichern -> warten auf Button
    // --------------------------------------------------------
    case STATE_SPEICHERN:
      // Messdaten speichern
      if (!stateEntered) {
        stateEntered = true;
        speicherErfolg = parameterspeichern(ergebnisse, letzterDateiname, sizeof(letzterDateiname));
        uiShowSpeichern(speicherErfolg, letzterDateiname);
        displayDirty = false;
      }

      if (ev.btnClick) {
        changeState(STATE_MODUS_WAEHLEN);
      }
      break;      
  }
}

