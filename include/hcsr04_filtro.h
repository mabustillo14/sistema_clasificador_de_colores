#ifndef HCSR04_FILTRO_H
#define HCSR04_FILTRO_H

float filtro_mediana(float *muestras, int n);

float filtro_moda(float *muestras, int n, float tolerancia_cm);

#endif
