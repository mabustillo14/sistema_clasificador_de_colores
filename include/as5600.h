#ifndef AS5600_H
#define AS5600_H
#include <stdint.h>
#include <stdbool.h>

/*posibles resultados de una lectura*/
typedef enum {
    AS5600_OK = 0,
    AS5600_ERR_I2C,         
    AS5600_ERR_IMAN_DEBIL,   /* STATUS bit ML=1: AGC en máximo, imán lejos/débil */
    AS5600_ERR_IMAN_FUERTE,  /* STATUS bit MH=1: AGC en mínimo, imán muy cerca/fuerte */
} as5600_resultado_t;

/*Desglose de cada lectura*/
typedef struct {
    float    angulo_deg;  /* registro ANGLE (0x0E-0x0F, filtro interno del chip), 0.0-359.9 */
    uint16_t crudo_raw;   /* registro RAW ANGLE (0x0C-0x0D) sin filtrar, 0-4095 */
    as5600_resultado_t resultado;
} as5600_lectura_t;

void as5600_inicio(void);


bool as5600_verificar_comm(void);


as5600_lectura_t as5600_leer(void);


float as5600_delta_angular(float anterior_deg, float actual_deg);

#endif
