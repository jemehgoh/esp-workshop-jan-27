#include <stdio.h>
#include <stdint.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/i2c_master.h"
#include "esp_log.h"

#define PWR_MGMT_1   0x6B
#define GYRO_CONFIG  0x1B
#define GYRO_XOUT_H  0x43
#define WHO_AM_I     0x75
#define LSB_PER_DPS  131.0f          // valid for FS_SEL = 0 only
#define CALIBRATE    0               // 0 for Lab 1A, 1 for Lab 1B

static const char *TAG = "lab1";
static i2c_master_dev_handle_t mpu;
static float bias[3];                // starts at zero, lives in SRAM

static esp_err_t read_regs(uint8_t reg, uint8_t *buf, size_t n)
{
    // write the register number, repeated START, then read n bytes into buf
    return i2c_master_transmit_receive(mpu, &reg, 1, buf, n, 100);
}

static esp_err_t write_reg(uint8_t reg, uint8_t val)
{
    uint8_t msg[2] = {reg, val};
    return i2c_master_transmit(mpu, msg, sizeof(msg), 100);
}

static esp_err_t read_gyro(int16_t *g)
{
    uint8_t b[6];
    esp_err_t err = read_regs(GYRO_XOUT_H, b, sizeof(b));
    if (err != ESP_OK) return err;
    for (int i = 0; i < 3; i++) {
        g[i] = 0;   // TODO 2: join b[2 * i] (high) and b[2 * i + 1] (low)
    }
    return ESP_OK;
}

static void calibrate(int samples)
{
    int32_t sum[3] = {0};
    int16_t g[3];
    for (int n = 0; n < samples; n++) {
        ESP_ERROR_CHECK(read_gyro(g));
        for (int i = 0; i < 3; i++) sum[i] += g[i];
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    for (int i = 0; i < 3; i++) bias[i] = 0;   // TODO 3: average of sum[i]
}

static void sensor_init(void)
{
    i2c_master_bus_config_t bus_cfg = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = GPIO_NUM_8,
        .scl_io_num = GPIO_NUM_9,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,   // backup only; use external pull-ups
    };
    i2c_master_bus_handle_t bus;
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_cfg, &bus));

    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = 0x68,                 // AD0 low
        .scl_speed_hz = 400000,
    };
    ESP_ERROR_CHECK(i2c_master_bus_add_device(bus, &dev_cfg, &mpu));
}

void app_main(void)
{
    sensor_init();

    uint8_t v;
    ESP_ERROR_CHECK(read_regs(WHO_AM_I, &v, 1));
    ESP_LOGI(TAG, "WHO_AM_I = 0x%02X", v);

    ESP_ERROR_CHECK(read_regs(PWR_MGMT_1, &v, 1));
    ESP_ERROR_CHECK(write_reg(PWR_MGMT_1, v));   // TODO 1: clear bit 6 (SLEEP) of v
    ESP_ERROR_CHECK(read_regs(GYRO_CONFIG, &v, 1));
    ESP_ERROR_CHECK(write_reg(GYRO_CONFIG, v & ~(0x03 << 3)));      // FS_SEL = 0
    vTaskDelay(pdMS_TO_TICKS(100));

    if (CALIBRATE) {
        ESP_LOGI(TAG, "Keep the sensor still...");
        calibrate(300);
        ESP_LOGI(TAG, "bias: %.1f %.1f %.1f counts", bias[0], bias[1], bias[2]);
    }

    while (1) {
        int16_t g[3];
        if (read_gyro(g) == ESP_OK) {
            printf("raw_z:%d dps_z:%.2f\n", g[2], (g[2] - bias[2]) / LSB_PER_DPS);
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

