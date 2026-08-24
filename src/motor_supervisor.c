#include "motor_supervisor.h"
#include "as5600.h"
#include "config.h"
#include "esp_timer.h"
#include <math.h>
#include <stddef.h>
#include <stdio.h>

/*máquina de estados interna para el control del supervisor de motor*/
typedef enum {
    FASE_DESARMADO = 0,
    FASE_ARRANQUE,
    FASE_EN_MARCHA,
} fase_t;

/*contadores y memoria de lecturas anteriores*/
static fase_t  s_fase = FASE_DESARMADO;
static int64_t s_t_armado_us = 0;
static int64_t s_t_ultimo_movimiento_us = 0;
static int64_t s_t_ultimo_chequeo_idle_us = 0;

static bool    s_angulo_anterior_valido = false;
static float   s_angulo_anterior = 0.0f;
static bool    s_raw_anterior_valido = false;
static uint16_t s_raw_anterior = 0;

static int s_muestras_confirmadas = 0;
static int s_i2c_fallos_contador = 0;
static int s_invalidas_contador = 0;
static int s_congelado_contador = 0;

static void reset_contadores(void)
/*Vuelve todos los contadores a su estado inicial*/
/*empezar de cero cada vez que se arma o desarma el supervisor*/
{
    s_angulo_anterior_valido = false;
    s_raw_anterior_valido    = false;
    s_muestras_confirmadas   = 0;
    s_i2c_fallos_contador    = 0;
    s_invalidas_contador     = 0;
    s_congelado_contador     = 0;
}

void motor_supervisor_armar(void)
/*armar() se llama justo después de motor_encender() == a partir de ahora, empezá a vigilar que el motor gire*/
{
    reset_contadores();
    s_fase = FASE_ARRANQUE;
    s_t_armado_us = esp_timer_get_time(); /*para poder medir después cuánto tiempo pasó desde que se supone que debería haber arrancado*/
}

void motor_supervisor_desarmar(void)
/*se llama justo después de motor_apagar() ==dejá de vigilar movimiento, ya no debería estar girando*/
{
    reset_contadores();
    s_fase = FASE_DESARMADO;
    s_t_ultimo_chequeo_idle_us = esp_timer_get_time();
}


static motor_supervisor_evento_t evaluar_salud_lectura(const as5600_lectura_t *l)
/*filtra problemas de comunicación/lectura del sensor*/
/*tolerar fallos aislados, pero no fallos persistentes*/
/*mira una lectura del sensor y chequea si falla la comunicación I2C y si el valor viene repetido/congelado. No mira si hubo movimiento, solo si el sensor está sano */
/*l es una lectura del AS5600 con datos angulo, raw y resultado*/
{
    /*Fallo por comunicacion I2C*/
    if (l->resultado == AS5600_ERR_I2C) { /*Falla la comunicación I2C?*/
        s_i2c_fallos_contador++;
        if (s_i2c_fallos_contador >= ENCODER_I2C_FALLOS_MAX) return SUP_FALLO_I2C; /*Si se acumulan 5 fallos seguidos, ya se determina que si es un fallo persistente*/
        return SUP_OK;
    }
    s_i2c_fallos_contador = 0;

    if (s_raw_anterior_valido && l->crudo_raw == s_raw_anterior) { /*Lectura congelada-> compara el valor actual vs el anterior*/
        s_congelado_contador++;
        if (s_congelado_contador >= ENCODER_CONGELADO_MAX_MUESTRAS) return SUP_FALLO_LECTURA_CONGELADA; /*Si se mantiene igual por 500 lecturas, significa el sensor se trabo y devuelve lo mismo*/
    } else {
        s_congelado_contador = 0;
    }
    s_raw_anterior = l->crudo_raw;
    s_raw_anterior_valido = true;

    return SUP_OK; /*SUPervisor + OK*/
}

static motor_supervisor_evento_t actualizar_desarmado(void)
/*no tiene sentido revisar si esta girando?, 
pero sí revisar si el encoder sigue vivo y respondiendo, para detectar un sensor roto antes de intentar arrancar el motor la próxima vez, en vez de descubrirlo recién en el momento crítico del arranque*/
/*se usa cuando el motor está apagado. Cada 2 segundos, hace una lectura solo para chequear que el sensor siga vivo */
{
    int64_t ahora = esp_timer_get_time();
    if (ahora - s_t_ultimo_chequeo_idle_us < (int64_t)ENCODER_IDLE_HEALTH_CHECK_MS * 1000) {
        return SUP_OK; /* todavía no toca el chequeo de baja frecuencia */
    }
    s_t_ultimo_chequeo_idle_us = ahora;

    as5600_lectura_t l = as5600_leer();
    return evaluar_salud_lectura(&l);
}

static motor_supervisor_evento_t muestrear_rafaga(bool *hubo_movimiento)
/*toma un grupo de lecturas y decide si hubo movimiento*/
/*toma 6 lecturas seguidas del ángulo, suma cuánto giró en total y decide*/
{
    float acumulado_deg = 0.0f;
    *hubo_movimiento = false;

    for (int i = 0; i < ENCODER_MUESTRAS_RAFAGA; i++) { /*toma varias lecturas seguidas*/
        /*toma lecturas seguidas y acumula cuánto giró en total entre ellas.*/
        
        /*Lee el sensor y chequea salud de comunicación/congelamiento*/
        as5600_lectura_t l = as5600_leer();

        motor_supervisor_evento_t ev = evaluar_salud_lectura(&l);
        if (ev != SUP_OK) return ev;
        
        /*Chequea si el imán está mal posicionado*/
        if (l.resultado == AS5600_ERR_IMAN_DEBIL || l.resultado == AS5600_ERR_IMAN_FUERTE) {
            printf("AS5600: iman %s (STATUS invalido)\n",
                   l.resultado == AS5600_ERR_IMAN_DEBIL ? "debil/lejos (ML o MD=0)" : "fuerte/cerca (MH)");
            s_invalidas_contador++;
            if (s_invalidas_contador >= ENCODER_INVALIDAS_MAX) return SUP_FALLO_LECTURA_INVALIDA;
            continue; /* ángulo no confiable, esta sub-muestra no sirve para movimiento */
        }
        s_invalidas_contador = 0;

        if (s_angulo_anterior_valido) { /*Es porque en la primera comparación no hay contra que comparar*/
            float delta = as5600_delta_angular(s_angulo_anterior, l.angulo_deg);
            acumulado_deg += fabsf(delta); /*Solo nos interesa que gire, no el sentido*/

            if (s_fase == FASE_ARRANQUE) {
                printf("AS5600 rafaga: angulo=%.2f delta=%.2f acumulado=%.2f\n",
                       l.angulo_deg, delta, acumulado_deg);
            }
        }
        s_angulo_anterior = l.angulo_deg;
        s_angulo_anterior_valido = true;
    }

    *hubo_movimiento = (acumulado_deg >= ENCODER_DELTA_MIN_DEG); /*Debe moverse al menos 1° grado entre las 6 lecturas*/

    return SUP_OK;
}

static motor_supervisor_evento_t actualizar_armado(void)
/*decidir en qué fase interna está el motor si el motor esta armado*/
{
    /*Tomar una ráfaga de lecturas*/
    bool hubo_movimiento = false;
    motor_supervisor_evento_t ev = muestrear_rafaga(&hubo_movimiento);
    if (ev != SUP_OK) return ev;

    int64_t ahora = esp_timer_get_time();


    /*El motor recién arrancó, y tenemos que confirmar que efectivamente se puso a girar*/
    if (s_fase == FASE_ARRANQUE) { /*recién se encendió el motor*/
        int64_t transcurrido_ms = (ahora - s_t_armado_us) / 1000;
        if (transcurrido_ms < ENCODER_GRACIA_ARRANQUE_MS) { /*Esperar a que el eje comience a girar*/
            return SUP_OK; /* eje todavía asentando tras el kick-start, no exigir movimiento aún */
        }
        
        /*todo o nada en el conteo de confirmaciones*/
        s_muestras_confirmadas = hubo_movimiento ? (s_muestras_confirmadas + 1) : 0;
        if (s_muestras_confirmadas >= ENCODER_MUESTRAS_CONFIRMACION_MIN) { /*(3) ráfagas seguidas con movimiento, recién ahí se considera confirmado el arranque*/
            s_fase = FASE_EN_MARCHA;
            s_t_ultimo_movimiento_us = ahora;
            return SUP_OK;
        }


        /*Si llegamos hasta acá, es porque todavía no se juntaron las 3 confirmaciones*/
        if (transcurrido_ms >= ENCODER_TIMEOUT_ARRANQUE_MS) { /*Si pasaron ENCODER_TIMEOUT_ARRANQUE_MS (1 segundo) desde que se armó y todavía no se juntaron las 3 confirmaciones necesarias, se declara el fallo SUP_FALLO_ARRANQUE*/
            return SUP_FALLO_ARRANQUE; /*ni se confirmó, ni se venció el timeout*/
        }
        return SUP_OK;
    }

    /* FASE_EN_MARCHA */
    /*Se confirmo que el motor arrancó bien. Ahora el trabajo cambia y ya no hay que juntar confirmaciones, hay que vigilar que no se detenga inesperadamente.*/
    if (hubo_movimiento) {
        s_t_ultimo_movimiento_us = ahora; /*última vez que sí hubo movimiento*/
        return SUP_OK;
    }

    int64_t sin_movimiento_ms = (ahora - s_t_ultimo_movimiento_us) / 1000;
    if (sin_movimiento_ms >= ENCODER_TIMEOUT_SIN_MOVIMIENTO_MS) {
        return SUP_FALLO_DETENIDO; /*estaba girando bien, y de repente se frenó/trabó"*/
    }
    return SUP_OK;
}

motor_supervisor_evento_t motor_supervisor_actualizar(void)
{
    return (s_fase == FASE_DESARMADO) ? actualizar_desarmado() : actualizar_armado();
}

const char *motor_supervisor_evento_str(motor_supervisor_evento_t ev) /*Pasar de variables a lenguaje normal*/
{
    switch (ev) {
        case SUP_OK:                       return "OK";
        case SUP_FALLO_ARRANQUE:           return "MOTOR_NO_ARRANCA";
        case SUP_FALLO_DETENIDO:           return "MOTOR_DETENIDO";
        case SUP_FALLO_I2C:                return "ENCODER_SIN_COMM_I2C";
        case SUP_FALLO_LECTURA_INVALIDA:   return "ENCODER_LECTURA_INVALIDA";
        case SUP_FALLO_LECTURA_CONGELADA:  return "ENCODER_LECTURA_CONGELADA";
        default:                           return "DESCONOCIDO";
    }
}
