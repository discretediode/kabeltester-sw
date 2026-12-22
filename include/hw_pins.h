#pragma once
#include <Arduino.h>

// ============================================================================
// Zentrale Pin- & Konstantendefinitionen laut Schaltplan Kabeltester V4 (Rev 004)
// ============================================================================

// --- User Interface ---
// HINWEIS: GPIO 34..39 sind auf dem ESP32 reine Eingaenge (input-only) OHNE
// interne Pull-Up-Widerstaende! Externe 10k-Pull-Ups (R5..R8) auf dem PCB noetig.
constexpr uint8_t PIN_ENC_CLK = 34;  // ROT_ENC_A  (ext. 10k R7)
constexpr uint8_t PIN_ENC_DT  = 39;  // ROT_ENC_B  (ext. 10k R6)
constexpr uint8_t PIN_ENC_SW  = 35;  // ROT_ENC_SW (ext. 10k R5, aktiv LOW)
constexpr uint8_t PIN_EXT_SW  = 36;  // EXT_SW     (ext. 10k R8, aktiv LOW)

// Laut V4-Schaltplan ist USR_LED_RE an GPIO 27 verdrahtet (aktiv HIGH).
constexpr uint8_t PIN_LED_RED = 27;  // USR_LED_RE

// --- I2C-Bus (ext. 4.7k Pull-Ups R1/R2) ---
constexpr uint8_t PIN_I2C_SDA      = 21;
constexpr uint8_t PIN_I2C_SCL      = 22;
constexpr uint8_t LCD_I2C_ADDR     = 0x27;
constexpr uint8_t LCD_I2C_ADDR_ALT = 0x3F;
constexpr uint8_t ADS1115_I2C_ADDR = 0x48;  // ADDR an GND

// --- SPI-Bus (SD-Karte J7/J11) ---
constexpr uint8_t PIN_SPI_MOSI = 23;
constexpr uint8_t PIN_SPI_MISO = 19;
constexpr uint8_t PIN_SPI_SCK  = 18;
constexpr uint8_t PIN_SPI_CS   = 5;

// --- MUX Enable-Pins (CD74HC4067M, aktiv LOW) ---
#define ADC_L1_E 12  // Strapping-Pin MTDI (bei Boot nicht HIGH ziehen!)
#define ADC_L2_E 26
#define ADC_R1_E 17
#define ADC_R2_E 4

#define PWR_L1_E 14
#define PWR_L2_E 25

// --- MUX Select-Pins ---
#define ADC_S0 13
#define ADC_S1 32
#define ADC_S2 33
#define ADC_S3 1   // TXD0 - Konflikt mit UART0 TX! Vor MUX-Nutzung Serial.end()

#define PWR_S0 2   // Strapping-Pin
#define PWR_S1 15  // Strapping-Pin
#define PWR_S2 16
#define PWR_S3 0   // Strapping-Pin (Boot-Mode)

// --- ADC Ready & I2C-Aliasse ---
#define ADC_RDY 3  // RXD0 - Konflikt mit UART0 RX! Vor MUX-Nutzung Serial.end()
#define I2C_SCL PIN_I2C_SCL
#define I2C_SDA PIN_I2C_SDA

// --- Elektrische Messkonstanten (V4-Schaltplan) ---
constexpr float V_SUPPLY_3V0           = 2.997f;  // U3 LP2950-3.0 (V4)
constexpr float R_KNOWN_L              = 1002.0f; // R14 (1 kOhm gemessen)
constexpr float R_KNOWN_R              = 1004.2f; // R15 (1 kOhm gemessen)
constexpr float DEFAULT_MUX_RON_OFFSET = 140.0f;  // Nominalwert 2x CD74HC4067M R_ON
constexpr float MUX_RON_TOLERANCE_OHM  = 15.0f;   // Toleranzfenster dR_ON + Kontakte (2x CD74HC4067M)
