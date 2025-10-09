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
#include "esp_timer.h"
#include "esp_mac.h"
#include "esp_wifi_types.h"

static const char *TAG = "ESP_NOW_LED_SENDER";

// 🔸 MAC ของ Receiver (เปลี่ยนตามจริง)
static uint8_t receiver_mac[6] = {0x94, 0xB5, 0x55, 0xF8, 0x5D, 0x50};

// 📦 โครงสร้างข้อมูลควบคุม LED
typedef struct {
    bool led_state;      // true = ON, false = OFF
    int brightness;      // 0 – 255
    char command[20];    // เช่น "SET_LED"
} led_control_t;

// 📤 callback ส่งข้อมูล
static void on_data_sent(const wifi_tx_info_t *info, esp_now_send_status_t status) {
    ESP_LOGI(TAG, "Send %s", status == ESP_NOW_SEND_SUCCESS ? "✅ OK" : "❌ Fail");
}

// 🌐 เริ่มต้น ESP-NOW
static void init_espnow(void) {
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());
    vTaskDelay(pdMS_TO_TICKS(500));

    ESP_ERROR_CHECK(esp_now_init());
    ESP_ERROR_CHECK(esp_now_register_send_cb(on_data_sent));

    esp_now_peer_info_t peer = {0};
    memcpy(peer.peer_addr, receiver_mac, 6);
    peer.channel = 0;
    peer.encrypt = false;
    if (!esp_now_is_peer_exist(receiver_mac)) {
        ESP_ERROR_CHECK(esp_now_add_peer(&peer));
    }

    ESP_LOGI(TAG, "🚀 ESP-NOW LED Sender Ready");
}

void app_main(void) {
    ESP_ERROR_CHECK(nvs_flash_init());
    init_espnow();

    uint8_t mac[6];
    esp_wifi_get_mac(WIFI_IF_STA, mac);
    ESP_LOGI(TAG, "📍 My MAC = %02X:%02X:%02X:%02X:%02X:%02X",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

    led_control_t led_cmd;
    int brightness = 0;
    bool increasing = true;

    while (1) {
        led_cmd.led_state = true;
        led_cmd.brightness = brightness;
        strcpy(led_cmd.command, "SET_LED");

        esp_err_t res = esp_now_send(receiver_mac, (uint8_t *)&led_cmd, sizeof(led_cmd));
        if (res == ESP_OK)
            ESP_LOGI(TAG, "📤 Sent: state=%d brightness=%d", led_cmd.led_state, led_cmd.brightness);
        else
            ESP_LOGE(TAG, "❌ Send error: %s", esp_err_to_name(res));

        // จำลองการเปลี่ยนค่าความสว่าง 0–255 ไป กลับ
        if (increasing) brightness += 32; else brightness -= 32;
        if (brightness >= 255) { brightness = 255; increasing = false; }
        if (brightness <= 0)   { brightness = 0;   increasing = true;  }

        vTaskDelay(pdMS_TO_TICKS(2000)); // ส่งทุก 2 วินาที
    }
}