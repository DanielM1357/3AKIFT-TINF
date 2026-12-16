#ifndef INC_7SEG_H_
#define INC_7SEG_H_

#include <stdint.h>                       // Feste Integer-Breiten (uint8_t, int16_t)

#ifdef __cplusplus
extern "C" {                              // C-Linkage fuer C++-Aufrufer (main.cpp)
#endif

void WriteToSegment(uint8_t stelle, uint8_t muster);      // Einzelne Stelle + Muster senden
void WriteIntToSegment(int16_t zahl, int8_t punkt_stelle); // Int + optionaler Punkt
void WriteFloatToSegment(float wert);                       // Float (z. B. alpha) ausgeben
void WriteADCtoSegment(uint16_t value);                     // Rohwert ohne Punkt ausgeben

#ifdef __cplusplus
}                                         // Ende C-Linkage
#endif

#endif /* INC_7SEG_H_ */
