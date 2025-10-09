#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "esp_now.h"

static const char* TAG = "ESP_NOW_TWO_WAY";

// ⚠️ Partner MAC ต้องเปลี่ยนตามจริง
static uint8_t partner_mac[6] = {0x24, 0x6F, 0x28, 0xAA, 0xBB, 0xCC};

typedef struct {
    char device_name[50];
    char message[150];
    int counter;
    uint32_t timestamp;
} __attribute__((packed)) bidirectional_data_t;

void on_data_sent(const uint8_t *mac_addr, esp_now_send_status_t status) {
    ESP_LOGI(TAG, "Send %s", (status == ESP_NOW_SEND_SUCCESS) ? "✅ OK" : "❌ FAIL");
}

void on_data_recv(const uint8_t *mac_addr, const uint8_t *data, int len) {
    bidirectional_data_t *recv = (bidirectional_data_t*)data;
    ESP_LOGI(TAG, "📥 From %s: %s (Counter %d, Time %lu)",
             recv->device_name, recv->message, recv->counter, recv->timestamp);

    // ตอบกลับ
    bidirectional_data_t reply;
    strcpy(reply.device_name, "Device_B");
    sprintf(reply.message, "Reply to #%d", recv->counter);
    reply.counter = recv->counter;
    reply.timestamp = esp_timer_get_time() / 1000;

    esp_now_send(mac_addr, (uint8_t*)&reply, sizeof(reply));
}

void init_espnow(void) {
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_ERROR_CHECK(esp_now_init());
    ESP_ERROR_CHECK(esp_now_register_send_cb(on_data_sent));
    ESP_ERROR_CHECK(esp_now_register_recv_cb(on_data_recv));

    esp_now_peer_info_t peer = {};
    memcpy(peer.peer_addr, partner_mac, 6);
    peer.channel = 0;
    peer.encrypt = false;
    ESP_ERROR_CHECK(esp_now_add_peer(&peer));
}

void app_main(void) {
    ESP_ERROR_CHECK(nvs_flash_init());
    init_espnow();

    uint8_t mac[6];
    esp_wifi_get_mac(WIFI_IF_STA, mac);
    ESP_LOGI(TAG, "📍 My MAC: "MACSTR, MAC2STR(mac));

    bidirectional_data_t msg;
    int counter = 0;

    while (1) {
        strcpy(msg.device_name, "Device_A");
        sprintf(msg.message, "Hello #%d", counter);
        msg.counter = counter++;
        msg.timestamp = esp_timer_get_time() / 1000;

        ESP_LOGI(TAG, "📤 Sending: %s", msg.message);
        esp_now_send(partner_mac, (uint8_t*)&msg, sizeof(msg));

        vTaskDelay(pdMS_TO_TICKS(5000));
    }
}
