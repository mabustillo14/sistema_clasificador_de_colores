#include "servo.h"
#include "config.h"
#include "driver/ledc.h" /*driver del periférico PWM que usa el ESP32*/
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h" /*necesarios para usar vTaskDelay*/
#include "freertos/task.h"
#include <stdio.h>

static bool canal_servo_listo = false; /*dice si el canal PWM ya fue configurado o no. La usamos para evitar configurar el mismo canal LEDC dos veces por error*/

/*El ancho del pulso en alto es lo que le dice al servo a qué ángulo moverse*/

void servo_iniciar_canal(void)
{
    if (canal_servo_listo) return; /*evita reconfigurar el hardware si ya se hizo*/

    /*timer del periférico LEDC*/
    ledc_timer_config_t t = {
        .speed_mode      = LEDC_LOW_SPEED_MODE,
        .timer_num       = SERVO_TIMER, /*qué timer de hardware usar. Acá usa uno distinto al del motor, para que no interfieran entre sí*/
        .duty_resolution = SERVO_BITS, /*resolución del duty cycle de 0 a 65535*/
        .freq_hz         = SERVO_FREQ,
        
        .clk_cfg         = LEDC_USE_APB_CLK, /*le dice al periférico qué fuente de reloj interno usar como base y se fuerza al APB*/
    };
    ledc_timer_config(&t); /*el generador de PWM por hardware del ESP32 con los valores del timer (	Frecuencia y resolución del PWM)*/

    /*Definicion del canal*/
    ledc_channel_config_t c = {
        .gpio_num   = PIN_SERVO, /*Pin donde esta conectado el servo*/
        .speed_mode = LEDC_LOW_SPEED_MODE, /*el grupo interno de hardware del periférico PWM a usar*/
        .channel    = SERVO_CANAL, /*Canal LEDC*/
        .timer_sel  = SERVO_TIMER,
        .duty       = SERVO_CENTRO, /*Comenzar en la posicion del centro*/
        .hpoint     = 0, /*el punto donde arranca el pulso en alto*/
    };
    ledc_channel_config(&c); /*define por dónde sale y con qué valor arranca el pwm (Pin físico y duty inicial)*/
    
    vTaskDelay(pdMS_TO_TICKS(10)); /*Delay para estabilizar el servo*/

    canal_servo_listo = true;
}

void servo_inicio(void)
{
    servo_iniciar_canal();

    /*forzar el duty al centro*/
    ledc_set_duty(LEDC_LOW_SPEED_MODE, SERVO_CANAL, SERVO_CENTRO);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, SERVO_CANAL);
}


void servo_mover(uint32_t duty)
/*Esta es la función que realmente mueve el servo a cualquier posición*/
{
    printf("   SERVO -> duty: %lu\n", (unsigned long)duty);

    ledc_set_duty(LEDC_LOW_SPEED_MODE, SERVO_CANAL, duty); /*Prepara el duty nuevo pero el pin todavía genera la señal vieja*/
    ledc_update_duty(LEDC_LOW_SPEED_MODE, SERVO_CANAL); /*a partir del próximo ciclo PWM, el pin empieza a generar la señal nueva, y el servo físico empieza a moverse hacia la posición pedida*/
    vTaskDelay(pdMS_TO_TICKS(ESPERA_SERVO_MS)); /*Esto es porque el servo físicamente tarda un tiempo en moverse de una posición a otra*/
}

void servo_centro(void)
{
    servo_mover(SERVO_CENTRO);
}