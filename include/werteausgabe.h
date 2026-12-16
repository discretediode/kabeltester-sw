#include <Arduino.h>
#include <Encoder.h>
#include <LiquidCrystal_I2C.h>
#include <vector>

void WerteAusgeben(int modus, int anzahl, const std::vector<std::vector<float>>& in_out, const std::vector<std::vector<float>>& in_in){

    constexpr uint8_t PIN_CLK = 25;
    constexpr uint8_t PIN_DT = 26;
    constexpr uint8_t PIN_SW  = 27;
    LiquidCrystal_I2C lcd(0x27,16,2);

    Encoder myEnc(PIN_CLK, PIN_DT);
    long oldPosition = 0;
    int mode;
    lcd.init();
    lcd.backlight();
    lcd.setCursor(0,0);
    lcd.print("Ausgabe wählen:");

    while(1){

        if(modus == 2){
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
    }
}