#include "ui.h"
#include "messung.h"
#include <math.h>
#include <stdio.h>

/* Pole werden dem Bediener 1-basiert angezeigt (die Stecker sind 1..32
 * beschriftet), intern bleibt alles 0-basiert wie im Rest der Firmware. */

enum MenuPunkt : uint8_t {
    M_MESSEN, M_ERGEBNIS, M_POLE, M_KALIB, M_SOLL, M_ANZAHL
};
static const char* const MENU[M_ANZAHL] = {
    "Messen", "Ergebnisse", "Polzahl", "Kalibrieren", "Soll laden"
};

static const uint32_t MELDUNG_MS = 1500;

/* ---------------------------------------------------------------- */
/* Formatierung                                                      */
/* ---------------------------------------------------------------- */

void ui_ohm(char* out, uint8_t n, float r_ohm, bool gueltig)
{
    if (!gueltig || isnan(r_ohm))  { snprintf(out, n, "---");   return; }
    if (isinf(r_ohm))              { snprintf(out, n, "offen"); return; }
    if (r_ohm <   10.0f)           { snprintf(out, n, "%.1fR", r_ohm); return; }
    if (r_ohm < 1000.0f)           { snprintf(out, n, "%.0fR", r_ohm); return; }
    if (r_ohm < 10000.0f)          { snprintf(out, n, "%.1fk", r_ohm / 1000.0f); return; }
    if (r_ohm < 1000000.0f)        { snprintf(out, n, "%.0fk", r_ohm / 1000.0f); return; }
    snprintf(out, n, "%.1fM", r_ohm / 1000000.0f);
}

/* ponytail: Kurzform ueber den ersten Buchstaben von klassifizierung()
 * statt eigener Schwellwerte. Doppelte Grenzen sind genau der Fehler, der
 * in abspeichern.h steckt - es gibt nur eine Quelle, messung.h. */
static const char* klasse_kurz(const char* lang)
{
    if (!lang) return "?";
    switch (lang[0]) {
        case 'L': return "Leit";   /* Leitend     0..1 Ohm    */
        case 'S': return "Schl";   /* Schluss     1..1k       */
        case 'H': return "Hoch";   /* Hochohmig   1k..100k    */
        case 'I': return "Isol";   /* Isolierend  >100k       */
        default:  return "?";
    }
}

static bool ist_leitend(const Messwert& m)
{
    return m.gueltig && m.klasse && m.klasse[0] == 'L';
}

/* true, wenn zwischen zwei Polen derselben Seite Strom fliesst */
static bool ist_bruecke(const Messwert& m)
{
    if (!m.gueltig || !m.klasse) return false;
    return m.klasse[0] == 'L' || m.klasse[0] == 'S';
}

/* "L-R   0.4R Leit" bzw. "      220R Schl" */
static void zeile_messwert(char* out, uint8_t n, const Messwert& m, const char* praefix)
{
    char r[8];
    ui_ohm(r, sizeof r, m.r_ohm, m.gueltig);
    snprintf(out, n, "%-4s%5s %s", praefix, r, klasse_kurz(m.klasse));
}

/* ---------------------------------------------------------------- */

void Ui::ini(MessFn mess, KalibFn kalib, bool hardware_ok)
{
    _mess  = mess;
    _kalib = kalib;
    _hw_ok = hardware_ok;
    _z     = Z_MENU;
    render();
}

bool Ui::dirty()
{
    const bool d = _dirty;
    _dirty = false;
    return d;
}

void Ui::meldung(const char* z0, const char* z1, uint32_t now_ms)
{
    _z = Z_MELDUNG;
    _meldung_bis = now_ms + MELDUNG_MS;
    snprintf(_z0, sizeof _z0, "%s", z0);
    snprintf(_z1, sizeof _z1, "%s", z1);
    /* render() laesst den Text bei Z_MELDUNG stehen, rechnet aber die LEDs
     * neu. Ohne das bliebe nach einem Abbruch die gelbe "Messung laeuft"
     * an, waehrend auf dem Display "abgebrochen" steht. */
    render();
}

void Ui::tick(uint32_t now_ms)
{
    _now = now_ms;

    if (_z == Z_MELDUNG) {
        /* vorzeichenbehaftete Differenz: ueberlebt den millis()-Ueberlauf */
        if ((int32_t)(now_ms - _meldung_bis) >= 0) { _z = Z_MENU; render(); }
        return;
    }
    if (_z == Z_SCAN) scan_schritt();
}

/* ---------------------------------------------------------------- */
/* Eingaben                                                          */
/* ---------------------------------------------------------------- */

void Ui::ereignis(UiEreignis ev)
{
    /* Meldung laesst sich mit jedem Tastendruck wegklicken */
    if (_z == Z_MELDUNG) { _z = Z_MENU; render(); return; }

    /* Externer Taster ist der Hauptschalter: starten bzw. abbrechen. */
    if (ev == EV_EXT) {
        if (_z == Z_SCAN) meldung("Messung", "abgebrochen", _now);
        else              scan_start();
        return;
    }

    switch (_z) {
    case Z_MENU:
        if (ev == EV_DREH_PLUS)       _sel = (uint8_t)((_sel + 1) % M_ANZAHL);
        else if (ev == EV_DREH_MINUS) _sel = (uint8_t)((_sel + M_ANZAHL - 1) % M_ANZAHL);
        else                          { menu_klick(); return; }
        break;

    case Z_WERT: {
        uint8_t&      wert = (_wert_ziel == 0) ? _pole : _r_kal;
        const uint8_t max  = (_wert_ziel == 0) ? 32    : 100;
        if (ev == EV_DREH_PLUS)       { if (wert < max) wert++; }
        else if (ev == EV_DREH_MINUS) { if (wert > 1)   wert--; }
        else {
            if (_wert_ziel == 0) { _z = Z_MENU; }
            else if (!_kalib)      { meldung("Kalibrierung", "nicht moeglich", _now); return; }
            else if (_kalib(0, (float)_r_kal)) { meldung("Kalibriert", "an Pol 1", _now); return; }
            else                   { meldung("Kalib. Fehler", "kein 4-Leiter", _now); return; }
        }
        break;
    }

    case Z_SCAN:
        if (ev == EV_KLICK) { meldung("Messung", "abgebrochen", _now); return; }
        break;

    case Z_ANZEIGE: {
        const uint16_t anzahl = (uint16_t)_pole_mess + _n_br;
        if (ev == EV_KLICK)           _z = Z_MENU;
        else if (ev == EV_DREH_PLUS)  _blatt = (uint8_t)((_blatt + 1) % anzahl);
        else                          _blatt = (uint8_t)((_blatt + anzahl - 1) % anzahl);
        break;
    }

    default:
        break;
    }
    render();
}

void Ui::menu_klick()
{
    switch (_sel) {
    case M_MESSEN:
        scan_start();
        return;

    case M_ERGEBNIS:
        if (!_fertig) { meldung("Keine Messung", "erst messen", _now); return; }
        _z = Z_ANZEIGE;
        _blatt = 0;
        break;

    case M_POLE:
        _wert_ziel = 0;
        _z = Z_WERT;
        break;

    case M_KALIB:
        _wert_ziel = 1;
        _z = Z_WERT;
        break;

    /* ponytail: READ/ADD bleiben leer, solange das Textformat der
     * Soll-Konfiguration nicht festgelegt ist (siehe SUMMARY.md, Punkt 6).
     * Dann hier config_parser aufrufen und in Z_ANZEIGE Soll/Ist
     * vergleichen statt nur zu klassifizieren. */
    case M_SOLL:
        meldung("Soll laden", "noch offen", _now);
        return;

    default:
        break;
    }
    render();
}

/* ---------------------------------------------------------------- */
/* Messlauf                                                          */
/* ---------------------------------------------------------------- */

void Ui::scan_start()
{
    if (!_hw_ok || !_mess) { meldung("Messtechnik", "antwortet nicht", _now); return; }

    _phase = 0; _i = 0; _j = 1;
    _n_br = 0; _auff = 0; _fertig = false;
    _pole_mess = _pole;            /* Befunde gehoeren zu dieser Polzahl */
    for (uint8_t p = 0; p < 32; p++) _dg[p] = Messwert{};
    _letzte = Messwert{};
    _z = Z_SCAN;
    render();
}

void Ui::br_phase(uint8_t phase)
{
    _phase = phase;
    _i = 0; _j = 1;
    if (phase <= 2 && _pole < 2) _phase = 3;   /* keine Polpaare vorhanden */
}

void Ui::scan_schritt()
{
    switch (_phase) {
    case 0:                                     /* Durchgang Pol n links <-> rechts */
        _letzte  = _mess(LINKS, _i, RECHTS, _i);
        _dg[_i]  = _letzte;
        if (!ist_leitend(_letzte)) _auff++;
        if (++_i >= _pole) br_phase(1);
        break;

    /* Bruecken innerhalb einer Seite. Einseitig gemessen, rund 16x
     * groebere Aufloesung - reicht, Bruecken muessen nur erkannt werden.
     * ponytail: nur Paare innerhalb einer Seite. Kreuzbruecken mit
     * ungleichem Kanalindex (L3 gegen R7) waeren weitere ~1000 Messungen
     * und bisher von niemandem gefordert. */
    case 1:
    case 2: {
        const Seite s = (_phase == 1) ? LINKS : RECHTS;
        _letzte = _mess(s, _i, s, _j);
        if (ist_bruecke(_letzte)) {
            if (_n_br < UI_MAX_BRUECKEN)
                _br[_n_br++] = { (uint8_t)s, _i, _j, _letzte.r_ohm };
            _auff++;
        }
        if (++_j >= _pole) {
            if ((uint8_t)(_i + 2) >= _pole) br_phase((uint8_t)(_phase + 1));
            else { _i++; _j = (uint8_t)(_i + 1); }
        }
        break;
    }

    default:
        scan_ende();
        return;
    }
    render();
}

void Ui::scan_ende()
{
    _fertig = true;
    _blatt  = 0;
    _z      = Z_ANZEIGE;
    render();
}

/* ---------------------------------------------------------------- */
/* Darstellung 16x2                                                  */
/* ---------------------------------------------------------------- */

void Ui::render()
{
    const unsigned f = (_auff > 99) ? 99 : _auff;   /* mehr passt nicht in die Zeile */

    switch (_z) {
    case Z_MENU:
        if (_sel == M_POLE)
            snprintf(_z0, sizeof _z0, ">%s: %u", MENU[M_POLE], _pole);
        else
            snprintf(_z0, sizeof _z0, ">%s", MENU[_sel]);
        snprintf(_z1, sizeof _z1, " %s", MENU[(_sel + 1) % M_ANZAHL]);
        break;

    case Z_WERT:
        if (_wert_ziel == 0) snprintf(_z0, sizeof _z0, "%-12s%3u", "Polzahl", _pole);
        else                 snprintf(_z0, sizeof _z0, "%-8s%4u Ohm", "Referenz", _r_kal);
        snprintf(_z1, sizeof _z1, "Drehen, Klick=OK");
        break;

    case Z_SCAN:
        if (_phase == 0)
            snprintf(_z0, sizeof _z0, "Durchg %02u/%02u F%u", _i + 1, _pole, f);
        else
            snprintf(_z0, sizeof _z0, "Br%c %02u-%02u F%u",
                     _phase == 1 ? 'L' : 'R', _i + 1, _j + 1, f);
        /* Vor der ersten fertigen Messung gibt es keinen Wert zu zeigen -
         * dann Zeile 2 leer lassen statt "--- ?" aufzublitzen. */
        if (!_letzte.klasse) _z1[0] = '\0';
        else zeile_messwert(_z1, sizeof _z1, _letzte, _phase == 0 ? "L-R" : "");
        break;

    case Z_ANZEIGE:
        if (_blatt < _pole_mess) {
            snprintf(_z0, sizeof _z0, "Pol%02u/%02u F%u", _blatt + 1, _pole_mess, f);
            zeile_messwert(_z1, sizeof _z1, _dg[_blatt], "L-R");
        } else {
            const UiBruecke& b = _br[_blatt - _pole_mess];
            Messwert m = {};
            m.r_ohm = b.r_ohm; m.gueltig = true; m.klasse = klassifizierung(b.r_ohm);
            snprintf(_z0, sizeof _z0, "Br%c %02u-%02u F%u",
                     b.seite == LINKS ? 'L' : 'R', b.a + 1, b.b + 1, f);
            zeile_messwert(_z1, sizeof _z1, m, "");
        }
        break;

    case Z_MELDUNG:
        break;                                   /* Text steht schon in _z0/_z1 */
    }

    _leds = 0;
    if      (!_hw_ok)      _leds = LED_ROT;      /* ADC oder Expander stumm */
    else if (_z == Z_SCAN) _leds = LED_GELB;
    else if (_fertig)      _leds = _auff ? LED_ROT : LED_GRUEN;

    _dirty = true;
}
