#include "tcs3200.h"
#include "config.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_attr.h"
#include <stdio.h>

/*
Según a qué luz esté expuesto, genera en su pin OUT una onda cuadrada cuya frecuencia es proporcional a la intensidad de luz que pasa por el filtro seleccionado. 
Más luz de ese color -> pulsos más rápidos (mayor frecuencia). 
Menos luz -> pulsos más lentos.

Para activar los filtros se usa S2 y S3

Para cada color, selecciono el filtro correspondiente con S2/S3, cuento cuántos pulsos aparecen en una ventana de tiempo fija, y esa cantidad me da la frecuencia (y por lo tanto la intensidad de ese color)
*/

static volatile uint32_t contador_pulsos = 0;
static bool isr_instalado = false;


static float    s_umbral_rojo     = UMBRAL_ROJO;
static float    s_umbral_verde    = UMBRAL_VERDE;
static float    s_umbral_azul     = UMBRAL_AZUL;
static uint32_t s_umbral_frec_min = UMBRAL_FREC_MIN;

/*Si hay un cambio del umbral por UART, acá se actualiza*/
void tcs3200_set_umbral_rojo(float pct)          { s_umbral_rojo = pct; }
void tcs3200_set_umbral_verde(float pct)         { s_umbral_verde = pct; }
void tcs3200_set_umbral_azul(float pct)          { s_umbral_azul = pct; }
void tcs3200_set_umbral_frec_min(uint32_t frec)  { s_umbral_frec_min = frec; }

static void IRAM_ATTR isr_pulso(void *arg)
/*El IRAM_ATTR fuerza a que el código de esta función se ubique en RAM interna*/
/*Se necesita contar cuántos pulsos ocurrieron durante una ventana de tiempo fija*/
{
    (void)arg; /*Se recibe el argumento pero no se utiliza*/
    contador_pulsos++;
}

void tcs3200_inicio(void)
{
    gpio_set_direction(PIN_S0, GPIO_MODE_OUTPUT);
    gpio_set_direction(PIN_S1, GPIO_MODE_OUTPUT);
    gpio_set_direction(PIN_S2, GPIO_MODE_OUTPUT);
    gpio_set_direction(PIN_S3, GPIO_MODE_OUTPUT);

    /*Definir escala de medición mediante los pines S0 y S1*/
    gpio_set_level(PIN_S0, 1);  /* Escala 20% */
    gpio_set_level(PIN_S1, 0);

    gpio_set_direction(PIN_OUT, GPIO_MODE_INPUT);
    gpio_set_intr_type(PIN_OUT, GPIO_INTR_POSEDGE); /*acá solo interesa el flanco de subida (posedge). porque cada flanco de subida = un pulso completo para conta*/

    if (!isr_instalado) { /*Evita instalar la ISR más de una vez -- HCSR04 lo usa tambien*/
        gpio_install_isr_service(0);
        isr_instalado = true;
    }

    /*Ante una interrupción se llama a la función isr_pulso*/
    gpio_isr_handler_add(PIN_OUT, isr_pulso, NULL);
    gpio_intr_disable(PIN_OUT);
}

uint32_t tcs3200_leer_frecuencia(int s2, int s3)
/*Mide 1 solo canal de color*/
{
    gpio_set_level(PIN_S2, s2);
    gpio_set_level(PIN_S3, s3);
    vTaskDelay(pdMS_TO_TICKS(10)); /*Un delay para que el sensor se adapte a la nueva configuración*/

    contador_pulsos = 0;
    gpio_intr_enable(PIN_OUT); /*Habilitar interrupción*/
    vTaskDelay(pdMS_TO_TICKS(VENTANA_MS)); /*Ventana de medicion de pulsos*/
    gpio_intr_disable(PIN_OUT);

    return contador_pulsos * (1000 / VENTANA_MS); /*pulsos por segundo - conversion a Hz*/
}

const char* tcs3200_leer_color(uint32_t *duty_servo)
/*Solo podemos devolver un color en el return, entonces para pasar el valor del servo se usa un puntero*/
{
    uint32_t r = tcs3200_leer_frecuencia(0, 0); /*Filtro Rojo*/
    uint32_t g = tcs3200_leer_frecuencia(1, 1); /*Filtro Verde*/
    uint32_t b = tcs3200_leer_frecuencia(0, 1); /*Filtro Azul*/
    uint32_t total = r + g + b;
    /*Este proceso dura cerca de 330 ms*/

    printf("   RAW  -> R:%lu | G:%lu | B:%lu\n",
           (unsigned long)r, (unsigned long)g, (unsigned long)b);

    if (total < s_umbral_frec_min) { /*Se pone un pie de luz reflejada porque significa que casi no hay luz reflejada llegando al sensor - probablemente no hay ningún objeto frente a el*/
        *duty_servo = SERVO_CENTRO;
        return "SIN OBJETO";
    }

    /*Normalizar los valores de frecuencia como porcentajes*/
    float rR = (float)r / total * 100.0f;
    float rG = (float)g / total * 100.0f;
    float rB = (float)b / total * 100.0f;
    printf("   NORM -> R:%.1f%% G:%.1f%% B:%.1f%%\n", rR, rG, rB);

    /* Se clasifica por el canal DOMINANTE (mayor % normalizado), */
    if      (rR >= rG && rR >= rB && rR > s_umbral_rojo)  { *duty_servo = SERVO_ROJO;  return "ROJO";  }
    else if (rG >= rR && rG >= rB && rG > s_umbral_verde) { *duty_servo = SERVO_VERDE; return "VERDE"; }
    else if (rB >= rR && rB >= rG && rB > s_umbral_azul)  { *duty_servo = SERVO_AZUL;  return "AZUL";  }
    /*Se clasifica con el canal dominante y ademas que supere el umbral minimo de confianza (evita clasificar colores dudosos)*/
    /*Si ningún color cumple ambas condiciones, cae al final: INDEFINIDO el servo queda centrado*/

    *duty_servo = SERVO_CENTRO;
    return "INDEFINIDO";
}