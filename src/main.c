#include "config.h"
#include "servo.h"
#include "motor.h"
#include "hcsr04.h"
#include "tcs3200.h"
#include "deteccion.h"
#include "as5600.h"
#include "motor_supervisor.h"
#include "uart.h"
#include "driver/ledc.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"
#include "esp_attr.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>


typedef enum { ESPERA = 0, DETECCION, CLASIFICACION, RESET_SERVO, ERROR_MOTOR } estado_t;
/*
 * Máquina de estados:
 *   ESPERA -> DETECCION -> CLASIFICACION -> RESET_SERVO -> ESPERA
 */

static estado_t  estado    = ESPERA; /*en qué paso de la máquina de estados estamos ahora.*/

/*contadores acumulados de piezas clasificadas de cada color.*/
static uint32_t  cnt_rojo  = 0;
static uint32_t  cnt_verde = 0;
static uint32_t  cnt_azul  = 0;

/*velocidad configurada del motor (0-255), ajustable por comando*/
static uint8_t   vel_cinta = VEL_CINTA_DEFAULT;


static bool      cinta_on  = true;
static char      color_actual[16] = {0}; /*último color detectado*/
static uint32_t  duty_actual = SERVO_CENTRO; /*la posición de servo que corresponde al color recién detectado*/
static uint32_t  duty_servo_pos = SERVO_CENTRO; /*la posición actual en la que físicamente está el servo*/

/*cuántas veces se reintentó reencender el motor tras un fallo.*/
static uint8_t   reintentos_motor = 0;


/* ── PROCESAMIENTO DE COMANDOS UART ─────────────────────── */
static void procesar_comando(const char *cmd)
/*Esta función recibe el string que arma uart_leer_linea(), y decide qué hacer según el texto. Es una larga cadena de if / else if, comparando el comando contra distintos formatos posibles*/
{
    printf("CMD: %s\n", cmd);

    /*detectar el comando empieza con este prefijo*/

    if (strncmp(cmd, "SET_VEL:", 8) == 0) { /*compara los primeros 8 caracteres de cmd contra el texto SET_VEL:*/
        int val = atoi(cmd + 8); /*convierte ese texto restante a un número entero*/
        if (val >= 0 && val <= 255) {
            vel_cinta = (uint8_t)val;
            if (cinta_on) { /*un cambio de duty sobre un motor que ya está girando*/
                ledc_set_duty(LEDC_LOW_SPEED_MODE, MOTOR_CANAL, vel_cinta);
                ledc_update_duty(LEDC_LOW_SPEED_MODE, MOTOR_CANAL);
            }
            printf("   VEL: %d/255\n", vel_cinta);
        } else {
            printf("   ERROR: rango 0-255\n");
        }
    }
    else if (strcmp(cmd, "CINTA:ON") == 0) { /*Se compara el comando completo*/
        if (estado == ESPERA) {
            motor_encender(vel_cinta, &cinta_on);
            motor_supervisor_armar();
            reintentos_motor = 0;
        }
        else printf("   INFO: sistema ocupado\n");
    }
    else if (strcmp(cmd, "CINTA:OFF") == 0) {
        motor_apagar(&cinta_on);
        motor_supervisor_desarmar();
    }
    else if (strcmp(cmd, "RESET") == 0) {
        cnt_rojo = cnt_verde = cnt_azul = 0;
        if (estado == ERROR_MOTOR) {
            reintentos_motor = 0;
            estado = ESPERA;
            printf("   Fallo de motor limpiado - emitir CINTA:ON para reencender\n");
        }
        printf("   Contadores reseteados\n");
        uart_enviar_status(0, 0, 0, vel_cinta, cinta_on, estado);
    }
    else if (strcmp(cmd, "STATUS") == 0) {
        uart_enviar_status(cnt_rojo, cnt_verde, cnt_azul,
                           vel_cinta, cinta_on, estado);
    }
    else if (strcmp(cmd, "BOTON_RESET") == 0) {

        printf("   Pulsador fisico -> forzando ESPERA\n");
        motor_apagar(&cinta_on);
        motor_supervisor_desarmar();
        reintentos_motor = 0;
        estado = ESPERA;
    }
    else if (strncmp(cmd, "SERVO:", 6) == 0) {

        int val = atoi(cmd + 6);
        if (val >= 0 && val <= 65535) {
            float us = (float)val * 20000.0f / 65536.0f;
            printf("   SERVO -> duty %d (%.1f us)\n", val, us);
            servo_mover((uint32_t)val);
        } else {
            printf("   ERROR: rango 0-65535\n");
        }
    }
    else if (strncmp(cmd, "UMBRAL_ROJO:", 12) == 0) {
        float pct = atof(cmd + 12);
        tcs3200_set_umbral_rojo(pct);
        printf("   UMBRAL_ROJO -> %.1f%%\n", pct);
    }
    else if (strncmp(cmd, "UMBRAL_VERDE:", 13) == 0) {
        float pct = atof(cmd + 13);
        tcs3200_set_umbral_verde(pct);
        printf("   UMBRAL_VERDE -> %.1f%%\n", pct);
    }
    else if (strncmp(cmd, "UMBRAL_AZUL:", 12) == 0) {
        float pct = atof(cmd + 12);
        tcs3200_set_umbral_azul(pct);
        printf("   UMBRAL_AZUL -> %.1f%%\n", pct);
    }
    else if (strncmp(cmd, "UMBRAL_FREC:", 12) == 0) {
        int frec = atoi(cmd + 12);
        if (frec >= 0) {
            tcs3200_set_umbral_frec_min((uint32_t)frec);
            printf("   UMBRAL_FREC -> %d\n", frec);
        } else {
            printf("   ERROR: valor invalido\n");
        }
    }
    else {
        printf("   ERROR: comando no reconocido\n");
        printf("   Validos: SET_VEL:N|CINTA:ON|CINTA:OFF|RESET|STATUS|SERVO:N|\n");
        printf("            UMBRAL_ROJO:N|UMBRAL_VERDE:N|UMBRAL_AZUL:N|UMBRAL_FREC:N\n");
    }
}


/* BOTON FISICO DE RESET */
/* La ISR sólo levanta una bandera (con antirrebote por tiempo); el bucle
 * principal la revisa y dispara el comando como cualquier otro. */
static volatile bool s_boton_reset_pedido = false;

static void IRAM_ATTR boton_isr_handler(void *arg)
/*Lo de IRAM_ATTR es para que la función se almacene en memoria IRAM, que es de acceso rápido*/
{
    (void)arg;
    static int64_t s_ultimo_us = 0; /*guarda cuándo fue la última vez que se presiono el boton de manera valida*/
    int64_t ahora = esp_timer_get_time();
    if (ahora - s_ultimo_us < (int64_t)BOTON_DEBOUNCE_MS * 1000) return;
    s_ultimo_us = ahora;

    s_boton_reset_pedido = true;
}

static bool boton_reset_consumir_pedido(void)
{
    if (!s_boton_reset_pedido) return false;
    s_boton_reset_pedido = false;
    return true;
}

/* ESPERA CON SONDEO DE UART/BOTON */
static motor_supervisor_evento_t esperar_procesando_comandos(uint32_t ms)
{
    TickType_t fin  = xTaskGetTickCount() + pdMS_TO_TICKS(ms);
    TickType_t paso = pdMS_TO_TICKS(ENCODER_POLL_MS);
    char cmd_buf[UART_BUF];

    for (;;) { /*bucle infinito*/
        TickType_t ahora = xTaskGetTickCount();
        if (ahora >= fin) return SUP_OK;

        TickType_t restante = fin - ahora;
        vTaskDelay((restante < paso) ? restante : paso);

        if (uart_leer_linea(cmd_buf, sizeof(cmd_buf))) {
            procesar_comando(cmd_buf);
        }
        if (boton_reset_consumir_pedido()) {
            procesar_comando("BOTON_RESET");
        }

        motor_supervisor_evento_t ev = motor_supervisor_actualizar();
        if (ev != SUP_OK) return ev;
    }
}


static void manejar_fallo_motor(motor_supervisor_evento_t ev)
{
    /*apaga el motor y desarma el superviso*/
    motor_apagar(&cinta_on);
    motor_supervisor_desarmar();
    printf(">>> FALLO MOTOR: %s\n", motor_supervisor_evento_str(ev));
    uart_enviar_error(motor_supervisor_evento_str(ev), reintentos_motor, ENCODER_REINTENTOS_MAX);

    /*reintentable es true solo para fallos de arranque o detención del motor*/
    bool reintentable = (ev == SUP_FALLO_ARRANQUE || ev == SUP_FALLO_DETENIDO);
    if (reintentable && reintentos_motor < ENCODER_REINTENTOS_MAX) {
        reintentos_motor++;
        printf(">>> Reintento %d/%d tras cooldown...\n", reintentos_motor, ENCODER_REINTENTOS_MAX);
        esperar_procesando_comandos(COOLDOWN_MS); /* ya desarmado: no puede volver a fallar por movimiento */
        motor_encender(vel_cinta, &cinta_on);
        motor_supervisor_armar();
        estado = ESPERA;
    } else {
        estado = ERROR_MOTOR;
    }
}


/* UN PASO DE LA MAQUINA DE ESTADOS */
static void maquina_paso(void)
/*lee un posible comando UART, chequea el botón, y chequea la salud del supervisor*/
{
    char cmd_buf[UART_BUF];

    if (uart_leer_linea(cmd_buf, sizeof(cmd_buf))) {
        procesar_comando(cmd_buf);
    }
    if (boton_reset_consumir_pedido()) {
        procesar_comando("BOTON_RESET");
    }

    motor_supervisor_evento_t sup_ev = motor_supervisor_actualizar();
    if (sup_ev != SUP_OK && estado != ERROR_MOTOR) { /*evita entrar en un bucle de manejar el mismo fallo una y otra vez si el sistema ya está trabado en ERROR_MOTOR*/
        manejar_fallo_motor(sup_ev);
        return;
    }

    switch (estado) {

        case ESPERA: {
            float dist = hcsr04_medir_cm_mediana();
            if (dist > 0.0f) {
                printf("ESPERA | %.1f cm\n", dist);
            }

            if (deteccion_actualizar(dist) && cinta_on) {
                printf(">>> Pieza detectada - DETECCION\n");
                motor_apagar(&cinta_on);
                motor_supervisor_desarmar();

                motor_supervisor_evento_t ev = esperar_procesando_comandos(150);
                if (ev != SUP_OK) { manejar_fallo_motor(ev); break; }
                estado = DETECCION;
            }

            {
                motor_supervisor_evento_t ev = esperar_procesando_comandos(INTERVALO_SONAR);
                if (ev != SUP_OK) { manejar_fallo_motor(ev); break; }
            }
            break;
        }

        case DETECCION: {
            printf("DETECCION | Leyendo color...\n");
            const char *c = tcs3200_leer_color(&duty_actual);
            strncpy(color_actual, c, sizeof(color_actual) - 1);
            color_actual[sizeof(color_actual) - 1] = '\0';
            printf(">>> Color: %s\n", color_actual);

            if (strcmp(color_actual, "SIN OBJETO") == 0 ||
                strcmp(color_actual, "INDEFINIDO") == 0) {
                printf(">>> No reconocido - expulsando pieza en reversa\n");

                motor_reversa(REVERSA_MS, &cinta_on);
                motor_supervisor_evento_t ev = esperar_procesando_comandos(COOLDOWN_MS);
                if (ev != SUP_OK) { manejar_fallo_motor(ev); break; }

                motor_encender(vel_cinta, &cinta_on);
                motor_supervisor_armar();
                estado = ESPERA;
            } else {
                if      (strcmp(color_actual, "ROJO")  == 0) cnt_rojo++;
                else if (strcmp(color_actual, "VERDE") == 0) cnt_verde++;
                else if (strcmp(color_actual, "AZUL")  == 0) cnt_azul++;
                estado = CLASIFICACION;
            }
            break;
        }

        case CLASIFICACION: {

            if (duty_actual != duty_servo_pos) {
                printf("CLASIFICACION | Servo -> %s\n", color_actual);
                servo_mover(duty_actual);
                duty_servo_pos = duty_actual;
            } else {
                printf("CLASIFICACION | Servo ya en posicion (%s)\n", color_actual);
            }

            motor_encender(vel_cinta, &cinta_on);
            motor_supervisor_armar();
            printf(">>> Cinta reactivada\n");

            motor_supervisor_evento_t ev = esperar_procesando_comandos(ESPERA_PIEZA_MS);
            if (ev != SUP_OK) { manejar_fallo_motor(ev); break; }
            estado = RESET_SERVO;
            break;
        }

        case RESET_SERVO: {

            uart_enviar_reporte(color_actual,
                cnt_rojo, cnt_verde, cnt_azul,
                vel_cinta, cinta_on);
            printf(">>> Cooldown...\n");
            motor_supervisor_evento_t ev = esperar_procesando_comandos(COOLDOWN_MS);
            if (ev != SUP_OK) { manejar_fallo_motor(ev); break; }
            printf(">>> ESPERA (servo se mantiene en %s)\n", color_actual);
            printf("------------------------------------------------\n");
            reintentos_motor = 0;
            estado = ESPERA;
            break;
        }

        case ERROR_MOTOR: {

            motor_supervisor_evento_t ev = esperar_procesando_comandos(INTERVALO_SONAR);
            (void)ev;
            break;
        }
    }
}

/* APP_MAIN */
void app_main(void)
{
    uart_inicio();
    hcsr04_inicio();
    tcs3200_inicio();
    servo_inicio();
    as5600_inicio();
    if (!as5600_verificar_comm()) {
        printf("AS5600: ERROR de comunicacion al arrancar\n");
    }
    vTaskDelay(pdMS_TO_TICKS(200));
    motor_inicio();

    printf("================================================\n");
    printf("   CINTA CLASIFICADORA v1.1 - ESP-32S\n");
    printf("   HC-SR04 + TCS3200 + Servo + Motor + UART\n");
    printf("================================================\n");
    printf("Comandos: SET_VEL:N | CINTA:ON/OFF | RESET | STATUS | SERVO:N\n");
    printf("          UMBRAL_ROJO:N | UMBRAL_VERDE:N | UMBRAL_AZUL:N | UMBRAL_FREC:N\n");
    printf("Boton fisico en GPIO%d: fuerza ESPERA desde cualquier estado\n", PIN_BOTON_RESET);
    printf("------------------------------------------------\n");

    /* Barrido inicial del servo */
    printf("Barrido inicial del servo...\n");
    ledc_set_duty(LEDC_LOW_SPEED_MODE, SERVO_CANAL, SERVO_CENTRO);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, SERVO_CANAL);
    vTaskDelay(pdMS_TO_TICKS(700));
    ledc_set_duty(LEDC_LOW_SPEED_MODE, SERVO_CANAL, SERVO_ROJO);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, SERVO_CANAL);
    vTaskDelay(pdMS_TO_TICKS(700));
    printf("   -> 0 grados\n");
    ledc_set_duty(LEDC_LOW_SPEED_MODE, SERVO_CANAL, SERVO_AZUL);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, SERVO_CANAL);
    vTaskDelay(pdMS_TO_TICKS(700));
    printf("   -> 180 grados\n");
    ledc_set_duty(LEDC_LOW_SPEED_MODE, SERVO_CANAL, SERVO_CENTRO);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, SERVO_CANAL);
    vTaskDelay(pdMS_TO_TICKS(700));
    printf("   -> centro OK\n");
    printf("------------------------------------------------\n");

    cinta_on = false; /*arranca con motor apagado*/
    printf("Sistema listo - Estado: ESPERA (motor detenido, diagnostico I2C)\n");
    printf("------------------------------------------------\n");

    gpio_set_direction(PIN_BOTON_RESET, GPIO_MODE_INPUT);
    gpio_set_pull_mode(PIN_BOTON_RESET, GPIO_PULLUP_ONLY);
    gpio_set_intr_type(PIN_BOTON_RESET, GPIO_INTR_NEGEDGE);
    esp_err_t err_isr = gpio_install_isr_service(0);
    if (err_isr != ESP_OK && err_isr != ESP_ERR_INVALID_STATE) {
        printf("ERROR: gpio_install_isr_service fallo (%d)\n", err_isr);
    }
    gpio_isr_handler_add(PIN_BOTON_RESET, boton_isr_handler, NULL);
    gpio_intr_enable(PIN_BOTON_RESET);

    /* Bucle principal único (superloop): sondea UART/boton y avanza la
     * máquina de estados. No hace falta más de una tarea para esto. */
    for (;;) { /*bucle infinito de maquina de estados*/
        maquina_paso();
    }
}
