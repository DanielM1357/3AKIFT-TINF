#include "7Seg.h"
#include "main.h"

static const uint8_t ZIFFER_MUSTER[10] = { // Aktiv-Low Bitmuster 0..9 (Bit 0 = Punkt H)
    0x03, 0x9F, 0x25, 0x0D, 0x99, 0x49, 0x41, 0x1F, 0x01, 0x09
};

static const uint8_t STELLE_AUSWAHL[4] = { // Stellenauswahl 0=rechts .. 3=links
    0x10, 0x20, 0x40, 0x80
};

static const uint8_t MUSTER_LEER  = 0xFF; // Alle Segmente aus (Aktiv-Low)
static const uint8_t MUSTER_MINUS = 0xFD; // Nur Segment G aktiv (Minuszeichen)

static void ShiftOutByte(uint8_t daten) { // 8 Bits LSB-first schieben
    for (uint8_t bit = 0; bit < 8; bit++) {
        GPIO_PinState zustand = (daten & (1U << bit)) ? GPIO_PIN_SET : GPIO_PIN_RESET; // Bit-Pegel
        HAL_GPIO_WritePin(SEG_SDI_GPIO_Port, SEG_SDI_Pin, zustand); // Daten anlegen
        HAL_GPIO_WritePin(SEG_SFT_GPIO_Port, SEG_SFT_Pin, GPIO_PIN_SET);   // Takt High
        HAL_GPIO_WritePin(SEG_SFT_GPIO_Port, SEG_SFT_Pin, GPIO_PIN_RESET); // Takt Low
    }
}

void WriteToSegment(uint8_t stelle, uint8_t muster) {
    if (stelle > 3) {
        return;                           // Ungueltige Stelle ignorieren
    }
    HAL_GPIO_WritePin(SEG_LAT_GPIO_Port, SEG_LAT_Pin, GPIO_PIN_RESET); // Latch sperren
    ShiftOutByte(muster);                 // Segmentmuster schieben
    ShiftOutByte(STELLE_AUSWAHL[stelle]); // Stellenauswahl schieben
    HAL_GPIO_WritePin(SEG_LAT_GPIO_Port, SEG_LAT_Pin, GPIO_PIN_SET);   // Ausgang uebernehmen
}

void WriteIntToSegment(int16_t zahl, int8_t punkt_stelle) {
    uint8_t negativ = 0;                  // Vorzeichen-Merker
    uint16_t betrag = 0;                  // Betrag fuer Zifferntrennung

    if (zahl < 0) {
        negativ = 1;                      // Negativen Wert markieren
        if (zahl < -999) {
            zahl = -999;                  // Untere Grenze (-999 + Minus links)
        }
        betrag = (uint16_t)(-zahl);       // Positiven Betrag bilden
    } else {
        if (zahl > 9999) {
            zahl = 9999;                  // Obere Grenze (4 Stellen)
        }
        betrag = (uint16_t)zahl;
    }

    uint16_t teiler = 1;                  // Dezimal-Stellenwert (1, 10, 100, 1000)
    for (uint8_t stelle = 0; stelle < 4; stelle++) {
        uint8_t muster = MUSTER_LEER;

        if (negativ && (stelle == 3)) {
            muster = MUSTER_MINUS;        // Tausender-Stelle: nur Segment G
        } else {
            uint8_t ziffer = (betrag / teiler) % 10; // Einzelne Ziffer extrahieren
            muster = ZIFFER_MUSTER[ziffer]; // Muster nachschlagen
        }

        if ((int8_t)stelle == punkt_stelle) {
            muster &= 0xFE;               // Punkt (Segment H, Bit 0) aktivieren
        }

        WriteToSegment(stelle, muster);   // Stelle ausgeben
        HAL_Delay(1);                     // Gleichmaessige Multiplex-Haltezeit
        teiler *= 10;                     // Naechste Zehnerpotenz
    }
}

void WriteFloatToSegment(float wert) {
    int16_t skaliert = (wert >= 0.0f)     // Auf Tausendstel runden (z. B. 0.020 -> 20)
        ? (int16_t)(wert * 1000.0f + 0.5f)
        : (int16_t)(wert * 1000.0f - 0.5f);

    if (skaliert < 0) {
        int16_t skaliert_neg = (int16_t)(wert * 100.0f - 0.5f); // Platz fuer Minus an Stelle 3
        WriteIntToSegment(skaliert_neg, 2); // Punkt an Stelle 2 setzen
    } else {
        WriteIntToSegment(skaliert, 3);   // Punkt an Stelle 3 (z. B. 0.020)
    }
}

void WriteADCtoSegment(uint16_t value) {
    WriteIntToSegment((int16_t)value, -1); // Ohne Punkt ausgeben
}
