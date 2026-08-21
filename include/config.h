#ifndef CONFIG_H
#define CONFIG_H

#include "driver/gpio.h"
#include "driver/ledc.h"
#include "driver/uart.h"
#include "driver/i2c_master.h"

/* PINES TCS3200 */
#define PIN_S0      16
#define PIN_S1      17
#define PIN_S2      18
#define PIN_S3      19
#define PIN_OUT     23

/* PINES HC-SR04 */
#define PIN_TRIG    25
#define PIN_ECHO    26

/* PINES SERVO */
#define PIN_SERVO    22
#define SERVO_CANAL  LEDC_CHANNEL_0
#define SERVO_TIMER  LEDC_TIMER_0
#define SERVO_FREQ   50
#define SERVO_BITS   LEDC_TIMER_16_BIT
#define SERVO_MIN    3277

#define SERVO_MED    5800
#define SERVO_MAX    8200
#define SERVO_ROJO   SERVO_MED /*4915*/
#define SERVO_VERDE  SERVO_MAX
#define SERVO_AZUL   SERVO_MIN
#define SERVO_CENTRO SERVO_MED

/*PINES MOTOR DC / L298N */
#define PIN_ENB      32
#define PIN_IN3      33

#define PIN_IN4      14
#define MOTOR_CANAL  LEDC_CHANNEL_1
#define MOTOR_TIMER  LEDC_TIMER_1
#define MOTOR_FREQ   5000
#define MOTOR_BITS   LEDC_TIMER_8_BIT
#define VEL_CINTA_DEFAULT  200

#define KICKSTART_DUTY     255
#define KICKSTART_MS       200

/* UART */
#define UART_PORT    UART_NUM_0
#define UART_TX_PIN  1
#define UART_RX_PIN  3
#define UART_BAUD    115200
#define UART_BUF     256


#define PIN_BOTON_RESET     13
#define BOTON_DEBOUNCE_MS   30

/* PINES AS5600 (I2C) */

#define PIN_I2C_SDA            21
#define PIN_I2C_SCL            27
#define AS5600_I2C_PORT        I2C_NUM_0
#define AS5600_I2C_ADDR        0x36

#define AS5600_I2C_FREQ_HZ     100000
#define AS5600_I2C_TIMEOUT_MS  50

/* PARÁMETROS DEL SISTEMA */
#define VENTANA_MS       100

#define UMBRAL_CM       7.5

#define LIMITE_TEORICO_CM 14.8

#define INTERVALO_SONAR  20

#define CONFIRMACIONES_DETECCION 1

#define HCSR04_TIMEOUT_US 6000

#define HCSR04_DEBOUNCE_US 40

#define HCSR04_BLANKING_US 250

#define HCSR04_MEDIANA_N 7

#define HCSR04_MEDIANA_GAP_MS 10

#define HCSR04_FILTRO_USAR_MODA 0

#define HCSR04_MODA_TOLERANCIA_CM 1.0f
#define ESPERA_SERVO_MS  700
#define ESPERA_PIEZA_MS  400
#define COOLDOWN_MS      1500

#define REVERSA_MS       800

#define ENCODER_POLL_MS  INTERVALO_SONAR

#define ENCODER_DELTA_MIN_DEG  1.0f
#define ENCODER_MUESTRAS_RAFAGA  6

#define ENCODER_MUESTRAS_CONFIRMACION_MIN  3

#define ENCODER_GRACIA_ARRANQUE_MS  300

#define ENCODER_TIMEOUT_ARRANQUE_MS  1000

#define ENCODER_TIMEOUT_SIN_MOVIMIENTO_MS  600

#define ENCODER_I2C_FALLOS_MAX  5

#define ENCODER_INVALIDAS_MAX  5
#define ENCODER_CONGELADO_MAX_MUESTRAS  500
#define ENCODER_IDLE_HEALTH_CHECK_MS  2000
#define ENCODER_REINTENTOS_MAX  2

/* UMBRALES DE COLOR (%) calibrados con datos reales  */
#define UMBRAL_ROJO      37.0f /*37.0f%*/
#define UMBRAL_VERDE     30.0f
#define UMBRAL_AZUL      30.0f
#define UMBRAL_FREC_MIN  300

#endif /* CONFIG_H */