#pragma once
#include <stdint.h>
#include "kabeltesten.h"

/* Bedienoberflaeche Kabeltester: HD44780 16x2 an I2C 0x27, Drehencoder
 * mit Taster, externer Taster, drei LEDs am PCF8575 (siehe LOETPLAN.md).
 *
 * Diese Datei ist absichtlich Arduino-frei - genau wie messung.h. Die
 * Messfunktion kommt per Funktionszeiger herein, Zeit per Parameter.
 * Dadurch laeuft die komplette Menue- und Zustandslogik auf dem Host
 * durchtesten (test/uitest.cpp), ohne Board, ohne Display.
 *
 * Hardwareseite (LCD, Encoder-ISR, LEDs) steckt in src/main.cpp.
 */

constexpr uint8_t UI_COLS = 16;
constexpr uint8_t UI_ROWS = 2;

enum UiEreignis : uint8_t {
    EV_DREH_PLUS,   /* Encoder eine Raste im Uhrzeigersinn */
    EV_DREH_MINUS,
    EV_KLICK,       /* Encodertaster  */
    EV_EXT          /* externer Taster: Messung starten / abbrechen */
};

/* Bitmaske fuer leds(). Verdrahtung ist aktiv LOW, das dreht main.cpp. */
enum UiLed : uint8_t { LED_ROT = 1, LED_GELB = 2, LED_GRUEN = 4 };

enum UiZustand : uint8_t {
    Z_MENU,      /* WAIT: Hauptmenue                       */
    Z_WERT,      /* Zahl einstellen (Polzahl, Kalibrierwert) */
    Z_SCAN,      /* SCAN: Messlauf laeuft                  */
    Z_ANZEIGE,   /* DISPLAY: Befunde durchblaettern        */
    Z_MELDUNG    /* kurze Rueckmeldung, laeuft selbst ab   */
};

/* ponytail: maximal 64 Bruecken werden gemerkt. Wer mehr als 64
 * ungewollte Bruecken hat, braucht keine vollstaendige Liste mehr,
 * sondern ein neues Kabel. Fuer das Protokoll liest storage_driver
 * die Befunde ueber die Getter unten ab. */
constexpr uint8_t UI_MAX_BRUECKEN = 64;

struct UiBruecke {
    uint8_t seite;      /* LINKS / RECHTS            */
    uint8_t a, b;       /* die beiden Pole, a < b    */
    float   r_ohm;
};

class Ui {
public:
    using MessFn  = Messwert (*)(Seite, uint8_t, Seite, uint8_t);
    using KalibFn = bool (*)(uint8_t pol, float r_referenz);

    /* hardware_ok = Rueckgabe von kabel_ini(). Bei false bleibt das
     * Geraet im Fehlerbild stehen, statt Fantasiewerte anzuzeigen. */
    void ini(MessFn mess, KalibFn kalib, bool hardware_ok);

    void ereignis(UiEreignis ev);
    void tick(uint32_t now_ms);           /* ein Messschritt pro Aufruf */

    const char* zeile(uint8_t r) const { return r ? _z1 : _z0; }
    uint8_t     leds() const { return _leds; }
    bool        dirty();                  /* true = LCD neu schreiben, loescht Flag */

    /* Fuer storage_driver / report_generator und die Tests */
    UiZustand        zustand()  const { return _z; }
    uint8_t          pole()     const { return _pole; }
    /* Polzahl des letzten Messlaufs. Weicht von pole() ab, wenn danach
     * die Einstellung geaendert wurde - die Befunde gehoeren zur alten. */
    uint8_t          pole_gemessen() const { return _pole_mess; }
    uint16_t         auffaellig() const { return _auff; }
    const Messwert&  durchgang(uint8_t pol) const { return _dg[pol]; }
    uint8_t          bruecken() const { return _n_br; }
    const UiBruecke& bruecke(uint8_t i) const { return _br[i]; }

private:
    void render();
    void meldung(const char* z0, const char* z1, uint32_t now_ms);
    void scan_start();
    void scan_schritt();
    void br_phase(uint8_t phase);
    void scan_ende();
    void menu_klick();

    MessFn    _mess  = nullptr;
    KalibFn   _kalib = nullptr;
    bool      _hw_ok = false;

    UiZustand _z     = Z_MENU;
    uint8_t   _sel   = 0;          /* Menueposition          */
    uint8_t   _pole  = 32;         /* zu pruefende Polzahl   */
    uint8_t   _pole_mess = 0;      /* Polzahl des letzten Messlaufs */
    uint8_t   _r_kal = 10;         /* Kalibrierwiderstand in Ohm */

    uint8_t   _wert_ziel = 0;      /* 0 = Polzahl, 1 = Kalibrierwiderstand */
    uint8_t   _blatt = 0;          /* Position im Befundblaetterer */

    uint8_t   _phase = 0, _i = 0, _j = 1;
    Messwert  _letzte = {};
    bool      _fertig = false;     /* es liegen Ergebnisse vor */

    Messwert  _dg[32] = {};
    UiBruecke _br[UI_MAX_BRUECKEN] = {};
    uint8_t   _n_br = 0;
    uint16_t  _auff = 0;           /* auffaellige Befunde */

    uint32_t  _now = 0;            /* von tick() gestempelt */
    uint32_t  _meldung_bis = 0;
    uint8_t   _leds  = 0;
    bool      _dirty = true;
    char      _z0[UI_COLS + 1] = {};
    char      _z1[UI_COLS + 1] = {};
};

/* Widerstand in maximal 5 Zeichen: "0.4R", "220R", "1.2k", "120k", "offen" */
void ui_ohm(char* out, uint8_t n, float r_ohm, bool gueltig);
