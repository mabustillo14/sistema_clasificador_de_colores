# Cinta Clasificadora de Color
Sistema embebido sobre **ESP32** (framework **ESP-IDF**, proyecto **PlatformIO**) que detecta piezas sobre una cinta transportadora, identifica su color y las clasifica moviendo un servo, con supervisión activa del motor mediante un encoder magnético. Incluye además una interfaz de escritorio en **Python + Gradio** para monitorear el sistema y enviar comandos por UART.

---

## Índice

- [Descripción general](#descripción-general)
- [Hardware utilizado](#hardware-utilizado)
- [Conexionado de pines](#conexionado-de-pines)
- [Arquitectura del firmware](#arquitectura-del-firmware)
- [Máquina de estados principal](#máquina-de-estados-principal)
- [Supervisor de motor](#supervisor-de-motor)
- [Estructura del código](#estructura-del-código)
- [Protocolo de comandos UART](#protocolo-de-comandos-uart)
- [Compilación y flasheo (ESP-IDF / PlatformIO)](#compilación-y-flasheo-esp-idf--platformio)
- [Interfaz de monitoreo (Gradio)](#interfaz-de-monitoreo-gradio)
- [Parámetros configurables](#parámetros-configurables)

---

## Descripción general

La cinta avanza piezas de colores hasta un punto de detección. El flujo completo es:

1. Un **HC-SR04** mide distancia de forma continua para detectar cuándo pasa un objeto.
2. Confirmada la detección, la cinta se detiene y un **TCS3200** mide el color dominante (rojo, verde o azul).
3. Un **servo** mueve una compuerta/guía a la posición correspondiente al color detectado.
4. La cinta se reactiva para expulsar la pieza clasificada y vuelve a esperar la próxima.
5. Un **AS5600** (encoder magnético) sobre el eje del motor permite a un **supervisor de software** verificar en todo momento que el motor realmente esté girando cuando debería, y detectar fallos de arranque, atascos o pérdida de comunicación con el encoder.
6. Todo el sistema se controla y reporta por **UART**, con una interfaz gráfica en Python para uso manual y calibración.

---

## Hardware utilizado

| Componente | Función |
|---|---|
| ESP32 | Microcontrolador principal |
| HC-SR04 | Sensor ultrasónico de distancia (detección de pieza) |
| TCS3200 | Sensor de color (filtro RGB por frecuencia de pulsos) |
| Servo (PWM) | Posiciona la guía de clasificación según el color |
| Motor DC + puente H (L298N) | Tracciona la cinta |
| AS5600 | Encoder magnético (I2C) sobre el eje del motor, para supervisar el movimiento |
| Pulsador físico | Reset manual del sistema desde cualquier estado |

---

## Conexionado de pines

Definido en `config.h`.

**TCS3200**

| Señal | GPIO |
|---|---|
| S0 | 16 |
| S1 | 17 |
| S2 | 18 |
| S3 | 19 |
| OUT | 23 |

**HC-SR04**

| Señal | GPIO |
|---|---|
| TRIG | 25 |
| ECHO | 26 |

**Servo**

| Señal | GPIO |
|---|---|
| Señal PWM | 22 |

Canal LEDC 0, timer LEDC 0, 50 Hz, resolución de 16 bits.

**Motor DC / L298N**

| Señal | GPIO |
|---|---|
| ENB (PWM) | 32 |
| IN3 | 33 |
| IN4 | 14 |

Canal LEDC 1, timer LEDC 1, 5 kHz, resolución de 8 bits.

**AS5600 (I2C)**

| Señal | GPIO |
|---|---|
| SDA | 21 |
| SCL | 27 |

Dirección I2C `0x36`, bus `I2C_NUM_0`, 100 kHz.

**UART**

| Señal | GPIO |
|---|---|
| TX | 1 |
| RX | 3 |

`UART_NUM_0`, 115200 baudios.

**Otros**

| Señal | GPIO |
|---|---|
| Pulsador de reset | 13 |

---

## Arquitectura del firmware

El proyecto sigue una arquitectura de **superloop** (bucle único, sin RTOS multitarea propia más allá de lo que usa internamente el driver de ESP-IDF): no hay tareas de FreeRTOS creadas por la aplicación, todo corre secuencialmente en `app_main()`, con lecturas de sensores no bloqueantes o de corta duración y esperas activas con timeout.

Cada módulo de hardware está aislado en su propio par `.c`/`.h`:

- **`hcsr04` / `hcsr04_filtro`**: manejo del sensor ultrasónico por interrupción (ISR en ambos flancos del pin ECHO) y filtrado estadístico (mediana o moda) sobre varias muestras para descartar lecturas erráticas.
- **`tcs3200`**: lectura de frecuencia de pulsos por canal de color (mediante ISR por flanco de subida) y clasificación del color dominante contra umbrales configurables.
- **`servo`**: control de posición vía PWM (LEDC).
- **`motor`**: control de arranque/parada/reversa del motor DC vía puente H, con pulso de kickstart para vencer la inercia inicial.
- **`as5600`**: lectura del encoder magnético por I2C (ángulo filtrado y crudo, y estado del imán).
- **`motor_supervisor`**: máquina de estados secundaria que usa el AS5600 para verificar que el motor efectivamente gire cuando se le ordena, y decide cuándo declarar un fallo.
- **`deteccion`**: lógica de antirrebote/confirmación sobre las mediciones de distancia, para no disparar una detección con una sola lectura ruidosa.
- **`uart`**: recepción de comandos línea por línea y armado de reportes/status/errores de salida.
- **`main`**: máquina de estados principal que orquesta todo lo anterior.

---

## Máquina de estados principal

Definida en `main.c` (`estado_t`):

![Maquina de Estados](assets\diagrama_maquina_estados.jpeg)

- **ESPERA**: mide distancia continuamente con el HC-SR04 (filtrada con `hcsr04_medir_cm_mediana`) y usa `deteccion_actualizar()` para confirmar la presencia de una pieza. Al confirmarse, detiene la cinta y pasa a `DETECCION`.
- **DETECCION**: lee el color con el TCS3200. Si no se reconoce ningún color con suficiente confianza (`SIN OBJETO` o `INDEFINIDO`), expulsa la pieza en reversa y vuelve a `ESPERA`. Si el color es válido, incrementa el contador correspondiente y pasa a `CLASIFICACION`.
- **CLASIFICACION**: mueve el servo a la posición del color detectado (si no estaba ya ahí) y reactiva la cinta.
- **RESET_SERVO**: envía el reporte por UART, aplica un cooldown y vuelve a `ESPERA` (el servo se mantiene en la última posición, no vuelve al centro automáticamente).
- **ERROR_MOTOR**: estado de fallo no recuperable automáticamente; el sistema queda a la espera de un comando `RESET` o del pulsador físico para reintentar.

En cada paso también se procesan, de forma no bloqueante, los comandos entrantes por UART y el pulsador físico de reset (mediante ISR + bandera con antirrebote por tiempo), sin importar en qué estado esté la máquina.

---

## Supervisor de motor

`motor_supervisor.c` implementa una segunda máquina de estados independiente, que se arma (`motor_supervisor_armar()`) justo después de encender el motor y se desarma (`motor_supervisor_desarmar()`) justo después de apagarlo:

- **DESARMADO**: el motor está apagado. Igualmente se hace un chequeo de salud del encoder cada `ENCODER_IDLE_HEALTH_CHECK_MS` para detectar un sensor roto antes del próximo arranque.
- **ARRANQUE**: tras un período de gracia (para dejar asentar el eje después del pulso de kickstart), exige un mínimo de ráfagas de lectura consecutivas con movimiento angular detectado para confirmar que el motor realmente arrancó. Si no lo logra dentro de un timeout, reporta `SUP_FALLO_ARRANQUE`.
- **EN_MARCHA**: una vez confirmado el arranque, vigila que siga habiendo movimiento; si pasa demasiado tiempo sin detectarlo, reporta `SUP_FALLO_DETENIDO`.

Además, en cada lectura se evalúa la salud propia del sensor AS5600: fallos de comunicación I2C persistentes (`SUP_FALLO_I2C`), lecturas con el imán mal posicionado (`SUP_FALLO_LECTURA_INVALIDA`) o lecturas crudas congeladas/repetidas (`SUP_FALLO_LECTURA_CONGELADA`).

Ante un fallo de arranque o de detención, `main.c` reintenta automáticamente hasta `ENCODER_REINTENTOS_MAX` veces (con un cooldown entre intentos); agotados los reintentos, o ante un fallo de encoder, el sistema pasa a `ERROR_MOTOR`.

---

## Estructura del código

```
include/            headers de cada módulo (.h) + config.h
src/
├── main.c              Máquina de estados principal, app_main()
├── config.h            Pines y parámetros globales del sistema
├── hcsr04.c/.h         Sensor ultrasónico (medición por ISR + filtrado)
├── hcsr04_filtro.c/.h  Filtros de mediana y moda sobre muestras de distancia
├── deteccion.c/.h      Confirmación/antirrebote de detección de pieza
├── tcs3200.c/.h        Sensor de color
├── servo.c/.h          Control PWM del servo
├── motor.c/.h          Control del motor DC (encendido, apagado, reversa)
├── motor_supervisor.c/.h  Supervisión de movimiento real del motor vía encoder
├── as5600.c/.h         Driver I2C del encoder magnético AS5600
└── uart.c/.h           Recepción de comandos y envío de reportes por UART

interfaz.ipynb       Interfaz de escritorio (Python + Gradio) para monitoreo y control
CMakeLists.txt        Registro de componente para ESP-IDF
```

---

## Protocolo de comandos UART

A 115200 baudios, comandos como texto plano terminados en `\n`. Reconocidos por `procesar_comando()` en `main.c`:

| Comando | Efecto |
|---|---|
| `SET_VEL:N` | Ajusta la velocidad de la cinta (`N` entre 0 y 255) |
| `CINTA:ON` | Enciende la cinta (solo si el sistema está en `ESPERA`) |
| `CINTA:OFF` | Apaga la cinta |
| `RESET` | Reinicia contadores de piezas; si el sistema estaba en `ERROR_MOTOR`, lo desbloquea |
| `STATUS` | Solicita un reporte de estado actual |
| `BOTON_RESET` | Fuerza el sistema a `ESPERA` desde cualquier estado (mismo efecto que el pulsador físico) |
| `SERVO:N` | Mueve el servo a un duty específico (`N` entre 0 y 65535) |
| `UMBRAL_ROJO:N` | Cambia el umbral de detección de rojo (%) |
| `UMBRAL_VERDE:N` | Cambia el umbral de detección de verde (%) |
| `UMBRAL_AZUL:N` | Cambia el umbral de detección de azul (%) |
| `UMBRAL_FREC:N` | Cambia la frecuencia mínima total para considerar que hay un objeto presente |

Salidas del ESP32 por UART (interpretadas por la interfaz Gradio según su prefijo):

| Prefijo / formato | Significado |
|---|---|
| `COLOR:...,CNT_R:...,CNT_V:...,CNT_A:...,VEL:...,EST:...` | Reporte de clasificación de una pieza |
| `ERROR_MOTOR:motivo,REINTENTO:x/y` | Fallo detectado por el supervisor de motor |
| `CMD: ...` | Eco de un comando recibido |
| `--- STATUS ---` / líneas con `CNT_R:` o `VEL:` | Bloque de estado general |
| Líneas que empiezan con `>>>` | Eventos relevantes (detección, color leído, expulsión, fallos) |
| `ESPERA \| N cm` | Medición continua de distancia (ruido, alto volumen) |

---

## Compilación y flasheo (ESP-IDF / PlatformIO)

El proyecto está configurado como proyecto **PlatformIO** con framework **espidf**.

### Requisitos

- [PlatformIO](https://platformio.org/) (extensión de VS Code o `pio` CLI)
- Placa ESP32 (cualquier variante con los periféricos requeridos: PWM/LEDC, I2C, UART, GPIO con interrupciones)
- Driver USB-serial correspondiente a la placa instalado en el sistema

### Pasos

1. Cloná el repositorio y abrilo con PlatformIO (VS Code: `File > Open Folder`).
2. Verificá/ajustá el `[env:...]` de `platformio.ini` según tu placa ESP32 específica si hace falta.
3. Conectá la placa por USB.
4. Compilar:
   ```bash
   pio run
   ```
5. Flashear (ajustá el puerto si no se autodetecta):
   ```bash
   pio run --target upload
   ```
6. Abrir el monitor serial para ver los logs de arranque:
   ```bash
   pio device monitor --baud 115200
   ```

> Nota: mientras el monitor serial de PlatformIO (o la interfaz Gradio) tiene el puerto abierto, no se puede volver a flashear la placa desde otra herramienta al mismo tiempo. Cerrá una conexión antes de abrir la otra.

---

## Interfaz de monitoreo (Gradio)

`interfaz.ipynb` levanta una interfaz web local para conectarse al ESP32 por puerto serie, enviar comandos y visualizar el log clasificado por categoría (`STATUS`, `REPORTE`, `ERROR`, `CMD`, `DETECCION`, `RUIDO`, `OTRO`).

### Instalación

```bash
pip install gradio pyserial jupyter
```

### Uso

1. Con la placa ya flasheada y conectada por USB, abrí y ejecutá `interfaz.ipynb` (Jupyter, VS Code o similar) de arriba hacia abajo.
2. Se abrirá una interfaz Gradio en el navegador (por defecto en `http://127.0.0.1:7860`).
3. En la interfaz:
   - Elegí el puerto COM (botón **Refrescar puertos** si no aparece) y el baud rate (115200 por defecto), y presioná **Conectar**.
   - Usá los botones de comandos directos (`CINTA:ON/OFF`, `RESET`, `STATUS`, `BOTON_RESET`) o los campos numéricos para comandos con valor (`SET_VEL`, `SERVO`, umbrales de color, frecuencia mínima).
   - También podés escribir cualquier comando crudo en el campo de **Comando manual**.
   - El **Monitor serial** muestra el log en vivo, filtrable por categoría (los mensajes `DETECCION` siempre se muestran). Se puede limpiar con **Limpiar log**.

> La interfaz no reconecta automáticamente si se desconecta el USB; hay que volver a presionar **Conectar**.

---

## Parámetros configurables

Todos definidos en `config.h`. Los más relevantes para calibración/ajuste fino:

| Parámetro | Valor por defecto | Descripción |
|---|---|---|
| `UMBRAL_CM` | 7.5 | Distancia (cm) por debajo de la cual se considera que hay una pieza presente |
| `CONFIRMACIONES_DETECCION` | 1 | Cantidad de lecturas consecutivas necesarias para confirmar una detección |
| `HCSR04_MEDIANA_N` | 7 | Cantidad de muestras usadas por el filtro de mediana/moda del HC-SR04 |
| `HCSR04_FILTRO_USAR_MODA` | 0 | `1` para usar filtro de moda en vez de mediana |
| `UMBRAL_ROJO` / `UMBRAL_VERDE` / `UMBRAL_AZUL` | 37.0 / 30.0 / 30.0 (%) | Umbrales mínimos de dominancia de color para clasificar (calibrados con datos reales) |
| `UMBRAL_FREC_MIN` | 300 | Frecuencia total mínima de pulsos del TCS3200 para considerar que hay un objeto frente al sensor |
| `VEL_CINTA_DEFAULT` | 200 | Velocidad (duty PWM 0–255) por defecto de la cinta |
| `KICKSTART_DUTY` / `KICKSTART_MS` | 255 / 200 | Duty y duración del pulso de arranque del motor |
| `ENCODER_TIMEOUT_ARRANQUE_MS` | 1000 | Tiempo máximo para confirmar que el motor arrancó |
| `ENCODER_TIMEOUT_SIN_MOVIMIENTO_MS` | 600 | Tiempo sin movimiento detectado antes de declarar el motor detenido |
| `ENCODER_REINTENTOS_MAX` | 2 | Reintentos automáticos ante fallo de arranque/detención |
| `COOLDOWN_MS` | 1500 | Pausa entre ciclos de clasificación |
| `REVERSA_MS` | 800 | Duración de la reversa al expulsar una pieza no reconocida |

Los umbrales de color y la frecuencia mínima también pueden ajustarse en caliente por UART (`UMBRAL_ROJO:N`, `UMBRAL_VERDE:N`, `UMBRAL_AZUL:N`, `UMBRAL_FREC:N`) sin recompilar.