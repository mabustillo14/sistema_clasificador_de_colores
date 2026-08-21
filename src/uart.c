#include "uart.h"
#include "config.h"
#include "driver/uart.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static char rx_buf[UART_BUF];
static int  rx_pos = 0;

void uart_inicio(void)
{
    uart_config_t cfg = {
        .baud_rate  = UART_BAUD,
        .data_bits  = UART_DATA_8_BITS,
        .parity     = UART_PARITY_DISABLE,
        .stop_bits  = UART_STOP_BITS_1,
        .flow_ctrl  = UART_HW_FLOWCTRL_DISABLE,
    };
    uart_param_config(UART_PORT, &cfg);
    uart_set_pin(UART_PORT, UART_TX_PIN, UART_RX_PIN,
                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    uart_driver_install(UART_PORT, UART_BUF * 2, 0, 0, NULL, 0);
}

void uart_enviar_reporte(const char *color, uint32_t cr,
                         uint32_t cv, uint32_t ca,
                         uint8_t vel, bool cinta_on)
{
    printf("COLOR:%s,CNT_R:%lu,CNT_V:%lu,CNT_A:%lu,VEL:%d,EST:%s\n",
           color,
           (unsigned long)cr, (unsigned long)cv, (unsigned long)ca,
           vel, cinta_on ? "ON" : "OFF");
}

void uart_enviar_status(uint32_t cr, uint32_t cv, uint32_t ca,
                        uint8_t vel, bool cinta_on, int estado)
{
    /* estado: ver enum estado_t en main.c (ESPERA=0 .. ERROR_MOTOR=4). */
    const char *estado_str = "OCUPADO";
    if (estado == 0) estado_str = "ESPERA";
    else if (estado == 4) estado_str = "ERROR_MOTOR";

    printf("--- STATUS ---\n");
    printf("CNT_R:%lu | CNT_V:%lu | CNT_A:%lu | TOTAL:%lu\n",
           (unsigned long)cr, (unsigned long)cv, (unsigned long)ca,
           (unsigned long)(cr + cv + ca));
    printf("VEL:%d | CINTA:%s | ESTADO:%s\n",
           vel, cinta_on ? "ON" : "OFF", estado_str);
    printf("--------------\n");
}

void uart_enviar_error(const char *motivo, uint8_t reintento, uint8_t reintentos_max)
{
    printf("ERROR_MOTOR:%s,REINTENTO:%d/%d\n", motivo, reintento, reintentos_max);
}

bool uart_leer_linea(char *buf, int max)
{
    uint8_t c;
    while (uart_read_bytes(UART_PORT, &c, 1, 0) > 0) {
        if (c == '\r') continue;
        if (c == '\n') {
            if (rx_pos > 0) {
                rx_buf[rx_pos] = '\0';
                rx_pos = 0;
                strncpy(buf, rx_buf, max - 1);
                buf[max - 1] = '\0';
                return true;
            }
        } else if (rx_pos < UART_BUF - 1) {
            rx_buf[rx_pos++] = (char)c;
        }
    }
    return false;
}