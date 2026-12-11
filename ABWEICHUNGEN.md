# Abweichungen von der Projektaufgabe

Bezug: `context/Projekt - Kabeltester - Angabe.pdf`
(Prof. Dr.-Ing. Alexander Steinkogler, MFB MecInt Projektaufgabe Kabeltester)

Dieses Dokument hält fest, wo die Umsetzung von der Angabe abweicht, und
warum. Zweck ist, dass jede Abweichung eine bewusste und begründete
Entscheidung ist und nicht als übersehene Anforderung dasteht.

---

## A1 — Routing ohne Relais (Vierleitermessung statt Relaisrouting)

**Angabe, Abschnitt Aufbau:**

> "Wegen der niedrigen Widerstände werden für das Routing Relais verwendet."

**Umsetzung:** Das Routing läuft ausschließlich über CD74HC4067-Multiplexer.
Relais sind weder im Schaltplan V2_1 vorgesehen noch in der Software
implementiert.

### Begründung

Der Grund für Relais in der Angabe ist der Durchlasswiderstand der
Halbleiterschalter: ein CD74HC4067 bringt rund 70–120 Ω in den Messpfad.
Gegen die Klassengrenze "leitend ≤ 1 Ω" ist das zunächst hoffnungslos —
bei einer einfachen Messung gegen Masse verschwindet der Unterschied
zwischen einem perfekten und einem 1-Ω-Kabel im Rauschen.

Der Schaltplan löst dasselbe Problem **ohne bewegliche Teile**, über eine
echte Vierleitermessung (Kelvin):

* Jeder Pol hat zwei getrennte MUX-Pfade — "Stromeinspeissung" (PWR) führt
  den Strom, "ADC Messung" (ADC) greift die Spannung ab.
* `ANALOG_L` liegt an AIN0, `ANALOG_R` an AIN1. Die Differenzmessung
  `AIN0 − AIN1` des ADS1115 ist damit **direkt die Spannung über dem Kabel**.
* Der Messstrom fließt durch die MUX, die Messleitungen bleiben nahezu
  stromlos. Genau dafür wären sonst Relaiskontakte nötig.

Aus der Knotenregel folgt exakt:

```
    R_Kabel = (AIN0 − AIN1) / AIN1 × R_eff        mit R_eff = R_MUX + 1 kΩ
```

Die 1 kΩ von R14/R15 dominieren `R_eff`. Die Streuung der
MUX-Durchlasswiderstände schlägt dadurch nur mit rund **2 %** durch, und
eine einzige Kalibrierkonstante genügt.

### Nachweis der Auflösung

Im Messbereich ±0.256 V des ADS1115 (7.81 µV je Digit):

| R_Kabel | AIN0 − AIN1 | Digits |
|---|---|---|
| 0 Ω | 0.002 mV | 0 |
| **1 Ω** | **2.315 mV** | **296** |
| 10 Ω | 22.97 mV | 2940 |

**296 Digits** trennen ein perfektes Kabel von einem 1-Ω-Kabel. Die
geforderte Grenze "leitend / Schluss" ist damit sicher auflösbar — die
Anforderung hinter der Relaisvorgabe ist also erfüllt.

Nachgerechnet und maschinell geprüft in `test/selbsttest.cpp`
(hostseitig, ohne Hardware ausführbar).

### Zusätzlicher Nutzen

* Keine mechanischen Kontakte: kein Prellen, kein Verschleiß, keine
  Kontaktwiderstände von 50–100 mΩ, die direkt in das 0–1-Ω-Fenster fallen.
* Keine Schaltzeiten von 5–10 ms je Messpunkt. Bei 32 × 32 Messpunkten
  ist das ein spürbarer Unterschied in der Messdauer.
* Keine Treiberstufe, keine Freilaufdioden, keine zusätzlichen GPIOs —
  der ESP32 ist ohnehin knapp an Pins (siehe `HARDWARE.md`, Abschnitt 4).

### Status

**Entscheidung des Teams, mit dem Betreuer noch abzustimmen.**

Die Angabe sieht für andere Punkte ausdrücklich Abweichungen "nach
Absprache mit dem Betreuer" vor (DB-8 statt DB-25 bei
Beschaffungsproblemen). Diese Abweichung sollte auf demselben Weg
bestätigt werden, bevor sie in die Enddokumentation eingeht.

---

## Offene Punkte zur Prüfung gegen die Angabe

Noch nicht abschließend geprüft, gehören aber vor der Abgabe kontrolliert:

* **Steckermodule:** Die Angabe fordert zwei Stecker- *und* zwei
  Buchsenmodule (DB-25). Der Schaltplan entwirft je einen Messaufbau L
  und R — die Stückzahl der physischen Module ist davon unabhängig und
  muss separat sichergestellt werden.
* **Baugröße:** "darf die Größe eines üblichen Schuhkartons nicht
  überschreiten."
* **Open-Source-Lizenzen:** "Für Open-Source-Software ist die Rechtslage
  für deren Benutzung mit zu dokumentieren." Im Repository existiert
  derzeit keine Lizenzdatei. `lib/ADC` ist erkennbar an Rob Tillaarts
  ADS1X15-Bibliothek angelehnt (siehe Kommentare im Quelltext) und braucht
  eine Quellenangabe.
* **Dokumentation:** Fotos ohne erkennbare Personen, keine fremden IPs.
