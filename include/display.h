#include <Arduino.h>
#include <Encoder.h>

void Modus_Auswehlen(){

    constexpr uint8_t PIN_CLK = 25;
    constexpr uint8_t PIN_DT = 26;
    constexpr uint8_t PIN_SW  = 27;

    Encoder myEnc(PIN_CLK, PIN_DT);
    long oldPosition = 0;

    while (1){

        long newPosition = myEnc.read() / 4;
        if(newPosition != oldPosition){
            oldPosition = newPosition;
        }
        if(digitalRead(PIN_SW) == LOW) break;

    }
}
