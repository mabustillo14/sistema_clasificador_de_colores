#include "hcsr04.h"
#include "hcsr04_filtro.h"
#include "config.h"
#include "driver/gpio.h" /*control de pines digitales e interrupciones GPIO*/
#include "esp_timer.h" /*añadir temporizadores de microsegundos de alta precisión*/
#include "esp_attr.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdio.h>


static volatile int64_t t_subida   = 0;
static volatile int64_t t_bajada   = 0;
static volatile bool    rise_listo = false;
static volatile bool    fall_listo = false;
/*El volatile le permite cambiar en cualquier momento, incluso si se llama desde una ISR*/

static void IRAM_ATTR hcsr04_echo_isr(void *arg)
/*IRAM_ATTR (parametro macro de ESP-IDF) fuerza a que el código de esta función se ubique en RAM interna (no en flash externa), porque las ISR necesitan ejecutarse con la menor latencia posible, y acceder a flash externa es más lento e impredecible en tiempo.*/
/*
 * ISR para manejar las interrupciones del pin ECHO del sensor HCSR04
 * Lo de IRAM_ATTR es específico de ESP32 y obliga a que el código de esta función viva en RAM interna (no en flash externa), porque las ISR tienen que ejecutarse rápido y sin depender de accesos a memoria más lentos.
 * Esta ISR se dispara en cualquier flanco del pin ECHO, tanto de subida como de bajada
 
 Cualquier cambio del pin, tanto de 0->1 y de 1->0
 */
{
    (void)arg; /*Se recibe el argumento pero no se utiliza*/
    int nivel = gpio_get_level(PIN_ECHO); /*lee el nivel lógico actual del pin (0 o 1)*/

    if (!rise_listo) { /*está esperando el flanco de subida (inicio del eco)*/
        if (nivel != 1) return; /*Si el nivel que leí no es 1 (alto), no me interesa -- flanco de bajada de un rebote previo: ignorar */
        
        esp_rom_delay_us(HCSR04_DEBOUNCE_US); /*espera un pequeño tiempo y vuelve a mirar el pin para ver si se mantuvo*/
        
        if (gpio_get_level(PIN_ECHO) != 1) return; /* no se sostuvo -> ringing */
        t_subida = esp_timer_get_time();
        rise_listo = true;
        return; /*Si ya capture la subida pero no la bajada , que se ocupe de la bajada*/
    }

    if (!fall_listo) { /*está esperando el flanco de bajada (fin del eco)*/
        if (nivel != 0) return;
        
        esp_rom_delay_us(HCSR04_DEBOUNCE_US);
        
        if (gpio_get_level(PIN_ECHO) != 0) return;
        t_bajada = esp_timer_get_time();
        fall_listo = true;
    }
}

void hcsr04_inicio(void)
{
    /*Configuracion de Pines*/
    gpio_set_direction(PIN_TRIG, GPIO_MODE_OUTPUT); /*Trig en bajo y como salida*/
    gpio_set_level(PIN_TRIG, 0);
    gpio_set_direction(PIN_ECHO, GPIO_MODE_INPUT); 
    /* Evita que el pin flote (y recoja ruido) en reposo */
    gpio_set_pull_mode(PIN_ECHO, GPIO_PULLDOWN_ONLY); /*Entrada con pull down*/

    esp_err_t err = gpio_install_isr_service(0); /*activar el sistema de interrupciones*/
    
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) { /*Validar si ya estaba instalado en otro modulo primero*/
        ESP_ERROR_CHECK(err);
    }

    gpio_set_intr_type(PIN_ECHO, GPIO_INTR_ANYEDGE); /*Generar una interrupcion ante cualquier flanco, subida o bajada*/
    gpio_isr_handler_add(PIN_ECHO, hcsr04_echo_isr, NULL); /*Si se genera la interrupcion, llamar a la funcion hcsr04_echo_isr*/
    /*El tercer valor es un puntero a datos que se pasarán a la función de manejo de interrupción, pero no lo usamos*/

    gpio_intr_disable(PIN_ECHO); /*deja la interrupción apagada tras configurarla*/
}

float hcsr04_medir_cm(void)
{
    /*Verificar que ECHO esté en bajo*/
    int64_t t_wait = esp_timer_get_time();
    while (gpio_get_level(PIN_ECHO) == 1) { /*Esperar a que ECHO esté en bajo*/
        if ((esp_timer_get_time() - t_wait) > 2000) break; /*si pasan más de 2ms esperando, sale igual con el break para no quedarse colgado ahí para siempre*/
    }

    /*reiniciar checklist*/
    rise_listo = false;
    fall_listo = false;

    /*Genera el pulso de disparo con TRIG en bajo 2us, en alto 10us (el que pide el datasheet del HC-SR04 para disparar una medición), y vuelve a bajo*/
    gpio_set_level(PIN_TRIG, 0);
    esp_rom_delay_us(2);
    gpio_set_level(PIN_TRIG, 1);
    esp_rom_delay_us(10);
    gpio_set_level(PIN_TRIG, 0);

    /*Tiempo de calibración*/
    esp_rom_delay_us(HCSR04_BLANKING_US); /*Esperar un tiempo para habilitar los ecos*/

    /*Habilitar la interrupción*/
    gpio_intr_enable(PIN_ECHO);

    /* Espera activa a que la ISR marque el flanco de bajada (con timeout). */
    int64_t t_inicio_espera = esp_timer_get_time();
    while (!fall_listo) {
        if ((esp_timer_get_time() - t_inicio_espera) > HCSR04_TIMEOUT_US) break; /*Sino es asi, espera un tiempo máximo razonable de espera de eco*/
    }

    /*Deshabilitar la interrupción*/
    gpio_intr_disable(PIN_ECHO);

    if (!rise_listo || !fall_listo) { /*Requisito es haber capturado ambos flancos*/
        return -1.0f;
    }

    /*Calcular la distancia*/
    int64_t dur = t_bajada - t_subida;
    return (float)dur * 0.0343f / 2.0f; /*El /2 es porque el tiempo medido es ida+vuelta, y a la velocidad del sonido hay que dividirla también*/
}

float hcsr04_medir_cm_mediana(void)
{
    float muestras[HCSR04_MEDIANA_N]; /*Lista de muestras seguidas*/

    for (int i = 0; i < HCSR04_MEDIANA_N; i++) {
        muestras[i] = hcsr04_medir_cm();
        if (i < HCSR04_MEDIANA_N - 1) {
            vTaskDelay(pdMS_TO_TICKS(HCSR04_MEDIANA_GAP_MS)); /*Pausa entre cada medición */
            /*Pausa esta tarea durante tal cantidad de tiempo, y mientras tanto dejá que el procesador haga otras cosas (u otras tareas) si las hay*/
            /*pdMS_TO_TICKS(200) convierte "200 milisegundos" a la unidad interna de tiempo que usa FreeRTOS (los ticks)*/
        }
    }

    /*Mostrar las muestras crudas*/
    printf("HCSR04 crudas:");
    for (int i = 0; i < HCSR04_MEDIANA_N; i++) {
        printf(" %.1f", muestras[i]);
    }
    printf("\n");

    /*el #if es una instrucción para el preprocesador, que actúa antes de compilar, no mientras el programa corre*/
#if HCSR04_FILTRO_USAR_MODA
    return filtro_moda(muestras, HCSR04_MEDIANA_N, HCSR04_MODA_TOLERANCIA_CM);
#else
    return filtro_mediana(muestras, HCSR04_MEDIANA_N);
#endif
}