/* Selbsttest der Bedienlogik, laeuft auf dem Host - kein Board, kein Display.
 *
 *   c++ -std=c++17 -I include test/uitest.cpp src/ui.cpp src/messung.cpp -o /tmp/ui && /tmp/ui
 *
 * Die Messfunktion ist gefaked, damit Menuefuehrung, Messablauf,
 * Bruecken-Erkennung und die 16x2-Darstellung pruefbar sind, ohne dass
 * jemand ein Kabel einsteckt.
 */
#include "ui.h"
#include "messung.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* --- Fake-Messtechnik ------------------------------------------- */
static float   g_r_durchgang = 0.4f;    /* Widerstand Pol n links<->rechts */
static uint8_t g_offener_pol = 255;     /* dieser Pol ist unterbrochen     */
static int     g_br_a = -1, g_br_b = -1, g_br_seite = -1;  /* eine Bruecke */
static int     g_messungen = 0;

static Messwert fake_messe(Seite sp, uint8_t p_sp, Seite ms, uint8_t p_ms)
{
    g_messungen++;
    Messwert m = {};
    m.gueltig = true;
    m.kelvin  = (sp != ms) && (p_sp % 16 == p_ms % 16);

    if (sp != ms)
        m.r_ohm = (p_sp == g_offener_pol) ? INFINITY : g_r_durchgang;
    else if ((int)sp == g_br_seite && p_sp == g_br_a && p_ms == g_br_b)
        m.r_ohm = 220.0f;               /* gewollte/ungewollte Bruecke */
    else
        m.r_ohm = INFINITY;             /* saubere Isolation */

    m.klasse = klassifizierung(m.r_ohm);
    return m;
}

static bool g_kalib_erfolg = true;
static float g_kalib_wert = 0.0f;
static bool fake_kalib(uint8_t, float r) { g_kalib_wert = r; return g_kalib_erfolg; }

/* --- Hilfen ------------------------------------------------------ */
static uint32_t g_t = 0;

/* Laesst den Messlauf durchlaufen. Begrenzt, damit ein Logikfehler
 * im Scan hier haengt und nicht erst auf dem Board. */
static void scan_fertig(Ui& ui)
{
    for (int n = 0; n < 5000 && ui.zustand() == Z_SCAN; n++) ui.tick(g_t += 1);
    assert(ui.zustand() != Z_SCAN);
}

static void menu_zu(Ui& ui, const char* punkt)
{
    for (int n = 0; n < 10; n++) {
        if (strstr(ui.zeile(0), punkt)) return;
        ui.ereignis(EV_DREH_PLUS);
    }
    printf("Menuepunkt '%s' nicht erreichbar, Zeile 0 = '%s'\n", punkt, ui.zeile(0));
    assert(false);
}

static void pruefe(const char* was, const char* ist, const char* soll)
{
    if (strcmp(ist, soll) != 0) {
        printf("%-22s ist '%s', erwartet '%s'\n", was, ist, soll);
        assert(false);
    }
}

/* ---------------------------------------------------------------- */

static void test_formatierung()
{
    char b[8];
    ui_ohm(b, sizeof b, 0.4f,      true);  pruefe("0.4 Ohm",   b, "0.4R");
    ui_ohm(b, sizeof b, 220.0f,    true);  pruefe("220 Ohm",   b, "220R");
    ui_ohm(b, sizeof b, 1200.0f,   true);  pruefe("1.2 kOhm",  b, "1.2k");
    ui_ohm(b, sizeof b, 120000.0f, true);  pruefe("120 kOhm",  b, "120k");
    ui_ohm(b, sizeof b, 2.0e6f,    true);  pruefe("2 MOhm",    b, "2.0M");
    ui_ohm(b, sizeof b, INFINITY,  true);  pruefe("offen",     b, "offen");
    ui_ohm(b, sizeof b, 1.0f,      false); pruefe("ungueltig", b, "---");

    /* Beide Zeilen muessen auf ein 16x2 passen, sonst schneidet das LCD ab. */
    Ui ui; ui.ini(fake_messe, fake_kalib, true);
    assert(strlen(ui.zeile(0)) <= UI_COLS);
    assert(strlen(ui.zeile(1)) <= UI_COLS);
    printf("  Formatierung                ok\n");
}

static void test_menue()
{
    Ui ui; ui.ini(fake_messe, fake_kalib, true);
    assert(ui.zustand() == Z_MENU);
    pruefe("Startzeile", ui.zeile(0), ">Messen");

    /* Durchdrehen muss wieder am Anfang landen, nicht ins Leere laufen */
    const char* erste = ">Messen";
    for (int n = 0; n < 5; n++) ui.ereignis(EV_DREH_PLUS);
    pruefe("Menue laeuft um", ui.zeile(0), erste);

    /* Rueckwaerts ebenso */
    ui.ereignis(EV_DREH_MINUS);
    pruefe("rueckwaerts", ui.zeile(0), ">Soll laden");
    ui.ereignis(EV_DREH_PLUS);
    pruefe("vorwaerts", ui.zeile(0), erste);
    printf("  Menuenavigation             ok\n");
}

static void test_polzahl()
{
    Ui ui; ui.ini(fake_messe, fake_kalib, true);
    menu_zu(ui, "Polzahl");
    pruefe("Polzahl im Menue", ui.zeile(0), ">Polzahl: 32");

    ui.ereignis(EV_KLICK);
    assert(ui.zustand() == Z_WERT);
    for (int n = 0; n < 5; n++) ui.ereignis(EV_DREH_PLUS);
    assert(ui.pole() == 32);              /* bei 32 deckeln, nicht ueberlaufen */
    for (int n = 0; n < 40; n++) ui.ereignis(EV_DREH_MINUS);
    assert(ui.pole() == 1);               /* und bei 1 nicht auf 0 oder 255 */
    for (int n = 0; n < 3; n++) ui.ereignis(EV_DREH_PLUS);
    assert(ui.pole() == 4);
    ui.ereignis(EV_KLICK);
    assert(ui.zustand() == Z_MENU);
    printf("  Polzahl einstellen          ok\n");
}

static void test_scan_gut()
{
    Ui ui; ui.ini(fake_messe, fake_kalib, true);
    g_offener_pol = 255; g_br_seite = -1; g_messungen = 0;

    ui.ereignis(EV_EXT);                  /* externer Taster startet */
    assert(ui.zustand() == Z_SCAN);
    assert(ui.leds() == LED_GELB);
    pruefe("Scanstart Zeile 0", ui.zeile(0), "Durchg 01/32 F0");
    pruefe("Scanstart Zeile 1", ui.zeile(1), "");   /* noch kein Messwert */
    scan_fertig(ui);

    assert(ui.zustand() == Z_ANZEIGE);
    assert(ui.auffaellig() == 0);
    assert(ui.bruecken() == 0);
    assert(ui.leds() == LED_GRUEN);       /* alles gut -> gruen */
    pruefe("erster Befund", ui.zeile(0), "Pol01/32 F0");
    pruefe("Messwertzeile", ui.zeile(1), "L-R  0.4R Leit");

    /* 32 Durchgaenge + 2x 496 Polpaare */
    assert(g_messungen == 32 + 2 * (32 * 31 / 2));
    printf("  Messlauf, Kabel heil        ok (%d Messungen)\n", g_messungen);
}

static void test_scan_fehler()
{
    Ui ui; ui.ini(fake_messe, fake_kalib, true);
    menu_zu(ui, "Polzahl");
    ui.ereignis(EV_KLICK);
    for (int n = 0; n < 28; n++) ui.ereignis(EV_DREH_MINUS);   /* 32 -> 4 Pole */
    ui.ereignis(EV_KLICK);
    assert(ui.pole() == 4);

    g_offener_pol = 2;                    /* Pol 3 (1-basiert) unterbrochen */
    g_br_seite = LINKS; g_br_a = 0; g_br_b = 1;   /* Bruecke Pol 1-2 links  */

    menu_zu(ui, "Messen");
    ui.ereignis(EV_KLICK);
    scan_fertig(ui);

    assert(ui.bruecken() == 1);
    assert(ui.auffaellig() == 2);         /* ein offener Pol + eine Bruecke */
    assert(ui.leds() == LED_ROT);
    assert(ui.bruecke(0).seite == LINKS);
    assert(ui.bruecke(0).a == 0 && ui.bruecke(0).b == 1);

    /* Blaettern: 4 Durchgaenge, dann die Bruecke, dann wieder von vorn */
    pruefe("Befund 1", ui.zeile(0), "Pol01/04 F2");
    ui.ereignis(EV_DREH_PLUS); ui.ereignis(EV_DREH_PLUS);
    pruefe("offener Pol", ui.zeile(1), "L-R offen Isol");
    ui.ereignis(EV_DREH_PLUS); ui.ereignis(EV_DREH_PLUS);
    pruefe("Brueckenbefund", ui.zeile(0), "BrL 01-02 F2");
    pruefe("Brueckenwert",   ui.zeile(1), "     220R Schl");
    ui.ereignis(EV_DREH_PLUS);
    pruefe("blaettert um", ui.zeile(0), "Pol01/04 F2");
    printf("  Messlauf, Fehler + Bruecke  ok\n");
}

/* Nach dem Messlauf die Polzahl zu aendern darf die Befunde nicht
 * verfaelschen - sonst blaettert man durch nie gemessene Pole. */
static void test_polzahl_nach_messlauf()
{
    Ui ui; ui.ini(fake_messe, fake_kalib, true);
    g_offener_pol = 255; g_br_seite = -1;
    menu_zu(ui, "Polzahl");
    ui.ereignis(EV_KLICK);
    for (int n = 0; n < 28; n++) ui.ereignis(EV_DREH_MINUS);   /* 4 Pole */
    ui.ereignis(EV_KLICK);
    menu_zu(ui, "Messen");
    ui.ereignis(EV_KLICK);
    scan_fertig(ui);
    assert(ui.pole_gemessen() == 4);

    /* zurueck auf 32 stellen, ohne neu zu messen */
    ui.ereignis(EV_KLICK);                /* Anzeige verlassen */
    menu_zu(ui, "Polzahl");
    ui.ereignis(EV_KLICK);
    for (int n = 0; n < 28; n++) ui.ereignis(EV_DREH_PLUS);
    ui.ereignis(EV_KLICK);
    assert(ui.pole() == 32 && ui.pole_gemessen() == 4);

    menu_zu(ui, "Ergebnisse");
    ui.ereignis(EV_KLICK);
    pruefe("Befund bleibt bei 4", ui.zeile(0), "Pol01/04 F0");
    for (int n = 0; n < 4; n++) ui.ereignis(EV_DREH_PLUS);
    pruefe("laeuft nach 4 um", ui.zeile(0), "Pol01/04 F0");
    printf("  Polzahl nach Messlauf       ok\n");
}

static void test_abbruch_und_sperren()
{
    Ui ui; ui.ini(fake_messe, fake_kalib, true);
    g_offener_pol = 255; g_br_seite = -1;

    ui.ereignis(EV_EXT);
    ui.tick(g_t += 1);
    ui.ereignis(EV_KLICK);                /* mitten im Lauf abbrechen */
    assert(ui.zustand() == Z_MELDUNG);
    pruefe("Abbruchmeldung", ui.zeile(0), "Messung");
    /* Die gelbe Lampe muss mit dem Abbruch ausgehen, nicht erst wenn die
     * Meldung ablaeuft - sonst widersprechen sich LED und Display. */
    assert(ui.leds() == 0);

    /* Meldung laeuft nach 1,5 s von selbst ab */
    ui.tick(g_t += 100);
    assert(ui.zustand() == Z_MELDUNG);
    ui.tick(g_t += 2000);
    assert(ui.zustand() == Z_MENU);

    /* Abgebrochen heisst: keine Ergebnisse, nicht "halbe Ergebnisse" */
    menu_zu(ui, "Ergebnisse");
    ui.ereignis(EV_KLICK);
    assert(ui.zustand() == Z_MELDUNG);
    pruefe("keine Ergebnisse", ui.zeile(0), "Keine Messung");
    printf("  Abbruch, leere Ergebnisse   ok\n");
}

static void test_kalibrierung()
{
    Ui ui; ui.ini(fake_messe, fake_kalib, true);
    menu_zu(ui, "Kalibrieren");
    ui.ereignis(EV_KLICK);
    assert(ui.zustand() == Z_WERT);
    ui.ereignis(EV_DREH_PLUS);            /* 10 -> 11 Ohm */
    ui.ereignis(EV_KLICK);
    assert(g_kalib_wert == 11.0f);
    pruefe("Kalib. ok", ui.zeile(0), "Kalibriert");

    ui.tick(g_t += 2000);
    g_kalib_erfolg = false;
    menu_zu(ui, "Kalibrieren");
    ui.ereignis(EV_KLICK);
    ui.ereignis(EV_KLICK);
    pruefe("Kalib. Fehler", ui.zeile(0), "Kalib. Fehler");
    g_kalib_erfolg = true;
    printf("  Kalibrierung                ok\n");
}

static void test_hardware_stumm()
{
    Ui ui; ui.ini(fake_messe, fake_kalib, false);   /* kabel_ini() war false */
    assert(ui.leds() == LED_ROT);
    ui.ereignis(EV_EXT);
    assert(ui.zustand() == Z_MELDUNG);
    pruefe("Hardwarefehler", ui.zeile(0), "Messtechnik");
    assert(ui.leds() == LED_ROT);
    printf("  Messtechnik stumm           ok\n");
}

static void test_soll_gestubbt()
{
    Ui ui; ui.ini(fake_messe, fake_kalib, true);
    menu_zu(ui, "Soll laden");
    ui.ereignis(EV_KLICK);
    pruefe("Soll laden", ui.zeile(1), "noch offen");
    printf("  Soll laden (Platzhalter)    ok\n");
}

int main()
{
    printf("Selbsttest Bedienoberflaeche (16x%u)\n", UI_ROWS);
    test_formatierung();
    test_menue();
    test_polzahl();
    test_scan_gut();
    test_scan_fehler();
    test_polzahl_nach_messlauf();
    test_abbruch_und_sperren();
    test_kalibrierung();
    test_hardware_stumm();
    test_soll_gestubbt();
    printf("\nalle Tests bestanden\n");
    return 0;
}
