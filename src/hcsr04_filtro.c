#include "hcsr04_filtro.h"
#include <math.h>

/*Funciones matematicas para el calculo de distancias*/
float filtro_mediana(float *muestras, int n)
/*ordenar y tomar el del medio*/
{
    float copia[n];
    for (int i = 0; i < n; i++) copia[i] = muestras[i]; /* Se copia para no modificar los datos originales*/

    /*Un bucle de bubble sort*/
    for (int i = 0; i < n - 1; i++) {
        for (int j = 0; j < n - 1 - i; j++) {
            if (copia[j] > copia[j + 1]) {
                float tmp = copia[j];
                copia[j] = copia[j + 1];
                copia[j + 1] = tmp;
            }
        }
    }

    return copia[n / 2];
}

float filtro_moda(float *muestras, int n, float tolerancia_cm)
/*buscar el grupo más numeroso de valores similares*/
{
    int   mejor_conteo = 0;
    float mejor_suma    = 0.0f;

    /*Conteo de muestras en grupos similares*/
    for (int i = 0; i < n; i++) {
        int   conteo = 0;
        float suma   = 0.0f;
        for (int j = 0; j < n; j++) {
            if (fabsf(muestras[j] - muestras[i]) <= tolerancia_cm) {
                conteo++;
                suma += muestras[j];
            }
        }

        if (conteo > mejor_conteo) {
            mejor_conteo = conteo;
            mejor_suma   = suma;
        } else if (conteo == mejor_conteo && conteo > 0) {
            float promedio_actual = suma / (float)conteo;
            float promedio_mejor  = mejor_suma / (float)mejor_conteo;
            if (promedio_actual < promedio_mejor) {
                mejor_suma = suma;
                /* mejor_conteo ya es igual, no hace falta reasignarlo */
            }
        }
    }

    return mejor_conteo > 0 ? mejor_suma / (float)mejor_conteo : -1.0f;
}
