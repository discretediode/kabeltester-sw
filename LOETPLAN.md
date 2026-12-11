# Lötplan Mainboard (für Dienstag, 01.12.)

Kurz die Pinbelegung und was wir gegenüber dem PDF anders machen müssen.

## Achtung: zwei verschiedene J1-Belegungen

Im Schaltplan-PDF (Rev 002 vom 21.11.) liegt auf J1 Pin 1 PWR_S0 und auf
Pin 16 GND. In Robins Bild vom 26.11. ist das anders, da ist Pin 1 +3V0,
Pin 8 GND, Pin 9 +3.3V und Pin 16 ANALOG_L.

Ich bin von Robins Bild ausgegangen, das ist das neuere. Bitte vorher
nochmal klären was gilt, sonst lötet einer nach dem PDF und einer nach dem
Bild. Am Code ändert sich dadurch nichts, die Firmware kennt nur die
Netznamen, nicht welcher Steckerpin die trägt.

## Drei Sachen, die geändert werden müssen

**1. GPIO 6 bis 11 gehen nicht.** Im PDF liegen PWR_L2_E, ADC_R1_E,
ADC_R2_E und die drei LEDs auf SD0/SD1/SD2/SD3/CMD/CLK. Das sind beim
WROOM-32E die Leitungen zum internen Flash. Das Modul bootet damit nicht,
also nicht "läuft schlecht", sondern startet gar nicht. Die elf Signale
kommen deshalb auf einen PCF8575 (siehe unten).

**2. ADDR am ADS1115 auf GND.** Der hängt im PDF in der Luft. Dann ist die
I2C-Adresse undefiniert und der Wandler meldet sich eventuell gar nicht.
Mit ADDR an GND ist es 0x48, so erwartet es die Firmware.

**3. GPIO 0, 2, 12 und 15 frei lassen.** Das sind Strapping-Pins, die
entscheiden beim Reset über den Bootmodus. Vor allem 12: liegt der beim
Einschalten auf HIGH, stellt der ESP32 den Flash auf 1.8V und startet nicht
mehr. In der Belegung unten sind die alle frei.

## Pinbelegung ESP32-DevKitC

| GPIO    | Netz       |                           |
| ------- | ---------- | ------------------------- |
| 32      | ADC_S0     | Select ADC-Gruppe         |
| 33      | ADC_S1     |                           |
| 25      | ADC_S2     |                           |
| 26      | ADC_S3     |                           |
| 27      | PWR_S0     | Select PWR-Gruppe         |
| 14      | PWR_S1     |                           |
| 16      | PWR_S2     | im PDF noch unbenutzt     |
| 17      | PWR_S3     | im PDF noch unbenutzt     |
| 21      | I2C_SDA    | ADS1115, PCF8575, Display |
| 22      | I2C_SCL    |                           |
| 23      | SPI_MOSI   | SD-Karte                  |
| 19      | SPI_MISO   |                           |
| 18      | SPI_SCK    |                           |
| 5       | SPI_CS     |                           |
| 13      | ADC_RDY    | ALERT/RDY vom ADS1115     |
| 36 (VP) | ROT_ENC_A  | nur Eingang, Pullup R6    |
| 39 (VN) | ROT_ENC_B  | nur Eingang, Pullup R7    |
| 34      | ROT_ENC_SW | nur Eingang, Pullup R5    |
| 35      | EXT_SW     | nur Eingang, Pullup R8    |

Frei bleiben 0, 1, 2, 3, 4, 12 und 15. GPIO 1 und 3 sind TX/RX, die lassen
wir bewusst leer, sonst haben wir beim Debuggen keine serielle Ausgabe mehr.
GPIO 4 ist Reserve.

## PCF8575

Ist ein zusätzlicher Chip, aber unterm Strich weniger Löterei. Er hängt an
SDA/SCL, die laufen eh schon zum ADS1115, und nimmt uns elf Leitungen ab.
Freie GPIOs für die elf hätten wir am ESP32 sowieso nicht.

A0, A1, A2 alle auf GND, dann ist die Adresse 0x20. Kollidiert mit nichts,
ADS1115 ist 0x48 und das Display 0x27. VCC auf 3.3V, GND auf GND und ein
100nF direkt an den Chip.

| Pin | Netz     |     | Pin | Netz       |
| --- | -------- | --- | --- | ---------- |
| P00 | ADC_L1_E |     | P05 | PWR_L2_E   |
| P01 | ADC_L2_E |     | P06 | PWR_R1_E   |
| P02 | ADC_R1_E |     | P07 | PWR_R2_E   |
| P03 | ADC_R2_E |     | P10 | USR_LED_RE |
| P04 | PWR_L1_E |     | P11 | USR_LED_GE |
|     |          |     | P12 | USR_LED_GN |

Bei den LEDs müssen wir die Stromrichtung drehen. Im PDF hängen sie vom Pin
über 1k nach Masse, der PCF8575 kann aber nur ziehen und nicht liefern
(25mA sink, 100µA source). Also 3.3V, dann 1k, dann LED, dann auf den
Expanderpin.

## Keine Relais

Steht so in der Angabe drin, machen wir aber über die Vierleitermessung.
Heißt für Dienstag einfach: keine Relais einplanen. Die Begründung steht in
ABWEICHUNGEN.md, mit Steinkogler ist das noch nicht abgesprochen.

## J1, Conn_L_Mainboardseite

Nach Robins Bild:

| Pin | Netz     |     | Pin | Netz     |
| --- | -------- | --- | --- | -------- |
| 1   | +3V0     |     | 9   | +3.3V    |
| 2   | PWR_S3   |     | 10  | PWR_L1_E |
| 3   | PWR_S2   |     | 11  | ADC_L1_E |
| 4   | PWR_S1   |     | 12  | ADC_S0   |
| 5   | PWR_S0   |     | 13  | ADC_S1   |
| 6   | PWR_L2_E |     | 14  | ADC_S2   |
| 7   | ADC_L2_E |     | 15  | ADC_S3   |
| 8   | GND      |     | 16  | ANALOG_L |

J4 auf der rechten Seite hab ich nicht, Robins Bild zeigt nur J1. Vermutlich
dasselbe Muster mit R statt L und ANALOG_R auf 16, aber das rate ich nicht,
bitte vorher nachschauen.

## Vor dem Heimgehen testen

- Bootet das Modul und kommt was auf der seriellen Konsole?
- I2C-Scan: melden sich 0x20, 0x27 und 0x48?

Das am besten noch während der Session, solange der Lötkolben warm ist. Ein
Modul das nicht bootet findet man dann in zehn Minuten statt nächste Woche.
