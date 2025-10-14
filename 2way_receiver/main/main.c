#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <inttypes.h>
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

static const char *TAG = "ESP_NOW_CHAT_RECEIVER";

// ✅ โครงสร้างข้อมูลให้เหมือนกับ Sender
typedef struct {
    char sender_name[20];
    char message[200];
    uint32_t msg_id;
    bool is_ack;
} chat_message_t;

// 📤 Callback หลังส่งข้อมูล
void on_data_sent(const wifi_tx_info_t *info, esp_now_send_status_t status) {
    if (status == ESP_NOW_SEND_SUCCESS) {
        ESP_LOGI(TAG, "✅ Message sent successfully (rate=%d)",
                 info ? info->rate : -1);
    } else {
        ESP_LOGE(TAG, "❌ Failed to send message");
    }
}

// 📥 Callback เมื่อรับข้อความ
void on_data_recv(const esp_now_recv_info_t *recv_info,
                  const uint8_t *data, int len) {
    if (len != sizeof(chat_message_t)) {
        ESP_LOGW(TAG, "⚠️ Unknown packet size: %d (expected %d)",
                 len, sizeof(chat_message_t));
        return;
    }

    chat_message_t *msg = (chat_message_t *)data;

    ESP_LOGI(TAG, "📩 Received from %s (" MACSTR "): %s [id=%u] ack=%d",
             msg->sender_name,
             MAC2STR(recv_info->src_addr),
             msg->message,
             msg->msg_id,
             msg->is_ack);

    // ถ้าไม่ใช่ ACK → ตอบกลับ ACK กลับไป
    if (!msg->is_ack) {
        chat_message_t ack;
        strcpy(ack.sender_name, "ESP32_A");
        strcpy(ack.message, "ACK received!");
        ack.msg_id = msg->msg_id;
        ack.is_ack = true;

        esp_now_send(recv_info->src_addr, (uint8_t *)&ack, sizeof(ack));
        ESP_LOGI(TAG, "📤 Sent ACK for msg_id=%u", msg->msg_id);
    }
}

// 🌐 เริ่มต้น ESP-NOW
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

    ESP_LOGI(TAG, "🚀 ESP-NOW Chat Receiver Ready");
}

// 🧠 main
void app_main(void) {
    ESP_ERROR_CHECK(nvs_flash_init());
    init_espnow();

    // แสดง MAC ของ Receiver
    uint8_t mac[6];
    esp_wifi_get_mac(WIFI_IF_STA, mac);
    ESP_LOGI(TAG, "📍 My MAC: " MACSTR, MAC2STR(mac));

    while (1) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
