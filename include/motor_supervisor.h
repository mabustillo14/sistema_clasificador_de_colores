#ifndef MOTOR_SUPERVISOR_H
#define MOTOR_SUPERVISOR_H

/*Definimos un objeto Error - motor_supervisor_evento_t*/
typedef enum {
    SUP_OK = 0,                  /* Todo bien*/
    SUP_FALLO_ARRANQUE,          /* no giró tras comandar arranque */
    SUP_FALLO_DETENIDO,          /* giraba y dejó de girar */
    SUP_FALLO_I2C,               /* comm I2C persistente */
    SUP_FALLO_LECTURA_INVALIDA,  /* imán fuera de rango, I2C ok */
    SUP_FALLO_LECTURA_CONGELADA, /* RAW ANGLE estancado de forma anómala */
} motor_supervisor_evento_t;

void motor_supervisor_armar(void);
void motor_supervisor_desarmar(void);
motor_supervisor_evento_t motor_supervisor_actualizar(void);
const char *motor_supervisor_evento_str(motor_supervisor_evento_t ev);

/*
Segunda maquina de estados
Descripcion de las fases del supervisor de motor:
DESARMADO: el supervisor no está vigilando activamente (el motor está apagado, no tiene sentido chequear si gira cuando ni siquiera debería estar girando).
ARRANQUE: el motor acaba de recibir la orden de encender, y el supervisor está esperando confirmar que efectivamente arrancó a moverse.
EN_MARCHA: ya se confirmó el arranque, y ahora el supervisor vigila que siga girando de forma continua.
*/

#endif
