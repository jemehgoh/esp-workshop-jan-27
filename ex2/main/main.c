#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_now.h"
#include "esp_random.h"
#include "esp_wifi.h"
#include "nvs_flash.h"

#define CHANNEL 6     // same on every board
#define PAIR    1     // agree this number with your neighbour

static const uint8_t BROADCAST[ESP_NOW_ETH_ALEN] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
static QueueHandle_t inbox;

// Runs in the Wi-Fi task: copy to a queue and leave.
static void on_receive(const esp_now_recv_info_t *info, const uint8_t *data, int len)
{
    if (len != 3 || data[0] != PAIR) return;
    int16_t v = (int16_t)((data[1] << 8) | data[2]);     // join the bytes
    xQueueSend(inbox, &v, 0);
}

static void radio_init(void)
{
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_set_channel(CHANNEL, WIFI_SECOND_CHAN_NONE));

    ESP_ERROR_CHECK(esp_now_init());
    ESP_ERROR_CHECK(esp_now_register_recv_cb(on_receive));

    esp_now_peer_info_t peer = {.channel = CHANNEL, .ifidx = WIFI_IF_STA, .encrypt = false};
    memcpy(peer.peer_addr, BROADCAST, ESP_NOW_ETH_ALEN);
    ESP_ERROR_CHECK(esp_now_add_peer(&peer));
}

void app_main(void)
{
    inbox = xQueueCreate(8, sizeof(int16_t));
    radio_init();

    while (1) {
        // Stand-in for a reading; swap in (int16_t)(dps * 100) from Lab 1
        int16_t centi = (int16_t)(esp_random() % 4000) - 2000;
        uint8_t pkt[3] = {PAIR, (uint8_t)(centi >> 8), (uint8_t)(centi & 0xFF)};   // split
        if (esp_now_send(BROADCAST, pkt, sizeof(pkt)) != ESP_OK) printf("send failed\n");

        int16_t in;
        while (xQueueReceive(inbox, &in, 0) == pdTRUE) {
            printf("partner: %.2f dps\n", in / 100.0f);
        }
        vTaskDelay(pdMS_TO_TICKS(200));
    }
}

