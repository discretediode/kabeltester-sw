#include <Arduino.h>
#include <Encoder.h>
#include <LiquidCrystal_I2C.h>
#pragma once

int Pinzahl_Auswaehlen(){

    constexpr uint8_t PIN_CLK = 34;
    constexpr uint8_t PIN_DT = 39;
    constexpr uint8_t PIN_SW  = 35;
    LiquidCrystal_I2C lcd(0x27,16,2);

    Encoder myEnc(PIN_CLK, PIN_DT);
    long oldPosition = 0;
    lcd.init();
    lcd.backlight();
    lcd.setCursor(0,0);
    lcd.print("Pinzahl wählen:    ");

    while (digitalRead(PIN_SW) != LOW){

        long newPosition = myEnc.read() / 4;
        if(newPosition != oldPosition){
            oldPosition = newPosition;
        }
        if(oldPosition < 1){
            oldPosition = 32;
            newPosition = 32;
        }
        if(oldPosition > 32){
            oldPosition = 1;
            newPosition = 1;
        }
        lcd.setCursor(0,1);
        lcd.printf("%ld     ", oldPosition);
    }
    return oldPosition;
}

int Modus_Auswaehlen(){

    constexpr uint8_t PIN_CLK = 34;
    constexpr uint8_t PIN_DT = 39;
    constexpr uint8_t PIN_SW  = 35;
    LiquidCrystal_I2C lcd(0x27,16,2);

    Encoder myEnc(PIN_CLK, PIN_DT);
    long oldPosition = 0;
    lcd.init();
    lcd.backlight();
    lcd.setCursor(0,0);
    lcd.print("Modus wählen:      ");

    while (digitalRead(PIN_SW) != LOW){

        long newPosition = myEnc.read() / 4;
        if(newPosition != oldPosition){
            oldPosition = newPosition;
        }
        if(oldPosition < 1){
            oldPosition = 3;
            newPosition = 3;
        }
        if(oldPosition > 3){
            oldPosition = 1;
            newPosition = 1;
        }
        lcd.setCursor(0,1);
        switch(oldPosition){
            case 1:
                lcd.print("in_in   ");
                break;
            case 2:
                lcd.print("in_out   ");
                break;
            case 3:
                lcd.print("beides    ");
                break;
        }
    }
    return oldPosition;

}

void Kabel_Einstecken(){

constexpr uint8_t PIN_SW  = 35;
LiquidCrystal_I2C lcd(0x27,16,2);

lcd.init();
lcd.backlight();
lcd.setCursor(0,0);
lcd.print("Kabel einstecken    ");
lcd.setCursor(0,1);
lcd.print("und bestätigen      ");

while(digitalRead(PIN_SW) != LOW){
    lcd.init();
    lcd.backlight();
    lcd.setCursor(0,0);
    lcd.print("Kabel einstecken     ");
    lcd.setCursor(0,1);
    lcd.print("und bestätigen       ");
    }
}
