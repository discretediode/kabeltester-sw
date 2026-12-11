#include <Arduino.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include "board_pins.h"
#include "kabeltesten.h"
#include "ui.h"

/* Hardwareseite der Bedienoberflaeche. Die Logik steckt in ui.cpp und ist
 * absichtlich Arduino-frei, damit sie ohne Board testbar bleibt
 * (test/uitest.cpp). Hier nur: LCD, Encoder, Taster, LEDs.
 */

static LiquidCrystal_I2C lcd(0x27, UI_COLS, UI_ROWS);   /* Adresse aus LOETPLAN.md */
static Ui ui;

/* --- Drehencoder -------------------------------------------------
 * GPIO 36/39 sind nur Eingang und haben keine internen Pullups,
 * extern sitzen R6/R7 (10k). Quadraturdekodierung per Tabelle im ISR:
 * zaehlt beide Flanken beider Spuren und ist damit prellfest, ohne
 * Entprellzeit raten zu muessen.
 */
static const int8_t ENC_TAB[16] = { 0,-1, 1, 0, 1, 0, 0,-1,-1, 0, 0, 1, 0, 1,-1, 0 };

/* ponytail: 4 Flanken pro Raste ist der Normalfall bei mechanischen
 * Encodern. Steht der Wert falsch, springt das Menue um zwei Punkte oder
 * reagiert nur auf jede zweite Raste - dann hier auf 2 oder 1 ziehen. */
static const int8_t ENC_FLANKEN_PRO_RASTE = 4;

static volatile int16_t enc_zaehler = 0;
static volatile uint8_t enc_vorher  = 0;

static void IRAM_ATTR enc_isr()
{
    const uint8_t s = (uint8_t)((digitalRead(PIN_ENC_A) << 1) | digitalRead(PIN_ENC_B));
    enc_zaehler += ENC_TAB[(enc_vorher << 2) | s];
    enc_vorher   = s;
}

/* --- Taster ------------------------------------------------------
 * Externe Pullups R5/R8, gedrueckt = LOW. 25 ms Sperrzeit nach jeder
 * erkannten Flanke, das deckt uebliches Kontaktprellen ab.
 */
struct Taste {
    uint8_t  pin;
    bool     vorher;
    uint32_t sperre;

    bool flanke(uint32_t now)
    {
        const bool jetzt = (digitalRead(pin) == LOW);
        if (jetzt == vorher || (int32_t)(now - sperre) < 0) return false;
        vorher = jetzt;
        sperre = now + 25;
        return jetzt;                     /* nur das Druecken meldet */
    }
};
static Taste t_enc { PIN_ENC_SW, false, 0 };
static Taste t_ext { PIN_EXT_SW, false, 0 };

/* --- Serielle Ausgabe der Befunde --------------------------------
 * Bis storage_driver die SD-Ausgabe uebernimmt, geht das Protokoll auf
 * die Konsole. storage_driver liest dieselben Daten ueber die Getter
 * von Ui, es muss hier nichts umgebaut werden.
 */
static void befunde_ausgeben()
{
    Serial.printf("\n--- Messprotokoll, %u Pole, %u auffaellig ---\n",
                  ui.pole_gemessen(), ui.auffaellig());
    for (uint8_t p = 0; p < ui.pole_gemessen(); p++) {
        const Messwert& m = ui.durchgang(p);
        Serial.printf("Pol %2u  %10.2f Ohm  %-11s %s%s\n", p + 1, m.r_ohm,
                      m.klasse ? m.klasse : "-",
                      m.kelvin ? "(4-Leiter)" : "(einseitig)",
                      m.gueltig ? "" : "  [FEHLER]");
    }
    for (uint8_t i = 0; i < ui.bruecken(); i++) {
        const UiBruecke& b = ui.bruecke(i);
        Serial.printf("Bruecke %c  Pol %2u - %2u  %10.2f Ohm\n",
                      b.seite == LINKS ? 'L' : 'R', b.a + 1, b.b + 1, b.r_ohm);
    }
}

/* ---------------------------------------------------------------- */

void setup()
{
    Serial.begin(115200);

    pinMode(PIN_ENC_A, INPUT);
    pinMode(PIN_ENC_B, INPUT);
    pinMode(PIN_ENC_SW, INPUT);
    pinMode(PIN_EXT_SW, INPUT);
    enc_vorher = (uint8_t)((digitalRead(PIN_ENC_A) << 1) | digitalRead(PIN_ENC_B));
    attachInterrupt(digitalPinToInterrupt(PIN_ENC_A), enc_isr, CHANGE);
    attachInterrupt(digitalPinToInterrupt(PIN_ENC_B), enc_isr, CHANGE);

    /* kabel_ini() macht Wire.begin() und setzt den Takt auf 400 kHz;
     * das LCD haengt am selben Bus, also danach initialisieren. */
    const bool hw_ok = kabel_ini();

    lcd.init();
    lcd.backlight();
    ui.ini(messe, kalibriere, hw_ok);

    if (!hw_ok) Serial.println("FEHLER: ADS1115 oder Portexpander antwortet nicht");
}

void loop()
{
    const uint32_t now = millis();

    /* tick() zuerst: es stempelt die Uhr, die ereignis() fuer die
     * Anzeigedauer von Meldungen braucht. */
    const UiZustand vorher = ui.zustand();
    ui.tick(now);
    /* Z_SCAN -> Z_ANZEIGE ist genau der Uebergang "Messlauf fertig".
     * Ein Abbruch landet in Z_MELDUNG und gibt deshalb nichts aus. */
    if (vorher == Z_SCAN && ui.zustand() == Z_ANZEIGE) befunde_ausgeben();

    /* Encoderrasten einsammeln. Der ISR zaehlt Flanken, nicht Rasten.
     * Abziehen statt zuweisen, sonst gehen Flanken verloren, die zwischen
     * Lesen und Zuruecksetzen hereinkommen. */
    noInterrupts();
    const int16_t roh = enc_zaehler;
    const int16_t rasten = (int16_t)(roh / ENC_FLANKEN_PRO_RASTE);
    enc_zaehler -= (int16_t)(rasten * ENC_FLANKEN_PRO_RASTE);
    interrupts();
    for (int16_t n = rasten; n > 0; n--) ui.ereignis(EV_DREH_PLUS);
    for (int16_t n = rasten; n < 0; n++) ui.ereignis(EV_DREH_MINUS);

    if (t_enc.flanke(now)) ui.ereignis(EV_KLICK);
    if (t_ext.flanke(now)) ui.ereignis(EV_EXT);

    /* Nur bei Aenderung schreiben: 32 Zeichen ueber I2C kosten ein paar
     * Millisekunden, das wuerde den Messlauf merklich bremsen. */
    if (ui.dirty()) {
        lcd.setCursor(0, 0); lcd.printf("%-*s", (int)UI_COLS, ui.zeile(0));
        lcd.setCursor(0, 1); lcd.printf("%-*s", (int)UI_COLS, ui.zeile(1));
        leds_setzen(ui.leds());
    }
}
