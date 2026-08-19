#ifndef TCS3200_H
#define TCS3200_H
#include <stdint.h>
void tcs3200_inicio(void);
uint32_t tcs3200_leer_frecuencia(int s2, int s3); /*Lee 1 canal*/
const char* tcs3200_leer_color(uint32_t *duty_servo); /*Combina los 3 canales y decide el color*/

/*Calibracion de umbrales*/
void tcs3200_set_umbral_rojo(float pct);
void tcs3200_set_umbral_verde(float pct);
void tcs3200_set_umbral_azul(float pct);
void tcs3200_set_umbral_frec_min(uint32_t frec);
#endif