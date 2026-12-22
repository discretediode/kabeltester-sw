#include "hardware_test.h"

#include <Arduino.h>
#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include <Encoder.h>
#include <LiquidCrystal_I2C.h>
#include <driver/gpio.h>
#include <math.h>
#include <string.h>
#include <vector>

#include "hw_pins.h"
#include "Kabeltesten.h"
#include "abspeichern.h"

// ============================================================================
// Status-Typen & Datenstrukturen
// ============================================================================

enum TestStatus : uint8_t {
  ST_NOT_RUN = 0,
  ST_PASS,
  ST_WARN,
  ST_FAIL,
  ST_SKIP
};

static const char* statusStr(TestStatus s) {
  switch (s) {
    case ST_PASS: return "PASS";
    case ST_WARN: return "WARN";
    case ST_FAIL: return "FAIL";
    case ST_SKIP: return "SKIP";
    default:      return "----";
  }
}

enum TestId : uint8_t {
  TID_I2C = 0,
  TID_LCD,
  TID_LED,
  TID_INPUTS,
  TID_SD,
  TID_ADC,
  TID_MUX_L,
  TID_MUX_R_IDLE,
  TID_MUX_R_LOOP,
  TID_NORMAL_PIPE,
  TID_COUNT
};

static const char* const kTestNames[TID_COUNT] = {
  "I2C-Bus",
  "LCD 16x2",
  "LED IO27",
  "Enc/Taster",
  "SD-Karte",
  "ADS1115",
  "MUX-L 32Ch",
  "MUX-R Idle",
  "MUX-R 1:1",
  "Normal-Scan"
};

struct MuxChanResult {
  float uOn;
  float rOn;
  float maxFlipU;
  float adjShortU;
  bool passContinuity;
  bool passIsolation;
  bool passAdj;
};

struct MuxLReport {
  bool enL1DisableOk;
  bool enL2DisableOk;
  bool crossL1ToL2Ok;
  bool crossL2ToL1Ok;
  float crossL1ToL2U;
  float crossL2ToL1U;
  MuxChanResult ch[32];
  int passCount;
  int contFailCount;
  int isoFailCount;
  int adjFailCount;
  int upperFailCount; // Kanaele 8..15 und 24..31 (ADC_S3 / GPIO 1 Indikator)
  float avgRon;
  int ronSamples;
};

struct AdcReport {
  bool connected;
  float a0Min, a0Max, a0Avg;
  float a1Min, a1Max, a1Avg;
  float a2Avg;
  float a3Avg;
  int rdyState;
  int8_t lastErr;
  bool passIdle;
  bool passNoise;
};

struct MuxRIdleReport {
  float maxU;
  float chU[32];
  int failCount;
};

struct InputEvent {
  int delta;
  bool encClick;
  bool extClick;
  char serialChar;
};

// ============================================================================
// Modul-Zustand
// ============================================================================

static bool g_serialActive = true;
static LiquidCrystal_I2C* g_lcd = nullptr;
static uint8_t g_lcdAddr = 0;
static Encoder* g_enc = nullptr;
static long g_encLastPos = 0;

static bool g_btnEncState = HIGH;
static bool g_btnEncRaw = HIGH;
static uint32_t g_btnEncTs = 0;

static bool g_btnExtState = HIGH;
static bool g_btnExtRaw = HIGH;
static uint32_t g_btnExtTs = 0;

static bool g_sdOk = false;
static bool g_adcConnected = false;
static float g_measuredMuxRonL = 0.0f;

static TestStatus g_status[TID_COUNT];
static int g_menuIndex = 0;
static bool g_menuDirty = true;

constexpr uint8_t MENU_COUNT = 12;
static const char* const kMenuLabels[MENU_COUNT] = {
  "1.Auto-Komplett",
  "2.I2C-Bus Scan",
  "3.LCD Display",
  "4.LED (IO27)",
  "5.Encoder/Taster",
  "6.SD-Karte",
  "7.ADS1115 ADC",
  "8.MUX-L 32Ch",
  "9.MUX-R 1:1",
  "10.Live-Ohmmeter",
  "11.Normal-Scan",
  "12.Status-Uebers"
};

// ============================================================================
// Hilfsfunktionen: LCD, Serial/MUX-Umschaltung, Eingaben
// ============================================================================

static void lcdPrint2(const char* l0, const char* l1) {
  if (g_lcd == nullptr) return;
  char buf[17];

  snprintf(buf, sizeof(buf), "%-16.16s", l0 ? l0 : "");
  g_lcd->setCursor(0, 0);
  g_lcd->print(buf);

  snprintf(buf, sizeof(buf), "%-16.16s", l1 ? l1 : "");
  g_lcd->setCursor(0, 1);
  g_lcd->print(buf);
}

// ACHTUNG: GPIO 1 (TXD0) = ADC_S3 und GPIO 3 (RXD0) = ADC_RDY!
// Waehrend des MUX-Betriebs darf KEINE Serial.*-Funktion aufgerufen werden.
static void enterMuxMode() {
  if (g_serialActive) {
    Serial.flush();
    delay(15);
    Serial.end();
    g_serialActive = false;
  }
  gpio_reset_pin((gpio_num_t)ADC_S3);
  gpio_reset_pin((gpio_num_t)ADC_RDY);
  Kabel_ini();
  Wire.setClock(100000); // PCF8574 LCD + ADS1115 vertragen 100 kHz gemeinsam sicher
}

static void exitMuxMode() {
  Kabel_disableAll();
  if (!g_serialActive) {
    Serial.begin(115200);
    delay(30);
    g_serialActive = true;
    Serial.println();
  }
}

static void resetInputTracking() {
  if (g_enc != nullptr) {
    g_encLastPos = g_enc->read() / 4;
  }
  g_btnEncRaw = digitalRead(PIN_ENC_SW);
  g_btnEncState = g_btnEncRaw;
  g_btnEncTs = millis();

  g_btnExtRaw = digitalRead(PIN_EXT_SW);
  g_btnExtState = g_btnExtRaw;
  g_btnExtTs = millis();
}

static InputEvent pollInput() {
  InputEvent ev = {0, false, false, 0};

  if (g_enc != nullptr) {
    long pos = g_enc->read() / 4;
    if (pos != g_encLastPos) {
      ev.delta = static_cast<int>(pos - g_encLastPos);
      g_encLastPos = pos;
    }
  }

  uint32_t now = millis();
  constexpr uint32_t DEBOUNCE_MS = 35;

  bool rawEnc = digitalRead(PIN_ENC_SW);
  if (rawEnc != g_btnEncRaw) {
    g_btnEncRaw = rawEnc;
    g_btnEncTs = now;
  }
  if ((now - g_btnEncTs) >= DEBOUNCE_MS && rawEnc != g_btnEncState) {
    g_btnEncState = rawEnc;
    if (g_btnEncState == LOW) {
      ev.encClick = true;
    }
  }

  bool rawExt = digitalRead(PIN_EXT_SW);
  if (rawExt != g_btnExtRaw) {
    g_btnExtRaw = rawExt;
    g_btnExtTs = now;
  }
  if ((now - g_btnExtTs) >= DEBOUNCE_MS && rawExt != g_btnExtState) {
    g_btnExtState = rawExt;
    if (g_btnExtState == LOW) {
      ev.extClick = true;
    }
  }

  if (g_serialActive && Serial.available() > 0) {
    char c = Serial.read();
    if (c == '\r' || c == '\n') {
      // Zeilenumbrueche ignorieren
    } else {
      ev.serialChar = c;
      if (c == 'a' || c == 'A') ev.delta -= 1;
      else if (c == 'd' || c == 'D') ev.delta += 1;
      else if (c == 'e' || c == 'E') ev.encClick = true;
      else if (c == 'b' || c == 'B') ev.extClick = true;
    }
  }

  return ev;
}

static void waitButtonsReleased(uint32_t timeoutMs = 2000) {
  uint32_t start = millis();
  while ((digitalRead(PIN_ENC_SW) == LOW || digitalRead(PIN_EXT_SW) == LOW) &&
         (millis() - start) < timeoutMs) {
    delay(10);
  }
  delay(20);
  if (g_serialActive) {
    while (Serial.available() > 0) {
      Serial.read();
    }
  }
  resetInputTracking();
}

static void flushMuxSelectPinsSafe() {
  // Alle MUX-Enable-Pins direkt auf HIGH (inaktiv) setzen, ohne UART0 anzufassen
  constexpr uint8_t enablePins[] = {ADC_L1_E, ADC_L2_E, ADC_R1_E, ADC_R2_E, PWR_L1_E, PWR_L2_E};
  for (uint8_t p : enablePins) {
    pinMode(p, OUTPUT);
    digitalWrite(p, HIGH);
  }
}

static void setMuxPwrL(uint8_t pinIdx) {
  if (pinIdx < 16) {
    muxPWR_L2.disable();
    muxPWR_L1.setChannel(pinIdx);
    muxPWR_L1.enable();
  } else {
    muxPWR_L1.disable();
    muxPWR_L2.setChannel(pinIdx - 16);
    muxPWR_L2.enable();
  }
}

static void setMuxAdcL(uint8_t pinIdx) {
  if (pinIdx < 16) {
    muxADC_L2.disable();
    muxADC_L1.setChannel(pinIdx);
    muxADC_L1.enable();
  } else {
    muxADC_L1.disable();
    muxADC_L2.setChannel(pinIdx - 16);
    muxADC_L2.enable();
  }
}

static void setMuxAdcR(uint8_t pinIdx) {
  if (pinIdx < 16) {
    muxADC_R2.disable();
    muxADC_R1.setChannel(pinIdx);
    muxADC_R1.enable();
  } else {
    muxADC_R1.disable();
    muxADC_R2.setChannel(pinIdx - 16);
    muxADC_R2.enable();
  }
}

static float calcRon(float uMess, float rKnown) {
  if (isnan(uMess) || uMess <= 0.01f) return 1e9f;
  if (uMess >= V_SUPPLY) return 0.0f;
  return rKnown * (V_SUPPLY - uMess) / uMess;
}

static void waitForAckSerialOrBtn(const char* l0, const char* l1, uint32_t timeoutMs = 15000) {
  lcdPrint2(l0, l1);
  if (g_serialActive) {
    Serial.println("  -> Weiter mit [Enc-Taster / Ext-Taster] oder Serial [e/b]");
  }
  waitButtonsReleased();
  uint32_t start = millis();
  while ((millis() - start) < timeoutMs) {
    InputEvent ev = pollInput();
    if (ev.encClick || ev.extClick) break;
    delay(10);
  }
  waitButtonsReleased();
}

static TestStatus askUserOkFail(const char* lcd0, const char* lcd1, uint32_t timeoutMs = 10000) {
  lcdPrint2(lcd0, lcd1);
  if (g_serialActive) {
    Serial.println("  -> Bestaetigen: [Enc-Taster / e] = OK | [Ext-Taster / b] = FAIL (Timeout 10s = WARN)");
  }
  waitButtonsReleased();
  uint32_t start = millis();
  while ((millis() - start) < timeoutMs) {
    InputEvent ev = pollInput();
    if (ev.encClick) {
      waitButtonsReleased();
      return ST_PASS;
    }
    if (ev.extClick) {
      waitButtonsReleased();
      return ST_FAIL;
    }
    delay(10);
  }
  return ST_WARN;
}

// ============================================================================
// Einzeltests
// ============================================================================

static void test_I2C() {
  Serial.println("\n=== [1] I2C-BUS SCAN (SDA=21, SCL=22, 100kHz) ===");
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  Wire.setClock(100000);

  uint8_t foundCount = 0;
  uint8_t foundLcdAddr = 0;
  bool foundAdc = false;

  for (uint8_t addr = 0x03; addr <= 0x77; addr++) {
    Wire.beginTransmission(addr);
    uint8_t err = Wire.endTransmission();
    if (err == 0) {
      foundCount++;
      const char* note = "";
      if (addr == LCD_I2C_ADDR) {
        note = " (LCD PCF8574 Standard)";
        if (foundLcdAddr == 0) foundLcdAddr = addr;
      } else if (addr == LCD_I2C_ADDR_ALT) {
        note = " (LCD PCF8574A Alternativ)";
        if (foundLcdAddr == 0) foundLcdAddr = addr;
      } else if (addr == ADS1115_I2C_ADDR) {
        note = " (ADS1115 ADC)";
        foundAdc = true;
      } else if (addr >= 0x49 && addr <= 0x4B) {
        note = " (ADS1115 andere ADDR-Belegung!)";
      }
      Serial.printf("  Geraet gefunden: 0x%02X%s\n", addr, note);
    }
  }

  g_adcConnected = foundAdc;

  if (foundLcdAddr != 0 && g_lcd == nullptr) {
    g_lcdAddr = foundLcdAddr;
    g_lcd = new LiquidCrystal_I2C(g_lcdAddr, 16, 2);
    g_lcd->init();
    g_lcd->backlight();
  }

  Serial.printf("  Gesamt: %u Geraet(e) | LCD: %s | ADS1115 (0x48): %s\n",
                foundCount,
                foundLcdAddr ? "OK" : "FEHLT",
                foundAdc ? "OK" : "FEHLT");

  if (foundLcdAddr != 0 && foundAdc) {
    g_status[TID_I2C] = ST_PASS;
  } else if (foundLcdAddr != 0 || foundAdc) {
    g_status[TID_I2C] = ST_WARN;
  } else {
    g_status[TID_I2C] = ST_FAIL;
  }

  char l1[17];
  snprintf(l1, sizeof(l1), "L:%s A:%s (%u)", foundLcdAddr ? "OK" : "--", foundAdc ? "OK" : "--", foundCount);
  lcdPrint2("I2C-Bus Scan", l1);
  Serial.printf("  => Ergebnis: %s\n", statusStr(g_status[TID_I2C]));
}

static void test_LCD(bool interactive) {
  Serial.printf("\n=== [2] LCD 16x2 DISPLAY TEST (Addr 0x%02X) ===\n", g_lcdAddr);
  if (g_lcd == nullptr) {
    Serial.println("  Kein LCD am I2C-Bus gefunden!");
    g_status[TID_LCD] = ST_FAIL;
    Serial.printf("  => Ergebnis: %s\n", statusStr(g_status[TID_LCD]));
    return;
  }

  g_lcd->init();
  g_lcd->backlight();

  // Backlight-Blinktest (2x)
  for (int i = 0; i < 2; i++) {
    lcdPrint2("LCD Backlight", "Blink-Test...");
    g_lcd->noBacklight();
    delay(180);
    g_lcd->backlight();
    delay(180);
  }

  // Alle 32 Zeichen mit Vollblock (0xFF) testen
  g_lcd->setCursor(0, 0);
  for (int c = 0; c < 16; c++) g_lcd->write(0xFF);
  g_lcd->setCursor(0, 1);
  for (int c = 0; c < 16; c++) g_lcd->write(0xFF);
  delay(interactive ? 600 : 300);

  // Koordinatentest
  lcdPrint2("0123456789ABCDEF", "Zeile2: LCD OK? ");
  Serial.printf("  LCD initialisiert an 0x%02X, Backlight & 16x2 Koordinaten beschrieben.\n", g_lcdAddr);

  if (interactive) {
    g_status[TID_LCD] = askUserOkFail("0123456789ABCDEF", "Enc=OK Ext=FAIL ");
  } else {
    g_status[TID_LCD] = ST_PASS;
  }
  Serial.printf("  => Ergebnis: %s\n", statusStr(g_status[TID_LCD]));
}

static void test_LED(bool interactive) {
  Serial.println("\n=== [3] LED-TEST (USR_LED_RE an GPIO 27) ===");
  Serial.println("  Hinweis V4: Nur USR_LED_RE (IO27) ist an den ESP32 verdrahtet (GE/GN unbeschaltet).");
  pinMode(PIN_LED_RED, OUTPUT);

  if (!interactive) {
    lcdPrint2("LED-Test IO27", "Blinkt 3x...");
    for (int i = 0; i < 3; i++) {
      digitalWrite(PIN_LED_RED, HIGH);
      delay(150);
      digitalWrite(PIN_LED_RED, LOW);
      delay(150);
    }
    g_status[TID_LED] = ST_WARN; // Visuelle Bestaetigung nur im interaktiven Modus
    Serial.println("  3x geblinkt (automatisch -> WARN, bitte visuell im Menue pruefen).");
  } else {
    lcdPrint2("LED IO27 blinkt", "Enc=OK Ext=FAIL ");
    Serial.println("  LED IO27 blinkt jetzt. [Enc-Taster / e] = OK | [Ext-Taster / b] = FAIL");
    waitButtonsReleased();
    uint32_t lastToggle = 0;
    bool ledOn = false;
    TestStatus res = ST_WARN;
    uint32_t start = millis();

    while ((millis() - start) < 20000) {
      if ((millis() - lastToggle) >= 300) {
        lastToggle = millis();
        ledOn = !ledOn;
        digitalWrite(PIN_LED_RED, ledOn ? HIGH : LOW);
      }
      InputEvent ev = pollInput();
      if (ev.encClick) {
        res = ST_PASS;
        break;
      }
      if (ev.extClick) {
        res = ST_FAIL;
        break;
      }
      delay(10);
    }
    digitalWrite(PIN_LED_RED, LOW);
    waitButtonsReleased();
    g_status[TID_LED] = res;
  }

  Serial.printf("  => Ergebnis: %s\n", statusStr(g_status[TID_LED]));
}

static void test_InputPullups() {
  Serial.println("\n=== [4] EINGAENGE RUHEPEGEL / PULL-UP-CHECK ===");
  Serial.println("  Hinweis: GPIO 34..39 sind input-only OHNE interne Pull-Ups (ext. 10k R5..R8).");

  int clk = digitalRead(PIN_ENC_CLK);
  int dt  = digitalRead(PIN_ENC_DT);
  int esw = digitalRead(PIN_ENC_SW);
  int xsw = digitalRead(PIN_EXT_SW);

  Serial.printf("  Ruhepegel: CLK(34)=%d | DT(39)=%d | ENC_SW(35)=%d | EXT_SW(36)=%d\n",
                clk, dt, esw, xsw);

  if (esw == HIGH && xsw == HIGH) {
    // Ruhepegel OK; Dreh- und Tastfunktion erst im interaktiven Test verifiziert
    if (g_status[TID_INPUTS] == ST_NOT_RUN) {
      g_status[TID_INPUTS] = ST_WARN;
    }
    lcdPrint2("Taster Pull-Up", "SW35/36 HIGH OK");
    Serial.println("  Pull-Ups R5 (SW35) und R8 (SW36) sehen OK aus. Interaktiver Test im Menue.");
  } else {
    g_status[TID_INPUTS] = ST_FAIL;
    lcdPrint2("Taster Pull-Up!", "FEHLER: LOW Ruhe");
    Serial.println("  FEHLER: Mindestens ein Taster ist in Ruhe LOW (Pull-Up fehlt / Kurzschluss / gedrueckt)!");
  }
  Serial.printf("  => Ergebnis: %s\n", statusStr(g_status[TID_INPUTS]));
}

static void test_InputsInteractive() {
  Serial.println("\n=== [4] INTERAKTIVER ENCODER- & TASTER-TEST ===");
  Serial.println("  Jeder Einzelschritt hat 15s Timeout (danach automatisches Ueberspringen).");

  bool okRight = false, okLeft = false, okEncSw = false, okExtSw = false;

  // 1) Encoder rechts drehen (>= +3)
  waitButtonsReleased();
  long acc = 0;
  lcdPrint2("Encoder RECHTS", "Drehen: 0/3     ");
  Serial.println("  1/4: Encoder mind. 3 Rasten RECHTS drehen (oder 3x Serial [d])...");
  uint32_t start = millis();
  while ((millis() - start) < 15000) {
    InputEvent ev = pollInput();
    if (ev.delta != 0) {
      acc += ev.delta;
      char l1[17];
      snprintf(l1, sizeof(l1), "Drehen: %ld/3", acc);
      lcdPrint2("Encoder RECHTS", l1);
      Serial.printf("    Encoder Pos-Delta: %ld\n", acc);
      if (acc >= 3) { okRight = true; break; }
    }
    delay(10);
  }
  Serial.printf("    -> Rechts: %s\n", okRight ? "OK" : "FAIL/TIMEOUT");

  // 2) Encoder links drehen (<= -3)
  acc = 0;
  lcdPrint2("Encoder LINKS", "Drehen: 0/-3    ");
  Serial.println("  2/4: Encoder mind. 3 Rasten LINKS drehen (oder 3x Serial [a])...");
  start = millis();
  while ((millis() - start) < 15000) {
    InputEvent ev = pollInput();
    if (ev.delta != 0) {
      acc += ev.delta;
      char l1[17];
      snprintf(l1, sizeof(l1), "Drehen: %ld/-3", acc);
      lcdPrint2("Encoder LINKS", l1);
      Serial.printf("    Encoder Pos-Delta: %ld\n", acc);
      if (acc <= -3) { okLeft = true; break; }
    }
    delay(10);
  }
  Serial.printf("    -> Links: %s\n", okLeft ? "OK" : "FAIL/TIMEOUT");

  // 3) ROT_ENC_SW (GPIO 35) druecken
  waitButtonsReleased();
  lcdPrint2("ROT_ENC_SW (35)", "Bitte druecken! ");
  Serial.println("  3/4: Encoder-Taster ROT_ENC_SW (GPIO 35) druecken...");
  start = millis();
  while ((millis() - start) < 15000) {
    if (digitalRead(PIN_ENC_SW) == LOW) {
      delay(35);
      if (digitalRead(PIN_ENC_SW) == LOW) {
        okEncSw = true;
        lcdPrint2("ROT_ENC_SW (35)", "OK! Loslassen...");
        waitButtonsReleased();
        break;
      }
    }
    delay(10);
  }
  Serial.printf("    -> ROT_ENC_SW (35): %s\n", okEncSw ? "OK" : "FAIL/TIMEOUT");

  // 4) EXT_SW (GPIO 36) druecken
  waitButtonsReleased();
  lcdPrint2("EXT_SW (36)", "Bitte druecken! ");
  Serial.println("  4/4: Externen Taster EXT_SW (GPIO 36) druecken...");
  start = millis();
  while ((millis() - start) < 15000) {
    if (digitalRead(PIN_EXT_SW) == LOW) {
      delay(35);
      if (digitalRead(PIN_EXT_SW) == LOW) {
        okExtSw = true;
        lcdPrint2("EXT_SW (36)", "OK! Loslassen...");
        waitButtonsReleased();
        break;
      }
    }
    delay(10);
  }
  Serial.printf("    -> EXT_SW (36): %s\n", okExtSw ? "OK" : "FAIL/TIMEOUT");

  int okCount = (okRight ? 1 : 0) + (okLeft ? 1 : 0) + (okEncSw ? 1 : 0) + (okExtSw ? 1 : 0);
  g_status[TID_INPUTS] = (okCount == 4) ? ST_PASS : (okCount > 0 ? ST_WARN : ST_FAIL);

  char l1[17];
  snprintf(l1, sizeof(l1), "OK: %d/4 (%s)", okCount, statusStr(g_status[TID_INPUTS]));
  lcdPrint2("Encoder/Taster", l1);
  Serial.printf("  => Ergebnis: %s (%d/4)\n", statusStr(g_status[TID_INPUTS]), okCount);
  delay(800);
}

static void test_SD() {
  Serial.println("\n=== [5] SD-KARTEN-TEST (SPI: SCK=18 MISO=19 MOSI=23 CS=5) ===");
  lcdPrint2("SD-Karte Test", "Initialisiere...");
  g_sdOk = false;

  SD.end();
  SPI.begin(PIN_SPI_SCK, PIN_SPI_MISO, PIN_SPI_MOSI, PIN_SPI_CS);

  if (!SD.begin(PIN_SPI_CS)) {
    Serial.println("  FEHLER: SD.begin(CS=5) fehlgeschlagen!");
    Serial.println("  Pruefen: Karte eingelegt? FAT32? SPI-Pins? 3.3V/5V-Pegelwandler?");
    g_status[TID_SD] = ST_FAIL;
    lcdPrint2("SD-Karte Test", "FAIL: Init Err! ");
    Serial.printf("  => Ergebnis: %s\n", statusStr(g_status[TID_SD]));
    return;
  }

  // 1) Einfacher R/W-Test mit striktem 8.3-Dateinamen
  const char* testPath = "/hwtest.txt";
  const char* payload  = "KABELTESTER_V4_SD_OK_123456\n";

  if (SD.exists(testPath)) {
    SD.remove(testPath);
  }

  File wf = SD.open(testPath, FILE_WRITE);
  if (!wf) {
    Serial.println("  FEHLER: Konnte /hwtest.txt nicht zum Schreiben oeffnen!");
    g_status[TID_SD] = ST_FAIL;
    lcdPrint2("SD-Karte Test", "FAIL: Write Err ");
    return;
  }
  wf.print(payload);
  wf.flush();
  wf.close();

  bool existsOk = SD.exists(testPath);
  String readBack;
  File rf = SD.open(testPath, FILE_READ);
  if (rf) {
    while (rf.available()) {
      readBack += static_cast<char>(rf.read());
    }
    rf.close();
  }
  bool compareOk = existsOk && (readBack == payload);
  SD.remove(testPath);

  Serial.printf("  R/W-Test (/hwtest.txt): exist=%s | verify=%s\n",
                existsOk ? "OK" : "FAIL",
                compareOk ? "OK" : "FAIL");

  // 2) Test der echten Firmware-Speicherfunktion parameterspeichern()
  std::vector<std::vector<float>> dummyOut = {
    {0.5f, 500.0f},
    {5000.0f, 1e9f}
  };
  std::vector<std::vector<float>> dummyIn = {
    {0.8f}
  };
  char savedName[16] = "";
  bool saveOk = parameterspeichern(2, 3, dummyOut, dummyIn, savedName, sizeof(savedName));
  bool verifySave = false;

  if (saveOk && savedName[0] != '\0') {
    File sf = SD.open(savedName, FILE_READ);
    if (sf) {
      size_t sz = sf.size();
      verifySave = (sz > 50);
      Serial.printf("  parameterspeichern() -> %s (%u Bytes)\n", savedName, static_cast<unsigned>(sz));
      sf.close();
    }
    SD.remove(savedName); // Temp-Testdatei wieder entfernen
  } else {
    Serial.println("  FEHLER: parameterspeichern() gab false zurueck!");
  }

  g_sdOk = compareOk && verifySave;
  g_status[TID_SD] = g_sdOk ? ST_PASS : (compareOk ? ST_WARN : ST_FAIL);

  lcdPrint2("SD-Karte Test", g_sdOk ? "PASS: R/W + Save" : "FEHLER bei SD!  ");
  Serial.printf("  => Ergebnis: %s\n", statusStr(g_status[TID_SD]));
}

static void test_ADC() {
  Serial.println("\n=== [6] ADS1115 ADC-TEST (I2C 0x48, AIN0=L, AIN1=R) ===");
  lcdPrint2("ADS1115 ADC", "Messe Ruhepegel ");

  AdcReport rep = {};
  rep.a0Min = 99.0f; rep.a0Max = -99.0f;
  rep.a1Min = 99.0f; rep.a1Max = -99.0f;

  // --- MUX/ADC-Phase (KEIN Serial!) ---
  enterMuxMode();
  rep.connected = adc.isConnected();
  if (rep.connected) {
    adc.setGain(GAIN_4_096V);
    adc.getError(); // Vorherige Fehler loeschen

    constexpr int N = 5;
    for (int i = 0; i < N; i++) {
      float u0 = adc.readVolt(CH_A0);
      float u1 = adc.readVolt(CH_A1);
      if (u0 < rep.a0Min) rep.a0Min = u0;
      if (u0 > rep.a0Max) rep.a0Max = u0;
      rep.a0Avg += u0;

      if (u1 < rep.a1Min) rep.a1Min = u1;
      if (u1 > rep.a1Max) rep.a1Max = u1;
      rep.a1Avg += u1;
      delay(5);
    }
    rep.a0Avg /= N;
    rep.a1Avg /= N;
    rep.a2Avg = adc.readVolt(CH_A2);
    rep.a3Avg = adc.readVolt(CH_A3);
    rep.rdyState = digitalRead(ADC_RDY);
    rep.lastErr = adc.getError();
  }
  exitMuxMode();
  // --- Ende MUX/ADC-Phase ---

  g_adcConnected = rep.connected;

  if (!rep.connected) {
    Serial.println("  FEHLER: ADS1115 (0x48) nicht erreichbar!");
    g_status[TID_ADC] = ST_FAIL;
    lcdPrint2("ADS1115 ADC", "FAIL: Kein I2C! ");
    Serial.printf("  => Ergebnis: %s\n", statusStr(g_status[TID_ADC]));
    return;
  }

  float a0Spread = rep.a0Max - rep.a0Min;
  float a1Spread = rep.a1Max - rep.a1Min;
  rep.passIdle  = (fabsf(rep.a0Avg) < 0.05f) && (fabsf(rep.a1Avg) < 0.05f);
  rep.passNoise = (a0Spread < 0.015f) && (a1Spread < 0.015f);

  Serial.printf("  CH_A0 (ANALOG_L, R14=1k): avg=%.4f V | min=%.4f | max=%.4f | spread=%.4f V\n",
                rep.a0Avg, rep.a0Min, rep.a0Max, a0Spread);
  Serial.printf("  CH_A1 (ANALOG_R, R15=1k): avg=%.4f V | min=%.4f | max=%.4f | spread=%.4f V\n",
                rep.a1Avg, rep.a1Min, rep.a1Max, a1Spread);
  Serial.printf("  CH_A2 (offen): %.4f V | CH_A3 (offen): %.4f V | ADC_RDY(IO3)=%d | Err=%d\n",
                rep.a2Avg, rep.a3Avg, rep.rdyState, rep.lastErr);

  if (rep.lastErr == ADC_OK && rep.passIdle && rep.passNoise) {
    g_status[TID_ADC] = ST_PASS;
  } else if (rep.lastErr == ADC_OK) {
    g_status[TID_ADC] = ST_WARN;
  } else {
    g_status[TID_ADC] = ST_FAIL;
  }

  char l1[17];
  snprintf(l1, sizeof(l1), "L:%.2f R:%.2f %s", rep.a0Avg, rep.a1Avg,
           g_status[TID_ADC] == ST_PASS ? "OK" : "!");
  lcdPrint2("ADS1115 Ruhe", l1);
  Serial.printf("  => Ergebnis: %s\n", statusStr(g_status[TID_ADC]));
}

static void test_MuxL() {
  Serial.println("\n=== [7] MUX-L 32-KANAL AUTO-SELBSTTEST (OHNE KABEL!) ===");
  Serial.println("  Hinweis: Serial wird kurz deaktiviert (GPIO 1=ADC_S3, GPIO 3=ADC_RDY).");
  Serial.flush();
  lcdPrint2("MUX-L 32Ch Test", "Laeuft (ohne K.)");

  static MuxLReport rep;
  memset(&rep, 0, sizeof(rep));

  // --- MUX/ADC-Phase (KEIN Serial!) ---
  enterMuxMode();
  bool adcOk = adc.isConnected();
  if (adcOk) {
    // 1) Enable/Disable-Tests fuer L1 (U5/U6) und L2 (U7/U8)
    Kabel_disableAll();
    setMuxPwrL(0);
    setMuxAdcL(0);
    muxADC_L1.disable();
    delay(2);
    float uDisL1 = adc.readVolt(CH_A0);
    rep.enL1DisableOk = (fabsf(uDisL1) < 0.05f);

    Kabel_disableAll();
    setMuxPwrL(16);
    setMuxAdcL(16);
    muxADC_L2.disable();
    delay(2);
    float uDisL2 = adc.readVolt(CH_A0);
    rep.enL2DisableOk = (fabsf(uDisL2) < 0.05f);

    // 2) Cross-Bank-Isolation (L1 <-> L2)
    Kabel_disableAll();
    setMuxPwrL(0);
    setMuxAdcL(16);
    delay(2);
    rep.crossL1ToL2U = adc.readVolt(CH_A0);
    rep.crossL1ToL2Ok = (fabsf(rep.crossL1ToL2U) < 0.05f);

    Kabel_disableAll();
    setMuxPwrL(16);
    setMuxAdcL(0);
    delay(2);
    rep.crossL2ToL1U = adc.readVolt(CH_A0);
    rep.crossL2ToL1Ok = (fabsf(rep.crossL2ToL1U) < 0.05f);

    // 3) Alle 32 Kanaele testen (Durchgang, R_ON, 4-Bit-Adressisolation, Nachbarpin-Schluss)
    for (uint8_t p = 0; p < 32; p++) {
      Kabel_disableAll();
      setMuxPwrL(p);
      setMuxAdcL(p);
      delay(2);
      float uOn = adc.readVolt(CH_A0);
      float rOn = calcRon(uOn, R_KNOWN_L);

      // 4-Bit-Adress-Flip-Isolation (prueft S0..S3 Leitungen)
      uint8_t base = (p < 16) ? 0 : 16;
      uint8_t ch = p - base;
      float maxFlip = 0.0f;
      for (uint8_t b = 0; b < 4; b++) {
        uint8_t alt = base + (ch ^ (1 << b));
        setMuxAdcL(alt);
        delay(2);
        float uAlt = fabsf(adc.readVolt(CH_A0));
        if (uAlt > maxFlip) maxFlip = uAlt;
      }

      // Nachbarpin-Kurzschlusspruefung innerhalb derselben Bank
      float uAdj = 0.0f;
      if (ch < 15) {
        setMuxAdcL(p + 1);
        delay(2);
        uAdj = fabsf(adc.readVolt(CH_A0));
      }

      MuxChanResult& r = rep.ch[p];
      r.uOn = uOn;
      r.rOn = rOn;
      r.maxFlipU = maxFlip;
      r.adjShortU = uAdj;
      r.passContinuity = (uOn >= 1.80f && uOn <= 3.10f);
      r.passIsolation  = (maxFlip < 0.05f);
      r.passAdj        = (uAdj < 0.05f);

      if (!r.passContinuity) {
        rep.contFailCount++;
        if (ch >= 8) rep.upperFailCount++;
      }
      if (!r.passIsolation) rep.isoFailCount++;
      if (!r.passAdj)       rep.adjFailCount++;

      if (r.passContinuity && r.passIsolation && r.passAdj) {
        rep.passCount++;
        rep.avgRon += rOn;
        rep.ronSamples++;
      }
    }
  }
  exitMuxMode();
  // --- Ende MUX/ADC-Phase ---

  if (!adcOk) {
    Serial.println("  FEHLER: ADS1115 nicht erreichbar - MUX-L Test abgebrochen.");
    g_status[TID_MUX_L] = ST_FAIL;
    lcdPrint2("MUX-L 32Ch Test", "FAIL: Kein ADC! ");
    return;
  }

  if (rep.ronSamples > 0) {
    rep.avgRon /= rep.ronSamples;
    g_measuredMuxRonL = rep.avgRon;
  }

  Serial.printf("  /E Disable-Test: L1=%s | L2=%s\n",
                rep.enL1DisableOk ? "OK" : "FAIL",
                rep.enL2DisableOk ? "OK" : "FAIL");
  Serial.printf("  Cross-Bank-Iso : L1->L2=%.4fV (%s) | L2->L1=%.4fV (%s)\n",
                rep.crossL1ToL2U, rep.crossL1ToL2Ok ? "OK" : "FAIL",
                rep.crossL2ToL1U, rep.crossL2ToL1Ok ? "OK" : "FAIL");
  Serial.println("  Pin | Bank | U_on [V] | R_on [Ohm] | MaxFlip [V] | Adj [V] | Status");
  Serial.println("  ----+------+----------+------------+-------------+---------+-------");

  for (uint8_t p = 0; p < 32; p++) {
    const MuxChanResult& r = rep.ch[p];
    bool ok = r.passContinuity && r.passIsolation && r.passAdj;
    const char* bank = (p < 16) ? "L1" : "L2";
    uint8_t ch = (p < 16) ? p : (p - 16);
    Serial.printf("  %2u  | %s:%02u |  %5.3f   |  %8.1f  |   %6.4f    | %6.4f  | %s\n",
                  p + 1, bank, ch, r.uOn,
                  (r.rOn < 1e6f ? r.rOn : -1.0f),
                  r.maxFlipU, r.adjShortU,
                  ok ? "OK" : "FAIL");
  }

  Serial.printf("  Zusammenfassung: %d/32 OK | ContFail=%d | IsoFail=%d | AdjFail=%d | Avg R_ON(2xMUX)=%.1f Ohm\n",
                rep.passCount, rep.contFailCount, rep.isoFailCount, rep.adjFailCount,
                rep.ronSamples > 0 ? rep.avgRon : 0.0f);

  // Fehlerdiagnose-Hinweise
  if (rep.passCount == 0) {
    Serial.println("  DIAGNOSE: Alle 32 Kanaele 0V -> +3V0 Regler (U3 LP2950-3.0), D4 oder MUX-Versorgung pruefen!");
  } else if (rep.upperFailCount >= 8) {
    Serial.println("  DIAGNOSE: Kanaele 8..15/24..31 auffaellig! -> ADC_S3 (GPIO 1 / U5,U7 Pin 13) pruefen!");
    Serial.println("            (Laut V4-Schaltplan ist ADC_S3 an U5/U7 Pin 13 ggf. als NC markiert / Loetbruecke fehlt.)");
  }
  if (rep.ronSamples > 0) {
    Serial.printf("  PHYSIK-HINWEIS: Gemessener 2x CD74HC4067M R_ON = %.1f Ohm (Normalbereich ca. 100..200 Ohm bei 3.3V).\n",
                  rep.avgRon);
  }

  bool bankCtrlOk = rep.enL1DisableOk && rep.enL2DisableOk && rep.crossL1ToL2Ok && rep.crossL2ToL1Ok;
  if (rep.passCount == 32 && bankCtrlOk) {
    g_status[TID_MUX_L] = ST_PASS;
  } else if (rep.passCount > 0) {
    g_status[TID_MUX_L] = ST_WARN;
  } else {
    g_status[TID_MUX_L] = ST_FAIL;
  }

  char l1[17];
  snprintf(l1, sizeof(l1), "%d/32 Ron:%.0fO", rep.passCount, rep.ronSamples > 0 ? rep.avgRon : 0.0f);
  lcdPrint2("MUX-L 32Ch Test", l1);
  Serial.printf("  => Ergebnis: %s\n", statusStr(g_status[TID_MUX_L]));
}

static void test_MuxR_Idle() {
  Serial.println("\n=== [8] MUX-R RUHE-/ISOLATIONSTEST (OHNE KABEL, 32 KANAEL) ===");
  Serial.println("  Prueft, dass bei aktivem PWR_L[i] und ADC_R[i] ohne Kabel CH_A1 < 0.05V ist.");
  Serial.flush();
  lcdPrint2("MUX-R Idle Test", "Pruefe 32 Ch... ");

  static MuxRIdleReport rep;
  memset(&rep, 0, sizeof(rep));

  // --- MUX/ADC-Phase (KEIN Serial!) ---
  enterMuxMode();
  bool adcOk = adc.isConnected();
  if (adcOk) {
    for (uint8_t p = 0; p < 32; p++) {
      Kabel_disableAll();
      setMuxPwrL(p);
      setMuxAdcR(p);
      delay(2);
      float u = adc.readVolt(CH_A1);
      rep.chU[p] = u;
      if (fabsf(u) > rep.maxU) rep.maxU = fabsf(u);
      if (fabsf(u) >= 0.05f) rep.failCount++;
    }
  }
  exitMuxMode();
  // --- Ende MUX/ADC-Phase ---

  if (!adcOk) {
    Serial.println("  FEHLER: ADS1115 nicht erreichbar!");
    g_status[TID_MUX_R_IDLE] = ST_FAIL;
    lcdPrint2("MUX-R Idle Test", "FAIL: Kein ADC! ");
    return;
  }

  Serial.printf("  Max |U| auf CH_A1 (ANALOG_R): %.4f V | Auffaellige Kanaele (>=0.05V): %d/32\n",
                rep.maxU, rep.failCount);
  if (rep.failCount > 0) {
    Serial.print("  Betroffene Pins: ");
    for (uint8_t p = 0; p < 32; p++) {
      if (fabsf(rep.chU[p]) >= 0.05f) {
        Serial.printf("%u(%.3fV) ", p + 1, rep.chU[p]);
      }
    }
    Serial.println();
  }

  g_status[TID_MUX_R_IDLE] = (rep.failCount == 0) ? ST_PASS : ST_FAIL;
  char l1[17];
  snprintf(l1, sizeof(l1), "Max:%.3fV F:%d", rep.maxU, rep.failCount);
  lcdPrint2("MUX-R Idle Test", l1);
  Serial.printf("  => Ergebnis: %s\n", statusStr(g_status[TID_MUX_R_IDLE]));
}

static void test_MuxR_Loopback() {
  Serial.println("\n=== [9] MUX-R 1:1 DURCHGANGSTEST (KABEL / JUMPER L[i]->R[i]) ===");
  Serial.println("  Verbinde L-Pin mit gleichem R-Pin (einzelner Jumper oder 1:1-Kabel).");
  Serial.println("  [Ext-Taster / b] beendet den Scan und druckt die 32-Pin-Tabelle.");
  Serial.flush();

  bool seen[32] = {};
  float lastU[32] = {};
  float lastRon[32] = {};
  int verifiedCount = 0;
  uint32_t lastLcdMs = 0;

  while (true) {
    // Pruefen auf Beenden vor dem MUX-Durchlauf
    if (digitalRead(PIN_EXT_SW) == LOW) {
      delay(35);
      if (digitalRead(PIN_EXT_SW) == LOW) break;
    }
    if (g_serialActive && Serial.available() > 0) {
      char c = Serial.read();
      if (c == 'b' || c == 'B' || c == 'q' || c == 'Q') break;
    }

    int activeNow = 0;
    // --- MUX/ADC-Phase (KEIN Serial!) ---
    enterMuxMode();
    for (uint8_t p = 0; p < 32; p++) {
      Kabel_disableAll();
      setMuxPwrL(p);
      setMuxAdcR(p);
      delay(2);
      float u = adc.readVolt(CH_A1);
      lastU[p] = u;
      lastRon[p] = calcRon(u, R_KNOWN_R);
      if (u >= 1.80f && u <= 3.10f) {
        activeNow++;
        if (!seen[p]) {
          seen[p] = true;
          verifiedCount++;
        }
      }
    }
    exitMuxMode();
    // --- Ende MUX/ADC-Phase ---

    if ((millis() - lastLcdMs) >= 150) {
      lastLcdMs = millis();
      char l0[17], l1[17];
      snprintf(l0, sizeof(l0), "Akt:%2d/32 R1+R2 ", activeNow);
      snprintf(l1, sizeof(l1), "Verif:%2d/32 ExtX", verifiedCount);
      lcdPrint2(l0, l1);
    }

    if (verifiedCount == 32) {
      lcdPrint2("MUX-R 1:1 Kabel", "32/32 VERIF OK! ");
      delay(600);
      break;
    }

    delay(120);
  }

  waitButtonsReleased();

  Serial.println("  Pin | Bank | Seen | U_letzte [V] | R_on [Ohm]");
  Serial.println("  ----+------+------+--------------+-----------");
  for (uint8_t p = 0; p < 32; p++) {
    const char* bank = (p < 16) ? "R1" : "R2";
    uint8_t ch = (p < 16) ? p : (p - 16);
    Serial.printf("  %2u  | %s:%02u |  %s   |    %5.3f     |  %8.1f\n",
                  p + 1, bank, ch, seen[p] ? "OK" : "--",
                  lastU[p], (lastRon[p] < 1e6f ? lastRon[p] : -1.0f));
  }

  if (verifiedCount == 32) {
    g_status[TID_MUX_R_LOOP] = ST_PASS;
  } else if (verifiedCount > 0) {
    g_status[TID_MUX_R_LOOP] = ST_WARN;
  } else {
    g_status[TID_MUX_R_LOOP] = ST_SKIP;
  }
  Serial.printf("  Verifiziert: %d/32 => Ergebnis: %s\n", verifiedCount, statusStr(g_status[TID_MUX_R_LOOP]));
}

static void test_LiveOhmmeter() {
  Serial.println("\n=== [10] LIVE-OHMMETER & 4-KATEGORIEN-TEST ===");
  Serial.println("  Encoder drehen: Pfad umschalten (L1:0->R1:0 oder L1:0->L2:0)");
  Serial.println("  [Enc-Taster / e]: Messwert loggen | [Ext-Taster / b]: Beenden");
  Serial.printf("  Aktuelle R_ON-Kalibrierung (aus MUX-L): %.1f Ohm\n", g_measuredMuxRonL);
  Serial.flush();

  int mode = 0; // 0 = L1:0 -> R1:0 (CH_A1), 1 = L1:0 -> L2:0 (CH_A0)
  uint32_t lastUpdate = 0;
  float lastU = 0.0f, lastRraw = 0.0f, lastRcal = 0.0f;
  const char* lastCat = "Isolierend";

  while (true) {
    InputEvent ev = pollInput();
    if (ev.extClick) break;
    if (ev.delta != 0) {
      mode = (mode == 0) ? 1 : 0;
    }
    if (ev.encClick && g_serialActive) {
      Serial.printf("  [LOG] %s | U=%.4f V | R_raw=%.1f Ohm | R_cal=%.1f Ohm | %s\n",
                    mode == 0 ? "L1:0->R1:0" : "L1:0->L2:0",
                    lastU,
                    (lastRraw < 1e7f ? lastRraw : -1.0f),
                    (lastRcal < 1e7f ? lastRcal : -1.0f),
                    lastCat);
    }

    if ((millis() - lastUpdate) >= 200) {
      lastUpdate = millis();

      // --- MUX/ADC-Phase (KEIN Serial!) ---
      enterMuxMode();
      Kabel_disableAll();
      setMuxPwrL(0);
      float u = 0.0f;
      if (mode == 0) {
        setMuxAdcR(0);
        delay(3);
        u = adc.readVolt(CH_A1);
        lastRraw = Spannungsteiler(u, R_KNOWN_R, V_SUPPLY, 0.0f);
        lastRcal = Spannungsteiler(u, R_KNOWN_R, V_SUPPLY, g_measuredMuxRonL);
      } else {
        setMuxAdcL(16);
        delay(3);
        u = adc.readVolt(CH_A0);
        lastRraw = Spannungsteiler(u, R_KNOWN_L, V_SUPPLY, 0.0f);
        lastRcal = Spannungsteiler(u, R_KNOWN_L, V_SUPPLY, g_measuredMuxRonL);
      }
      lastU = u;
      lastCat = Klassifizierung(lastRcal);
      exitMuxMode();
      // --- Ende MUX/ADC-Phase ---

      // LED leuchtet bei "Leitend" (wie in werteausgabe.h)
      digitalWrite(PIN_LED_RED, (strcmp(lastCat, "Leitend") == 0) ? HIGH : LOW);

      char l0[17], l1[17];
      snprintf(l0, sizeof(l0), "%s U:%.2fV", mode == 0 ? "L->R" : "L->L", lastU);
      if (lastRcal >= 1e7f) {
        snprintf(l1, sizeof(l1), "R:>10M  %s", "Isol.");
      } else if (lastRcal >= 1000.0f) {
        snprintf(l1, sizeof(l1), "%.1fkO %-9.9s", lastRcal / 1000.0f, lastCat);
      } else {
        snprintf(l1, sizeof(l1), "%.0fO %-10.10s", lastRcal, lastCat);
      }
      lcdPrint2(l0, l1);
    }

    delay(15);
  }

  digitalWrite(PIN_LED_RED, LOW);
  waitButtonsReleased();
}

static void test_NormalPipeline() {
  Serial.println("\n=== [11] NORMAL-FIRMWARE SCAN-TEST (matrix_scanner) ===");
  int pins = 4;

  waitButtonsReleased();
  char l1[17];
  snprintf(l1, sizeof(l1), "Pins: %2d (2..32)", pins);
  lcdPrint2("Normal-Scan Test", l1);
  Serial.println("  Pin-Anzahl waehlen (Encoder / a,d), [Enc-Taster / e] = Start, [Ext / b] = Abbruch");

  while (true) {
    InputEvent ev = pollInput();
    if (ev.extClick) {
      g_status[TID_NORMAL_PIPE] = ST_SKIP;
      waitButtonsReleased();
      return;
    }
    if (ev.delta != 0) {
      pins += ev.delta;
      if (pins < 2) pins = 32;
      if (pins > 32) pins = 2;
      snprintf(l1, sizeof(l1), "Pins: %2d (2..32)", pins);
      lcdPrint2("Normal-Scan Test", l1);
    }
    if (ev.encClick) break;
    delay(15);
  }
  waitButtonsReleased();

  // Matrizen exakt wie in der normalen Firmware anlegen
  in_out.assign(pins, std::vector<float>(pins, 0.0f));
  in_in.clear();
  for (int i = pins - 1; i >= 1; --i) {
    in_in.push_back(std::vector<float>(i, 0.0f));
  }

  lcdPrint2("Normal-Scan Test", "Scanne Modus 3..");
  Serial.printf("  Starte matrix_scanner(%d, 3)...\n", pins);
  Serial.flush();

  uint32_t t0 = millis();
  // --- MUX/ADC-Phase (KEIN Serial!) ---
  enterMuxMode();
  matrix_scanner(static_cast<uint8_t>(pins), 3);
  exitMuxMode();
  // --- Ende MUX/ADC-Phase ---
  uint32_t dt = millis() - t0;

  bool hasBad = false;
  Serial.printf("  Laufzeit: %lu ms\n", static_cast<unsigned long>(dt));
  Serial.println("  --- in_out (End-to-End, Rohwert Ohm) ---");
  for (int r = 0; r < pins; r++) {
    Serial.printf("  L%2d:", r + 1);
    for (int c = 0; c < pins; c++) {
      float v = in_out[r][c];
      if (isnan(v) || v < 0.0f) hasBad = true;
      if (v >= 1e6f) Serial.print("     INF");
      else Serial.printf(" %7.1f", v);
    }
    Serial.println();
  }

  Serial.println("  --- in_in (Stecker L, Rohwert Ohm) ---");
  for (int r = 0; r < pins - 1; r++) {
    Serial.printf("  L%2d:", r + 1);
    int cols = pins - 1 - r;
    for (int c = 0; c < cols; c++) {
      float v = in_in[r][c];
      if (isnan(v) || v < 0.0f) hasBad = true;
      if (v >= 1e6f) Serial.printf(" [%d:%s]", r + 2 + c, "INF");
      else Serial.printf(" [%d:%.1f]", r + 2 + c, v);
    }
    Serial.println();
  }

  if (g_sdOk) {
    char fn[16] = "";
    bool saved = parameterspeichern(pins, 3, in_out, in_in, fn, sizeof(fn));
    Serial.printf("  SD-Speichertest parameterspeichern(): %s (%s)\n",
                  saved ? "OK" : "FAIL", saved ? fn : "-");
  }

  g_status[TID_NORMAL_PIPE] = hasBad ? ST_FAIL : ST_PASS;
  snprintf(l1, sizeof(l1), "%s (%lums)", statusStr(g_status[TID_NORMAL_PIPE]), static_cast<unsigned long>(dt));
  lcdPrint2("Normal-Scan Test", l1);
  Serial.printf("  => Ergebnis: %s\n", statusStr(g_status[TID_NORMAL_PIPE]));
  waitForAckSerialOrBtn("Normal-Scan fert.", l1, 10000);
}

static void saveSummaryToSD() {
  if (!g_sdOk) return;
  const char* path = "/hwrep.txt";
  if (SD.exists(path)) {
    SD.remove(path);
  }
  File f = SD.open(path, FILE_WRITE);
  if (!f) {
    Serial.println("  WARNUNG: Konnte /hwrep.txt nicht schreiben.");
    return;
  }
  f.println("Kabeltester V4 - Hardware-Test Bericht");
  f.println("======================================");
  for (uint8_t i = 0; i < TID_COUNT; i++) {
    char line[48];
    snprintf(line, sizeof(line), "%-12s : %s\n", kTestNames[i], statusStr(g_status[i]));
    f.print(line);
  }
  if (g_measuredMuxRonL > 0.0f) {
    char line[64];
    snprintf(line, sizeof(line), "Avg R_ON (2x CD74HC4067M L): %.1f Ohm\n", g_measuredMuxRonL);
    f.print(line);
  }
  f.flush();
  f.close();
  Serial.println("  Bericht gespeichert auf SD-Karte: /hwrep.txt");
}

static void printSummary(bool interactive) {
  Serial.println("\n================ STATUS-UEBERSICHT ================");
  int pass = 0, warn = 0, fail = 0;
  for (uint8_t i = 0; i < TID_COUNT; i++) {
    Serial.printf("  %-12s : %s\n", kTestNames[i], statusStr(g_status[i]));
    if (g_status[i] == ST_PASS) pass++;
    else if (g_status[i] == ST_WARN) warn++;
    else if (g_status[i] == ST_FAIL) fail++;
  }
  Serial.println("---------------------------------------------------");
  Serial.printf("  PASS=%d | WARN=%d | FAIL=%d | R_ON(L)=%.1f Ohm\n",
                pass, warn, fail, g_measuredMuxRonL);
  Serial.println("===================================================\n");

  char l0[17], l1[17];
  snprintf(l0, sizeof(l0), "P:%d W:%d F:%d", pass, warn, fail);
  snprintf(l1, sizeof(l1), "Ron:%.0fO Enc=Exit", g_measuredMuxRonL);
  lcdPrint2(l0, l1);

  if (interactive) {
    // Im interaktiven Modus mit Encoder durch die Einzelergebnisse blaettern
    int idx = 0;
    waitButtonsReleased();
    while (true) {
      char r0[17], r1[17];
      snprintf(r0, sizeof(r0), "Status %2d/%2d", idx + 1, TID_COUNT);
      snprintf(r1, sizeof(r1), "%-10.10s %s", kTestNames[idx], statusStr(g_status[idx]));
      lcdPrint2(r0, r1);

      InputEvent ev = pollInput();
      if (ev.encClick || ev.extClick) break;
      if (ev.delta != 0) {
        idx = (idx + ev.delta) % TID_COUNT;
        if (idx < 0) idx += TID_COUNT;
      }
      delay(20);
    }
    waitButtonsReleased();
  }
}

static void printMenuSerial() {
  Serial.println("\n--- HARDWARE-TEST MENUE ---");
  for (uint8_t i = 0; i < MENU_COUNT; i++) {
    Serial.printf("  %c %-18s\n", (i == g_menuIndex) ? '>' : ' ', kMenuLabels[i]);
  }
  Serial.println("Steuerung: Encoder drehen / [a][d] | Auswaehlen: Enc-Taster / [e]");
  Serial.println("Schnellwahl Serial: 1..9, 0=Test10, n=Test11, s=Status");
}

// ============================================================================
// Oeffentliche API
// ============================================================================

void hwtest_init() {
  for (uint8_t i = 0; i < TID_COUNT; i++) {
    g_status[i] = ST_NOT_RUN;
  }

  // Alle MUX Enable-Pins sofort sicher deaktivieren (HIGH), ohne UART0 zu stoeren
  flushMuxSelectPinsSafe();

  // UI-Pins (GPIO 34..39 sind input-only ohne interne Pull-Ups!)
  pinMode(PIN_ENC_SW, INPUT);
  pinMode(PIN_EXT_SW, INPUT);
  pinMode(PIN_LED_RED, OUTPUT);
  digitalWrite(PIN_LED_RED, LOW);

  // Encoder GENAU EINMAL anlegen
  if (g_enc == nullptr) {
    g_enc = new Encoder(PIN_ENC_CLK, PIN_ENC_DT);
  }
  resetInputTracking();

  // I2C starten (100 kHz fuer PCF8574 LCD + ADS1115)
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  Wire.setClock(100000);

  Serial.println("\n===================================================");
  Serial.println("  KABELTESTER V4 - HARDWARE-TEST-SUITE");
  Serial.println("===================================================");
}

void hwtest_runAutoSuite() {
  Serial.println("\nStarte automatischen Selbsttest (ohne Kabel)...\n");

  test_I2C();
  test_LCD(false);
  test_LED(false);
  test_InputPullups();
  test_SD();
  test_ADC();
  test_MuxL();
  test_MuxR_Idle();

  saveSummaryToSD();
  printSummary(false);

  delay(800);
  g_menuDirty = true;
  printMenuSerial();
}

void hwtest_menuLoop() {
  if (g_menuDirty) {
    g_menuDirty = false;
    int nextIdx = (g_menuIndex + 1) % MENU_COUNT;
    char l0[17], l1[17];
    snprintf(l0, sizeof(l0), ">%-15.15s", kMenuLabels[g_menuIndex]);
    snprintf(l1, sizeof(l1), " %-15.15s", kMenuLabels[nextIdx]);
    lcdPrint2(l0, l1);
  }

  InputEvent ev = pollInput();
  if (ev.delta != 0) {
    g_menuIndex = (g_menuIndex + ev.delta) % MENU_COUNT;
    if (g_menuIndex < 0) g_menuIndex += MENU_COUNT;
    g_menuDirty = true;
    Serial.printf("Menue: %s\n", kMenuLabels[g_menuIndex]);
  }

  int launchIdx = -1;
  if (ev.encClick) {
    launchIdx = g_menuIndex;
  } else if (ev.serialChar >= '1' && ev.serialChar <= '9') {
    launchIdx = ev.serialChar - '1';
  } else if (ev.serialChar == '0') {
    launchIdx = 9;
  } else if (ev.serialChar == 'n' || ev.serialChar == 'N') {
    launchIdx = 10;
  } else if (ev.serialChar == 's' || ev.serialChar == 'S') {
    launchIdx = 11;
  } else if (ev.serialChar == 'm' || ev.serialChar == 'M' || ev.serialChar == '?') {
    printMenuSerial();
  }

  if (launchIdx >= 0 && launchIdx < MENU_COUNT) {
    g_menuIndex = launchIdx;
    waitButtonsReleased();

    switch (launchIdx) {
      case 0:  hwtest_runAutoSuite(); break;
      case 1:  test_I2C(); break;
      case 2:  test_LCD(true); break;
      case 3:  test_LED(true); break;
      case 4:  test_InputsInteractive(); break;
      case 5:  test_SD(); break;
      case 6:  test_ADC(); break;
      case 7:  test_MuxL(); break;
      case 8:  test_MuxR_Loopback(); break;
      case 9:  test_LiveOhmmeter(); break;
      case 10: test_NormalPipeline(); break;
      case 11: printSummary(true); break;
    }

    saveSummaryToSD();
    g_menuDirty = true;
    printMenuSerial();
  }

  delay(10);
}
