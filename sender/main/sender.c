#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "esp_now.h"

static const char *TAG = "ESP_NOW_SENDER";

// MAC Address ของ Receiver (ต้องเปลี่ยนตามของจริง)
static uint8_t receiver_mac[6] = {0x24, 0xD7, 0xEB, 0x10, 0x62, 0x84};

// โครงสร้างข้อมูลสำหรับแชท
typedef struct {
    char sender_name[20];
    char message[200];
    uint32_t msg_id;
    bool is_ack;
} chat_message_t;

static uint32_t message_counter = 0;

// Callback เมื่อส่งข้อมูลเสร็จ
void on_data_sent(const wifi_tx_info_t *tx_info, esp_now_send_status_t status)
{
    if (status == ESP_NOW_SEND_SUCCESS)
    {
        ESP_LOGI(TAG, "✅ Data sent successfully");
    }
    else
    {
        ESP_LOGE(TAG, "❌ Failed to send data");
    }
}

// Callback เมื่อรับข้อมูล (สำหรับ ACK)
void on_data_recv(const esp_now_recv_info_t *recv_info, const uint8_t *data, int len)
{
    if (len == sizeof(chat_message_t))
    {
        chat_message_t *recv_msg = (chat_message_t *)data;
        if (recv_msg->is_ack)
        {
            ESP_LOGI(TAG, "📥 ACK received for message ID: %lu from %s", recv_msg->msg_id, recv_msg->sender_name);
        }
        else
        {
            ESP_LOGI(TAG, "📥 Message received: %s from %s (ID: %lu)", recv_msg->message, recv_msg->sender_name, recv_msg->msg_id);
        }
    }
}

// ฟังก์ชันเริ่มต้น WiFi
void wifi_init(void)
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI(TAG, "WiFi initialized");
}

// ฟังก์ชันเริ่มต้น ESP-NOW
void espnow_init(void)
{
    ESP_ERROR_CHECK(esp_now_init());
    ESP_ERROR_CHECK(esp_now_register_send_cb(on_data_sent));
    ESP_ERROR_CHECK(esp_now_register_recv_cb(on_data_recv));

    // เพิ่ม Peer (Receiver)
    esp_now_peer_info_t peer_info = {};
    memcpy(peer_info.peer_addr, receiver_mac, 6);
    peer_info.channel = 0;
    peer_info.encrypt = false;

    ESP_ERROR_CHECK(esp_now_add_peer(&peer_info));
    ESP_LOGI(TAG, "ESP-NOW initialized and peer added");
}

void app_main(void)
{
    ESP_ERROR_CHECK(nvs_flash_init());

    wifi_init();
    espnow_init();

    ESP_LOGI(TAG, "🚀 ESP-NOW Chat Sender started");

    while (1)
    {
        // ส่งข้อความ
        chat_message_t msg;
        strcpy(msg.sender_name, "ESP32_A");
        strcpy(msg.message, "Hello ESP32_B!");
        msg.msg_id = ++message_counter;
        msg.is_ack = false;

        // ส่งข้อมูล
        esp_err_t result = esp_now_send(receiver_mac, (uint8_t *)&msg, sizeof(msg));
        if (result == ESP_OK)
        {
            ESP_LOGI(TAG, "📤 Sending message: %s (ID: %lu)", msg.message, msg.msg_id);
        }
        else
        {
            ESP_LOGE(TAG, "❌ Error sending data");
        }

        vTaskDelay(pdMS_TO_TICKS(5000)); // ส่งทุก 5 วินาที
    }
}