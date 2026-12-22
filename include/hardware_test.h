#pragma once

// Initialisiert Serial-Status, GPIOs, I2C, Encoder und LED fuer den Hardware-Test.
void hwtest_init();

// Fuehrt alle automatischen (nicht-interaktiven) Hardware-Tests nacheinander aus
// und schreibt am Ende eine Zusammenfassung auf Serial, LCD und optional SD-Karte.
void hwtest_runAutoSuite();

// Interaktive Hauptmenueschleife (bedienbar per Encoder+Taster ODER Serial-Befehle).
void hwtest_menuLoop();
