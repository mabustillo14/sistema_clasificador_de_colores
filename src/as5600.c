#include "as5600.h"
#include "config.h"
#include "driver/i2c_master.h"
#include <string.h>
#include <stdio.h>


#define AS5600_REG_STATUS  0x0B
#define AS5600_STATUS_MH   (1 << 3) /* imán muy cerca / demasiado fuerte */
#define AS5600_STATUS_ML   (1 << 4) /* imán muy lejos / demasiado débil */
#define AS5600_STATUS_MD   (1 << 5) /* imán detectado */

static i2c_master_bus_handle_t s_bus = NULL;
static i2c_master_dev_handle_t s_dev = NULL;

static uint16_t combinar12(uint8_t alto, uint8_t bajo)
{
    return (uint16_t)(((alto & 0x0F) << 8) | bajo);
}

void as5600_inicio(void)
{
    i2c_master_bus_config_t bus_cfg = {
        .i2c_port = AS5600_I2C_PORT,
        .sda_io_num = PIN_I2C_SDA,
        .scl_io_num = PIN_I2C_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    esp_err_t err = i2c_new_master_bus(&bus_cfg, &s_bus);
    if (err != ESP_OK) {
        printf("AS5600: fallo al crear el bus I2C (%s)\n", esp_err_to_name(err));
        return; /* s_bus/s_dev quedan NULL, as5600_leer() lo detecta */
    }

    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = AS5600_I2C_ADDR,
        .scl_speed_hz = AS5600_I2C_FREQ_HZ,
    };
    err = i2c_master_bus_add_device(s_bus, &dev_cfg, &s_dev);
    if (err != ESP_OK) {
        printf("AS5600: fallo al agregar el dispositivo I2C (%s)\n", esp_err_to_name(err));
    }
}

bool as5600_verificar_comm(void)
{
    if (s_dev == NULL) {
        printf("AS5600: bus/dispositivo I2C no inicializado\n");
        return false;
    }

    uint8_t reg = AS5600_REG_STATUS;
    uint8_t status = 0;
    esp_err_t err = i2c_master_transmit_receive(s_dev, &reg, 1, &status, 1,
                                                 AS5600_I2C_TIMEOUT_MS);
    if (err != ESP_OK) {

        printf("AS5600: sin respuesta en 0x%02X (%s)\n", AS5600_I2C_ADDR, esp_err_to_name(err));
        return false;
    }
    if (!(status & AS5600_STATUS_MD)) {
        printf("AS5600: bus OK pero imán no detectado (STATUS=0x%02X)\n", status);
        return false;
    }
    return true;
}

as5600_lectura_t as5600_leer(void)
{
    as5600_lectura_t lectura = {0};

    if (s_dev == NULL) {
        lectura.resultado = AS5600_ERR_I2C;
        return lectura;
    }

    uint8_t reg = AS5600_REG_STATUS;
    uint8_t buf[5];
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

    if (!(status & AS5600_STATUS_MD) || (status & AS5600_STATUS_ML)) {
        lectura.resultado = AS5600_ERR_IMAN_DEBIL;
    } else if (status & AS5600_STATUS_MH) {
        lectura.resultado = AS5600_ERR_IMAN_FUERTE;
    } else {
        lectura.resultado = AS5600_OK;
    }

    return lectura;
}

float as5600_delta_angular(float anterior_deg, float actual_deg)
{
    float delta = actual_deg - anterior_deg;
    while (delta > 180.0f)  delta -= 360.0f;
    while (delta <= -180.0f) delta += 360.0f;
    return delta;
}
