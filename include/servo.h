#ifndef SERVO_H
#define SERVO_H
#include <stdint.h>
void servo_iniciar_canal(void); /*iniciar el canal PWM*/
void servo_inicio(void); /*iniciar (poner en posición inicial)*/
void servo_mover(uint32_t duty); /*mover a un duty específico*/
void servo_centro(void); /*Poner al centro*/
#endif