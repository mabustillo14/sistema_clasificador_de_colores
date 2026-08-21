#ifndef UART_H
#define UART_H
#include <stdint.h>
#include <stdbool.h>
void uart_inicio(void);
void uart_enviar_reporte(const char *color, uint32_t cr,
                         uint32_t cv, uint32_t ca,
                         uint8_t vel, bool cinta_on);
void uart_enviar_status(uint32_t cr, uint32_t cv, uint32_t ca,
                        uint8_t vel, bool cinta_on, int estado);
void uart_enviar_error(const char *motivo, uint8_t reintento, uint8_t reintentos_max);
bool uart_leer_linea(char *buf, int max);
#endif