#ifndef CONFIG_H
#define CONFIG_H

#include "driver/gpio.h"
#include "driver/ledc.h"
#include "driver/uart.h"
#include "driver/i2c_master.h"

/* PINES TCS3200 */
/*GPIO de uso general válidos*/
#define PIN_S0      16
#define PIN_S1      17
#define PIN_S2      18
#define PIN_S3      19
#define PIN_OUT     23

/* PINES HC-SR04 */
#define PIN_TRIG    25 /*Salida del Eco*/
#define PIN_ECHO    26 /*Entrada del Eco*/

/* PINES SERVO */
#define PIN_SERVO    22
#define SERVO_CANAL  LEDC_CHANNEL_0
#define SERVO_TIMER  LEDC_TIMER_0
#define SERVO_FREQ   50 /*50 pulsos por segundo, período de 20ms*/
#define SERVO_BITS   LEDC_TIMER_16_BIT
/* Parámetros del servo experimentalmente*/
#define SERVO_MIN    3277
#define SERVO_MED    5800
#define SERVO_MAX    8200

#define SERVO_ROJO   SERVO_MED /*4915*/
#define SERVO_VERDE  SERVO_MAX
#define SERVO_AZUL   SERVO_MIN
#define SERVO_CENTRO SERVO_MED

/*PINES MOTOR DC / L298N */
#define PIN_ENB      32 /*Pin de velocidad PWM*/
#define PIN_IN3      33
#define PIN_IN4      14
#define MOTOR_CANAL  LEDC_CHANNEL_1
#define MOTOR_TIMER  LEDC_TIMER_1
#define MOTOR_FREQ   5000
#define MOTOR_BITS   LEDC_TIMER_8_BIT
#define VEL_CINTA_DEFAULT  200

#define KICKSTART_DUTY     255 /*potencia de arranque*/
#define KICKSTART_MS       200 /*duracion para vencer la fricción estática*/

/* UART */
#define UART_PORT    UART_NUM_0
#define UART_TX_PIN  1
#define UART_RX_PIN  3
#define UART_BAUD    115200
#define UART_BUF     256

#define PIN_BOTON_RESET     13
#define BOTON_DEBOUNCE_MS   30

/* PINES AS5600 (I2C) */
#define PIN_I2C_SDA            21 /*Donde viajan los datos*/
#define PIN_I2C_SCL            27 /*Donde viaja el reloj*/
#define AS5600_I2C_PORT        I2C_NUM_0 /*controlador I2C del ESP32*/
#define AS5600_I2C_ADDR        0x36 /*Direccion que proviene del datasheet*/

#define AS5600_I2C_FREQ_HZ     100000
#define AS5600_I2C_TIMEOUT_MS  50

/* PARÁMETROS DEL SISTEMA */

/* -- Detección --*/

#define UMBRAL_CM       7.5 /*distancia bajo la cual se considera "hay pieza"*/

#define LIMITE_TEORICO_CM 14.8

#define INTERVALO_SONAR  20 /*intervalo de muestreo del sensor ultrasónico*/

#define CONFIRMACIONES_DETECCION 1 /*cuántas confirmaciones seguidas hacen falta*/

#define HCSR04_TIMEOUT_US 6000 /*timeout esperando el eco*/

#define HCSR04_DEBOUNCE_US 40 /*antirrebote en la ISR del eco*/

#define HCSR04_BLANKING_US 250 /*tiempo de "silencio" tras el pulso TRIG*/

#define HCSR04_MEDIANA_N 7 /*cantidad de muestras para el filtro*/

#define HCSR04_MEDIANA_GAP_MS 10 /*pausa entre muestras*/

#define HCSR04_FILTRO_USAR_MODA 0 /*0=mediana, 1=moda (selección por preprocesador)*/

#define HCSR04_MODA_TOLERANCIA_CM 1.0f

/*-- Maquina de Estados --*/
#define ESPERA_SERVO_MS  700 /*tiempo que tarda el servo en moverse*/
#define ESPERA_PIEZA_MS  400 /*tiempo que tarda la pieza en caer tras posicionar el servo*/
#define COOLDOWN_MS      1500 /*pausa de enfriamiento entre ciclos*/

#define REVERSA_MS       800 /*duración del movimiento de expulsión en reversa*/

/*-- Encoder -- */
#define ENCODER_POLL_MS  INTERVALO_SONAR

#define ENCODER_DELTA_MIN_DEG  1.0f /*mínimo giro para considerar movimiento*/
#define ENCODER_MUESTRAS_RAFAGA  6 /*lecturas por ráfaga*/
#define ENCODER_MUESTRAS_CONFIRMACION_MIN  3 /*ráfagas seguidas para confirmar arranque*/

#define ENCODER_GRACIA_ARRANQUE_MS  300 /*período sin exigir movimiento*/
#define ENCODER_TIMEOUT_ARRANQUE_MS  1000 /*tiempo máximo para confirmar arranque*/
#define ENCODER_TIMEOUT_SIN_MOVIMIENTO_MS  600 /*tiempo máximo sin movimiento en marcha*/

#define ENCODER_I2C_FALLOS_MAX  5 /*fallos I2C seguidos antes de declarar falla*/

#define ENCODER_INVALIDAS_MAX  5 /*lecturas de imán inválido seguidas*/
#define ENCODER_CONGELADO_MAX_MUESTRAS  500 /*lecturas idénticas seguidas*/
#define ENCODER_IDLE_HEALTH_CHECK_MS  2000 /*chequeo de salud con motor apagado*/
#define ENCODER_REINTENTOS_MAX  2 /*reintentos de arranque tras fallo*/


/*-- TCS3200 --*/
#define VENTANA_MS       100 /*ventana de conteo de pulsos por canal*/

/* UMBRALES DE COLOR (%) calibrados con datos reales  */
#define UMBRAL_ROJO      37.0f /*37.0f%*/
#define UMBRAL_VERDE     30.0f
#define UMBRAL_AZUL      30.0f
#define UMBRAL_FREC_MIN  300

#endif /* CONFIG_H */