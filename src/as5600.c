#include "as5600.h"
#include "config.h"
#include "driver/i2c_master.h"
#include <string.h>
#include <stdio.h>


#define AS5600_REG_STATUS  0x0B /*Dirección de registro de status del sensor*/
/*máscaras de bits*/
#define AS5600_STATUS_MH   (1 << 3) /* imán muy cerca / demasiado fuerte */
#define AS5600_STATUS_ML   (1 << 4) /* imán muy lejos / demasiado débil */
#define AS5600_STATUS_MD   (1 << 5) /* imán detectado */

/*Configuración del bus I2C*/
static i2c_master_bus_handle_t s_bus = NULL;
static i2c_master_dev_handle_t s_dev = NULL;

static uint16_t combinar12(uint8_t alto, uint8_t bajo)
/*El AS5600 devuelve sus valores de ángulo en 12 bits, 
pero I2C transmite de a 8 bits (1 byte) por vez. Entonces el chip manda el dato repartido en 2 bytes: un byte alto (con los bits más significativos) y un byte bajo (con los menos significativos). 
Esta función los combina de vuelta en un solo número de 16 bits (aunque solo usa 12 de esos 16 bits).*/
{
    return (uint16_t)(((alto & 0x0F) << 8) | bajo);
    /*De alto nos interesa los 4 bits de la derecha, de bajo todos*/
    /*mandamos 1 byte con la parte alta y 1 con la parte baja*/
    /*Con & 0x0F es una forma de limpiar ese byte, me quedo solo con los 4 bits que sí importan*/
    /*Con << 8 desplazamos los bits significativos a su posición final hacia la izquierda*/
    /*Con | bajo combinamos los dos bytes*/
}

void as5600_inicio(void)
{
    i2c_master_bus_config_t bus_cfg = {
        .i2c_port = AS5600_I2C_PORT,
        .sda_io_num = PIN_I2C_SDA,
        .scl_io_num = PIN_I2C_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT, /*usá la fuente de reloj por defecto del sistema para I2C*/
        .glitch_ignore_cnt = 7, /*cuántos ciclos de reloj de "ruido" ignorar antes de considerar válido un cambio de señal*/
        .flags.enable_internal_pullup = true, /*activa las resistencias pull-up internas del ESP32 para las líneas SDA/SCL*/
    };

    /*Crear el bus de datos con la configutacion*/
    esp_err_t err = i2c_new_master_bus(&bus_cfg, &s_bus);
    
    /*Check del resultado*/
    if (err != ESP_OK) {
        printf("AS5600: fallo al crear el bus I2C (%s)\n", esp_err_to_name(err));
        return; /* s_bus/s_dev quedan NULL, as5600_leer() lo detecta */
    }

    /*Configuración del dispositivo*/
    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7, /*indica que la dirección I2C es de 7 bits*/
        .device_address = AS5600_I2C_ADDR,
        .scl_speed_hz = AS5600_I2C_FREQ_HZ,
    };

    /*Registrar el sensor AS56000 dentro del bus*/
    err = i2c_master_bus_add_device(s_bus, &dev_cfg, &s_dev);
    
    /*Check del resultado*/
    if (err != ESP_OK) {
        printf("AS5600: fallo al agregar el dispositivo I2C (%s)\n", esp_err_to_name(err));
    }
}


bool as5600_verificar_comm(void)
{
    /*saltar si as5600 no está inicializado o fallo*/
    if (s_dev == NULL) {
        printf("AS5600: bus/dispositivo I2C no inicializado\n");
        return false;
    }

    uint8_t reg = AS5600_REG_STATUS;
    uint8_t status = 0;
    esp_err_t err = i2c_master_transmit_receive(s_dev, &reg, 1, &status, 1, /*transmite el byte reg y recibe el estado en status*/
                                                 AS5600_I2C_TIMEOUT_MS); /*cuanto esperar como maximo antes de dar la transacción por fallida*/

    if (err != ESP_OK) {
        printf("AS5600: sin respuesta en 0x%02X (%s)\n", AS5600_I2C_ADDR, esp_err_to_name(err));
        return false;
    }
    
    if (!(status & AS5600_STATUS_MD)) { /*Si _MD ese bit está en 1, significa que s, veo el imán. Si está en 0, significa no veo ningún imán.*/
        printf("AS5600: bus OK pero imán no detectado (STATUS=0x%02X)\n", status);
        return false;
    }
    return true;
}

as5600_lectura_t as5600_leer(void)
{
    as5600_lectura_t lectura = {0}; /*inicializa todos los campos del struct a 0/false por defecto*/

    if (s_dev == NULL) {
        lectura.resultado = AS5600_ERR_I2C;
        return lectura;
    }

    uint8_t reg = AS5600_REG_STATUS;

    uint8_t buf[5]; /*lee 5 bytes de una sola vez - STATUS + 4 bytes de datos */
    esp_err_t err = i2c_master_transmit_receive(s_dev, &reg, 1, buf, sizeof(buf),
                                                 AS5600_I2C_TIMEOUT_MS);
    if (err != ESP_OK) {
        printf("AS5600: fallo I2C en lectura (%s)\n", esp_err_to_name(err));
        lectura.resultado = AS5600_ERR_I2C;
        return lectura;
    }

    uint8_t status = buf[0];
    lectura.crudo_raw = combinar12(buf[1], buf[2]);
    uint16_t angulo_raw = combinar12(buf[3], buf[4]);
    lectura.angulo_deg = (float)angulo_raw * 360.0f / 4096.0f;

    /*Lógica de clasificación de resultados*/
    if (!(status & AS5600_STATUS_MD) || (status & AS5600_STATUS_ML)) { /*Si el imán no fue detectado (!MD) o está muy débil/lejos (ML prendido)*/
        lectura.resultado = AS5600_ERR_IMAN_DEBIL;
    } else if (status & AS5600_STATUS_MH) { /*imán muy fuerte/cerca (MH prendido)*/
        lectura.resultado = AS5600_ERR_IMAN_FUERTE;
    } else {
        lectura.resultado = AS5600_OK;
    }

    return lectura;
}

/*Funcion para corregir el angulo de 359 a 0*/
float as5600_delta_angular(float anterior_deg, float actual_deg)
{
    float delta = actual_deg - anterior_deg;
    while (delta > 180.0f)  delta -= 360.0f;
    while (delta <= -180.0f) delta += 360.0f;
    return delta;
}
