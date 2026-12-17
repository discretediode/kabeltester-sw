#include <Arduino.h>
#include <SPI.h>
#include <SD.h>
#include<iostream>
#include<string.h>
#include<vector>
#pragma once

extern std::vector<std::vector<float>> in_out;
extern std::vector<std::vector<float>> in_in;

void parameterspeichern(int anzahl, int modus, std::vector<std::vector<float>>& in_out, std::vector<std::vector<float>>& in_in) {

    const int chipSelect = 5;
    SD.begin(chipSelect);

    int N = 1;
    char filename[16];
    int counter = anzahl -1;

    // Dateinamen generieren
    sprintf(filename, "/data%d.txt", N);

    // Schleife läuft, solange die Datei bereits existiert
    while (SD.exists(filename)) {
        N++;
        sprintf(filename, "/data%d.txt", N);
    }

    File dataFile = SD.open(filename, FILE_WRITE);

    dataFile.print("Pin_In|Pin_In|Pin_Out|Widerstand in Ohm|Kategorie\n");

    if(modus == 2 || modus == 3){
        for(int r = 0; r < anzahl; r++){

            for(int c = 0; c < counter; c++){

                if(in_in[r][c] < 1){
                    dataFile.printf("%d|/|%d|%d|Leitend", r +1, c +1, in_out[r][c]);
                } else if(1 < in_in[r][c] < 1000){
                    dataFile.printf("%d|/|%d|%d|Widerstand", r +1, c +1, in_out[r][c]);
                }else if(1000 < in_in[r][c] < 100000){
                    dataFile.printf("%d|/|%d|%d|Kritisch", r +1, c +1, in_out[r][c]);
                }else if(100000 < in_in[r][c]){
                    dataFile.printf("%d|/|%d|%d|Hochohmig", r +1, c +1, in_out[r][c]);
                }else dataFile.printf("%d|/|%d|%d|/", r +1, c +1, in_out[r][c]);
            }
        }
    }
    if(modus == 1 || modus == 3){
        for(int r = 0; r < anzahl - 1; r++){

            for(int c = 0; c < counter; c++){

                if(in_in[r][c] < 1){
                    dataFile.printf("%d|%d|/|%d|Leitend", r + 1, c + r + 1, in_in[r][c]);
                } else if(1 < in_in[r][c] < 1000){
                    dataFile.printf("%d|%d|/|%d|Widerstand", r + 1, c + r + 1, in_in[r][c]);
                }else if(1000 < in_in[r][c] < 100000){
                    dataFile.printf("%d|%d|/|%d|Kritisch", r + 1, c + r + 1, in_in[r][c]);
                }else if(100000 < in_in[r][c]){
                    dataFile.printf("%d|%d|/|%d|Hochohmig", r + 1, c + r + 1, in_in[r][c]);
                }else dataFile.printf("%d|%d|/|%d|/", r + 1, c + r + 1, in_in[r][c]);
            }
            counter = counter -1;
        }
    }
    dataFile.close();
}