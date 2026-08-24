#include "deteccion.h"
#include "config.h"

#define INVALIDAS_SEGUIDAS_MAX 3

/*Clase para almacenar el estado de deteccion*/
typedef struct {
    int confirmaciones; /*Contador de confirmaciones / mediciones validas -> Se sostenga N veces para darla valida*/
    int invalidas_seguidas; /*Contador de cuántas veces seguidas el sensor viene fallando*/
} deteccion_estado_t;

static deteccion_estado_t s_estado = {0, 0}; /*Inicializacion de estado */
/*Lo de static es para que se pueda recordar entre llamadas (funciona como memoria)*/
/*Asi la función arranca leyendo el valor que s_estado tenía guardado de la llamada anterior*/

bool deteccion_actualizar(float dist_cm)
/*Funcion de antirrebote para el sensor de ultrasonido*/
/*Se le pasa como parmetro la distancia ya filtrada de la mediana de 7 muestras*/
{
    if (dist_cm > 0.0f) { /*Lectura válida*/
        s_estado.invalidas_seguidas = 0; /*cortar racha de fallos*/
        
        /*if (dist_cm <= (float)UMBRAL_CM || dist_cm > (float)LIMITE_TEORICO_CM) {*/
        if (dist_cm <= (float)UMBRAL_CM) {
            s_estado.confirmaciones++; /*Incrementar contador de confirmaciones*/
        } else {
          
            s_estado.confirmaciones = 0; /*Cuando la pieza sale del área de detección o no hay pieza*/
        }
    } else { /*Lectura inválida -> Devuelve -1 el sensor*/
        
        /*Evitar que confirmaciones viejas y dispersas en el tiempo se sumen como si fueran una detección continua*/
        s_estado.invalidas_seguidas++;
        if (s_estado.invalidas_seguidas > INVALIDAS_SEGUIDAS_MAX) {
            /*La idea es tolerar que el sensor se equivoque de vez en cuando (hasta 3 veces seguidas) sin perder la cuenta de piezas que ya venía confirmando. Pero si falla demasiadas veces seguidas, dejo de confiar y arranco de cero*/
            s_estado.confirmaciones = 0;
            s_estado.invalidas_seguidas = 0;
        }
    }

    if (s_estado.confirmaciones >= CONFIRMACIONES_DETECCION) {
        /*Detección confirmada, entonces devolver True y comenzar de nuevo*/
        s_estado.confirmaciones = 0;
        return true;
    }

    return false;
}
