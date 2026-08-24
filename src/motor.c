#include "motor.h"
#include "config.h"
#include "driver/ledc.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdio.h>

static bool canal_motor_listo = false; /*evita configurar el canal PWM dos veces.*/

void motor_iniciar_canal(void)
{
    if (canal_motor_listo) return;

    ledc_timer_config_t t = {
        .speed_mode      = LEDC_LOW_SPEED_MODE,
        .timer_num       = MOTOR_TIMER,
        .duty_resolution = MOTOR_BITS, /*Resolucion de 8 bits de 0-255, no hace falta tanta resolución*/
        .freq_hz         = MOTOR_FREQ,
        .clk_cfg         = LEDC_AUTO_CLK, /*Selección automatica del clock en base a la frecuencia y resolución*/
    };
    ledc_timer_config(&t);

    ledc_channel_config_t c = {
        .gpio_num   = PIN_ENB,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel    = MOTOR_CANAL,
        .timer_sel  = MOTOR_TIMER,
        .duty       = 0, /*motor completamente detenido es el estado seguro por defecto*/
        .hpoint     = 0,
    };
    ledc_channel_config(&c);
    vTaskDelay(pdMS_TO_TICKS(10));

    canal_motor_listo = true;
}

void motor_inicio(void)
{
    gpio_set_direction(PIN_IN3, GPIO_MODE_OUTPUT);
    gpio_set_direction(PIN_IN4, GPIO_MODE_OUTPUT);
    motor_iniciar_canal();

    /*Forzar el estado de reposo al iniciar*/
    gpio_set_level(PIN_IN3, 0);
    gpio_set_level(PIN_IN4, 0);
    ledc_set_duty(LEDC_LOW_SPEED_MODE, MOTOR_CANAL, 0);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, MOTOR_CANAL);
}

void motor_encender(uint8_t vel, bool *cinta_on)
{
    gpio_set_level(PIN_IN3, 1);
    gpio_set_level(PIN_IN4, 0);

    /* Pulso de arranque a máximo duty para vencer la inercia */
    ledc_set_duty(LEDC_LOW_SPEED_MODE, MOTOR_CANAL, KICKSTART_DUTY);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, MOTOR_CANAL);
    vTaskDelay(pdMS_TO_TICKS(KICKSTART_MS));
    /*Esto es porque podría no tener suficiente torque para arrancar desde parado, y quedarse zumbando sin moverse*/

    /* Bajar al duty normal de trabajo una vez que ya está girando */
    ledc_set_duty(LEDC_LOW_SPEED_MODE, MOTOR_CANAL, vel);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, MOTOR_CANAL);

    if (cinta_on) *cinta_on = true; /*Si se obtuvo una direccion valida, se pone como True*/
    printf("   MOTOR -> ON | kick:%d durante %dms -> vel: %d/255\n",
           KICKSTART_DUTY, KICKSTART_MS, vel);
}

void motor_apagar(bool *cinta_on)
{
    /*Frenado por pines*/
    gpio_set_level(PIN_IN3, 0);
    gpio_set_level(PIN_IN4, 0);
    ledc_set_duty(LEDC_LOW_SPEED_MODE, MOTOR_CANAL, 0); /*redundancia de seguridad poner pwm a 0*/
    ledc_update_duty(LEDC_LOW_SPEED_MODE, MOTOR_CANAL);
    if (cinta_on) *cinta_on = false;
    printf("   MOTOR -> OFF\n");
}

void motor_reversa(uint32_t duracion_ms, bool *cinta_on)
/*Acá si se bloquea el loop para sacar el objeto no identificado y no mezclar*/
{
    if (cinta_on) *cinta_on = false; /*Detener la cinta*/

    /*Invertir el giro*/
    gpio_set_level(PIN_IN3, 0);
    gpio_set_level(PIN_IN4, 1);

    ledc_set_duty(LEDC_LOW_SPEED_MODE, MOTOR_CANAL, KICKSTART_DUTY);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, MOTOR_CANAL);
    printf("   MOTOR -> REVERSA | duty:%d durante %lums\n",
           KICKSTART_DUTY, (unsigned long)duracion_ms);
    vTaskDelay(pdMS_TO_TICKS(duracion_ms));

    ledc_set_duty(LEDC_LOW_SPEED_MODE, MOTOR_CANAL, 0);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, MOTOR_CANAL);
    gpio_set_level(PIN_IN3, 0);
    gpio_set_level(PIN_IN4, 0);
    printf("   MOTOR -> REVERSA fin - detenido\n");
}