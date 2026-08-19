#ifndef MOTOR_H
#define MOTOR_H
#include <stdint.h>
#include <stdbool.h>
void motor_iniciar_canal(void); /*iniciar el canal PWM*/
void motor_inicio(void); /*iniciar el motor (pines + canal)*/
void motor_encender(uint8_t vel, bool *cinta_on); /*encender*/
void motor_apagar(bool *cinta_on); /*apagar*/
void motor_reversa(uint32_t duracion_ms, bool *cinta_on); /*poner motor en reversa*/
#endif