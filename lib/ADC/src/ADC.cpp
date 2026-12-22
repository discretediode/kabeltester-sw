
#include "ADC.h"

// Register- und Konfigurations-Konstanten aus ADS1X15.cpp
#define REG_CONVERT         0x00
#define REG_CONFIG          0x01

#define OS_START_SINGLE     0x8000  // Startet eine Einzelmessung
#define OS_NOT_BUSY         0x8000  // Bit ist 1, wenn Messung fertig ist
#define MODE_SINGLE         0x0100  // Stromsparender Einzelmess-Modus
#define COMP_OFF            0x0003  // Komparator standardmäßig deaktivieren

ADC::ADC(uint8_t address, TwoWire *wire) {
    _address  = address;
    _wire     = wire;
    _gain     = GAIN_4_096V; // Ideal für 0 - 3.3V am ESP32
    _dataRate = RATE_475SPS; // Schneller Scan (~2.1 ms pro Messung) bei geringem Rauschen
    _alrtPin  = -1;
    _error    = ADC_OK;
}

bool ADC::begin(int sdaPin, int sclPin, int alrtPin) {
    // Gültige Adressen laut Datenblatt: 0x48 bis 0x4B
    if ((_address < 0x48) || (_address > 0x4B)) return false;

    _alrtPin = alrtPin;
    if (_alrtPin >= 0) {
        pinMode(_alrtPin, INPUT_PULLUP);
    }

    if (!isConnected()) {
        _wire->begin(sdaPin, sclPin);
    }
    return isConnected();
}

bool ADC::isConnected() {
    _wire->beginTransmission(_address);
    return (_wire->endTransmission() == 0);
}

void ADC::setGain(ADCGain gain) {
    _gain = gain;
}

void ADC::setDataRate(ADCDataRate rate) {
    _dataRate = rate;
}

int16_t ADC::_readRawOnce(ADCChannel channel) {
    _error = ADC_OK;

    // Sicherstellen, dass keine vorherige Wandlung mehr aktiv ist
    uint32_t readyStart = millis();
    while ((_readRegister(REG_CONFIG) & OS_NOT_BUSY) == 0) {
        if (_error != ADC_OK) {
            return 0;
        }
        if ((millis() - readyStart) > 20) {
            _error = ADC_ERROR_TIMEOUT;
            return 0;
        }
        yield();
    }

    // Konfiguration zusammenbauen (wie in ADS1X15::_requestADC)
    uint16_t config = OS_START_SINGLE
                    | ((4 + channel) << 12) // Kanal A0..A3 auswählen
                    | _gain
                    | MODE_SINGLE
                    | _dataRate
                    | COMP_OFF;

    if (!_writeRegister(REG_CONFIG, config)) {
        return 0;
    }

    // Deterministisch auf Abschluss der Wandlung warten: verhindert Race-Condition
    // mit dem OS-Bit beim Aufwachen aus dem Single-Shot Power-Down-Modus.
    uint32_t waitUs = _getConversionDelayUs();
    if (waitUs >= 2000) {
        delay(waitUs / 1000);
        delayMicroseconds(waitUs % 1000);
    } else {
        delayMicroseconds(waitUs);
    }

    // Auf Messergebnis warten mit Timeout und yield() für den ESP32
    uint32_t start = millis();
    while ((_readRegister(REG_CONFIG) & OS_NOT_BUSY) == 0) {
        if (_error != ADC_OK) {
            return 0;
        }
        if ((millis() - start) > 30) {
            _error = ADC_ERROR_TIMEOUT;
            return 0;
        }
        yield(); // Verhindert ESP32 Watchdog-Reset
    }

    // 16-Bit Messwert auslesen
    return (int16_t)_readRegister(REG_CONVERT);
}

int16_t ADC::readRaw(ADCChannel channel) {
    if (channel > 3) return 0;

    // Bei sporadischem I2C-/Timeout-Fehler bis zu 3x wiederholen
    for (uint8_t attempt = 0; attempt < 3; attempt++) {
        int16_t val = _readRawOnce(channel);
        if (_error == ADC_OK) {
            return val;
        }
        delay(1);
    }
    return 0;
}

float ADC::rawToVolt(int16_t rawValue) {
    // Single-Ended-Messwerte gegen GND können physikalisch nicht negativ sein
    if (rawValue <= 0) return 0.0f;

    // Schnelle Multiplikation statt langsamer Division (aus ADS1X15::toVoltage)
    // 3.0518509475997E-5 entspricht (1.0 / 32767.0)
    return rawValue * _getMaxVoltage() * 3.0518509475997E-5f;
}

float ADC::readVolt(ADCChannel channel) {
    int16_t raw = readRaw(channel);
    return rawToVolt(raw);
}

bool ADC::isAlertActive() {
    if (_alrtPin < 0) return false;
    return digitalRead(_alrtPin) == LOW;
}

int8_t ADC::getError() {
    int8_t err = _error;
    _error = ADC_OK;
    return err;
}

float ADC::_getMaxVoltage() {
    switch (_gain) {
        case GAIN_6_144V: return 6.144f;
        case GAIN_4_096V: return 4.096f;
        case GAIN_2_048V: return 2.048f;
        case GAIN_1_024V: return 1.024f;
        case GAIN_0_512V: return 0.512f;
        case GAIN_0_256V: return 0.256f;
        default:          return 4.096f;
    }
}

uint32_t ADC::_getConversionDelayUs() {
    switch (_dataRate) {
        case RATE_8SPS:   return 126000;
        case RATE_16SPS:  return 63500;
        case RATE_32SPS:  return 32000;
        case RATE_64SPS:  return 16200;
        case RATE_128SPS: return 8300;
        case RATE_250SPS: return 4300;
        case RATE_475SPS: return 2400;
        case RATE_860SPS: return 1400;
        default:          return 2400;
    }
}

bool ADC::_writeRegister(uint8_t reg, uint16_t value) {
    _wire->beginTransmission(_address);
    _wire->write(reg);
    _wire->write((uint8_t)(value >> 8));
    _wire->write((uint8_t)(value & 0xFF));
    if (_wire->endTransmission() != 0) {
        _error = ADC_ERROR_I2C;
        return false;
    }
    return true;
}

uint16_t ADC::_readRegister(uint8_t reg) {
    _wire->beginTransmission(_address);
    _wire->write(reg);
    if (_wire->endTransmission() == 0) {
        if (_wire->requestFrom((int)_address, 2) == 2) {
            uint16_t val = _wire->read() << 8;
            val += _wire->read();
            return val;
        }
    }
    _error = ADC_ERROR_I2C;
    return 0;
}