#include <Arduino.h>
#include <Encoder.h>
#include <LiquidCrystal_I2C.h>
#include <vector>
#pragma once

void WerteAusgeben(int modus, int anzahl, const std::vector<std::vector<float>>& in_out, const std::vector<std::vector<float>>& in_in){

    constexpr uint8_t PIN_CLK = 36;
    constexpr uint8_t PIN_DT = 39;
    constexpr uint8_t PIN_SW  = 34;
    constexpr uint8_t PIN_SW2 = 35;
    constexpr uint8_t LED_G = 32;
    constexpr uint8_t LED_Y = 33;
    constexpr uint8_t LED_R = 27;
    LiquidCrystal_I2C lcd(0x27,16,2);
    pinMode(LED_G, OUTPUT);
    pinMode(LED_Y, OUTPUT);
    pinMode(LED_R, OUTPUT);

    Encoder myEnc(PIN_CLK, PIN_DT);
    long oldPosition = 0;
    int mode;
    int pin;
    lcd.init();
    lcd.backlight();

    while(digitalRead(PIN_SW2) != LOW){

      digitalWrite(LED_G, LOW);
      digitalWrite(LED_Y, LOW);
      digitalWrite(LED_R, LOW);

        if(modus == 3){
            lcd.setCursor(0,0);
            lcd.print("Ausgabe wählen:");
            while(digitalRead(PIN_SW) != LOW){
                long newPosition = myEnc.read() / 4;
                if(newPosition < oldPosition) mode = 1;
                if(newPosition > oldPosition) mode = 2;
                if(newPosition != oldPosition)oldPosition = newPosition;
                lcd.setCursor(0,1);
                if(mode == 1) lcd.print("in_in zeigen");
                if(mode == 2) lcd.print("in_out zeigen");
            }
        }
        if(modus == 1 || mode == 1){
            lcd.setCursor(0,0);
            lcd.print("Pin auswählen:");
            while(digitalRead(PIN_SW) != LOW){
                long newPosition = myEnc.read() / 4;
                if(newPosition != oldPosition) oldPosition = newPosition;
                if(oldPosition < 1){
                  oldPosition = anzahl -1;
                  newPosition = anzahl -1;
                }
                if(oldPosition > anzahl -1){
                  oldPosition = 1;
                  newPosition = 1;
                }
                lcd.setCursor(0,1);
                lcd.printf("%ld", oldPosition);
                pin = oldPosition;
            }
        }
        if(modus == 2 || mode == 2){
            lcd.setCursor(0,0);
            lcd.print("Pin auswählen:");
            while(digitalRead(PIN_SW) != LOW){
                long newPosition = myEnc.read() / 4;
                if(newPosition != oldPosition) oldPosition = newPosition;
                if(oldPosition < 1){
                  oldPosition = anzahl;
                  newPosition = anzahl;
                }
                if(oldPosition > anzahl){
                  oldPosition = 1;
                  newPosition = 1;
                }
                lcd.setCursor(0,1);
                lcd.printf("%ld", oldPosition);
                pin = oldPosition;
            }
        }
        if(modus == 2 || mode == 2){
            while(digitalRead(PIN_SW) != LOW){
                lcd.setCursor(0,0);
                lcd.print("Messergebnis:");
                long newPosition = myEnc.read() / 4;
                if(newPosition != oldPosition) oldPosition = newPosition;
                if(oldPosition < 1){
                  oldPosition = anzahl;
                  newPosition = anzahl;
                }
                if(oldPosition > anzahl){
                  oldPosition = 1;
                  newPosition = 1;
                }
                lcd.setCursor(0,1);
                lcd.printf("%ld  %ld Ohm", oldPosition, in_out[pin -1][oldPosition -1]);
                if(in_out[pin -1][oldPosition -1] < 1) digitalWrite(LED_G, HIGH);
                if(1 < in_out[pin -1][oldPosition -1] < 100000) digitalWrite(LED_Y, HIGH);
                if(in_out[pin -1][oldPosition -1] > 100000) digitalWrite(LED_R, HIGH);

            }
        }
        if(modus == 1 || mode == 1){
            while(digitalRead(PIN_SW) != LOW){
                lcd.setCursor(0,0);
                lcd.print("Messergebnis:");
                long newPosition = myEnc.read() / 4;
                if(newPosition != oldPosition) oldPosition = newPosition;
                if(oldPosition = pin){
                  oldPosition = anzahl - pin;
                  newPosition = anzahl - pin;
                }
                if(oldPosition > anzahl - pin){
                  oldPosition = pin +1;
                  newPosition = pin +1;
                }
                lcd.setCursor(0,1);
                lcd.printf("%ld  %ld Ohm", oldPosition, in_in[pin -1][oldPosition -1 - pin]);
                if(in_in[pin-1][oldPosition-1-pin] < 1) digitalWrite(LED_G, HIGH);
                if(1 < in_in[pin-1][oldPosition-1-pin] < 100000) digitalWrite(LED_Y, HIGH);
                if(in_in[pin-1][oldPosition-1-pin] > 100000) digitalWrite(LED_R, HIGH);
            }
        }
    }
}