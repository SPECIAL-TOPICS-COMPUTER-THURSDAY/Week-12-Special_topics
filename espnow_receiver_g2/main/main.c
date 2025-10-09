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

static const char* TAG = "ESP_NOW_RECEIVER_G2";

// 🆔 Node ID และกลุ่ม
#define MY_NODE_ID "NODE_G2_001"
#define MY_GROUP_ID 2

// 📡 MAC ของ Broadcaster (เปลี่ยนให้ตรงกับ Master)
static uint8_t broadcaster_mac[6] = {0x9C, 0x9C, 0x1F, 0xD6, 0x8B, 0x34};

// 📦 โครงสร้างข้อมูล
typedef struct {
    char sender_id[20];
    char message[180];
    uint8_t message_type;  // 1=Info, 2=Command, 3=Alert
    uint8_t group_id;      // 0=All, 1=Group1, 2=Group2
    uint32_t sequence_num;
    uint32_t timestamp;
} broadcast_data_t;

static uint32_t last_sequence = 0;

// ประกาศล่วงหน้า
void send_reply(const uint8_t* target_mac, const char* reply_message);

// 📤 Callback หลังส่งข้อมูล (v5.1+)
void on_data_sent(const wifi_tx_info_t *tx_info, esp_now_send_status_t status) {
    ESP_LOGI(TAG, "📡 Reply sent: %s", 
             (status == ESP_NOW_SEND_SUCCESS) ? "✅ Success" : "❌ Failed");
}

// 📥 Callback เมื่อได้รับข้อมูล (v5.1+)
void on_data_recv(const esp_now_recv_info_t *recv_info, const uint8_t *data, int len) {
    if (len != sizeof(broadcast_data_t)) {
        ESP_LOGW(TAG, "⚠️ Invalid data size: %d bytes", len);
        return;
    }

    broadcast_data_t recv_data;
    memcpy(&recv_data, data, sizeof(recv_data));

    // ป้องกันข้อความซ้ำ
    if (recv_data.sequence_num <= last_sequence) {
        ESP_LOGW(TAG, "⚠️ Duplicate ignored (seq: %" PRIu32 ")", recv_data.sequence_num);
        return;
    }
    last_sequence = recv_data.sequence_num;

    // ตรวจสอบว่าเป็นของกลุ่มนี้หรือไม่
    bool for_me = (recv_data.group_id == 0) || (recv_data.group_id == MY_GROUP_ID);
    if (!for_me) {
        ESP_LOGI(TAG, "📋 Message for Group %d (ignored)", recv_data.group_id);
        return;
    }

    // แสดงข้อมูล
    ESP_LOGI(TAG, "📥 From %s (%02X:%02X:%02X:%02X:%02X:%02X)",
             recv_data.sender_id,
             recv_info->src_addr[0], recv_info->src_addr[1], recv_info->src_addr[2],
             recv_info->src_addr[3], recv_info->src_addr[4], recv_info->src_addr[5]);
    ESP_LOGI(TAG, "   📨 Message: %s", recv_data.message);

    const char* type_str;
    switch (recv_data.message_type) {
        case 1: type_str = "INFO"; break;
        case 2: type_str = "COMMAND"; break;
        case 3: type_str = "ALERT"; break;
        default: type_str = "UNKNOWN"; break;
    }

    ESP_LOGI(TAG, "   🏷️ Type: %s", type_str);
    ESP_LOGI(TAG, "   👥 Group: %d", recv_data.group_id);
    ESP_LOGI(TAG, "   📊 Sequence: %" PRIu32, recv_data.sequence_num);

    if (recv_data.message_type == 2) {
        ESP_LOGI(TAG, "🔧 Processing command...");
        send_reply(recv_info->src_addr, "Command received and processed");
    } else if (recv_data.message_type == 3) {
        ESP_LOGW(TAG, "🚨 ALERT: %s", recv_data.message);
    }

    ESP_LOGI(TAG, "--------------------------------");
}

// 📤 ส่ง reply กลับไปยัง Broadcaster
void send_reply(const uint8_t* target_mac, const char* reply_message) {
    broadcast_data_t reply_data;
    strcpy(reply_data.sender_id, MY_NODE_ID);
    strncpy(reply_data.message, reply_message, sizeof(reply_data.message) - 1);
    reply_data.message_type = 1;
    reply_data.group_id = MY_GROUP_ID;
    reply_data.sequence_num = 0;
    reply_data.timestamp = esp_timer_get_time() / 1000;

    ESP_LOGI(TAG, "📤 Sending reply: %s", reply_message);
    esp_now_send(target_mac, (uint8_t*)&reply_data, sizeof(reply_data));
}

// ⚙️ ตั้งค่า Wi-Fi และ ESP-NOW
void init_espnow(void) {
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_ERROR_CHECK(esp_now_init());
    ESP_ERROR_CHECK(esp_now_register_recv_cb(on_data_recv));   // ✅ ใช้ฟังก์ชันแบบใหม่
    ESP_ERROR_CHECK(esp_now_register_send_cb(on_data_sent));   // ✅ ใช้ฟังก์ชันแบบใหม่

    esp_now_peer_info_t peer_info = {};
    memcpy(peer_info.peer_addr, broadcaster_mac, 6);
    peer_info.channel = 0;
    peer_info.encrypt = false;
    ESP_ERROR_CHECK(esp_now_add_peer(&peer_info));

    ESP_LOGI(TAG, "🚀 ESP-NOW Receiver G2 initialized");
}

// 🧠 main
void app_main(void) {
    ESP_ERROR_CHECK(nvs_flash_init());
    init_espnow();

    uint8_t mac[6];
    esp_wifi_get_mac(WIFI_IF_STA, mac);

    ESP_LOGI(TAG, "📍 Node ID: %s", MY_NODE_ID);
    ESP_LOGI(TAG, "📍 Group ID: %d", MY_GROUP_ID);
    ESP_LOGI(TAG, "📍 MAC: %02X:%02X:%02X:%02X:%02X:%02X",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    ESP_LOGI(TAG, "🎯 Waiting for broadcasts...");

    while (1) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}



