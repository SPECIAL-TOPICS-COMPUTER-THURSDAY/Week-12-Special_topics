#include <stdio.h>
#include <string.h>
#include <inttypes.h>   // ✅ เพิ่มเพื่อใช้ PRIu32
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
#include "esp_random.h"   // ✅ สำหรับ esp_random()

static const char *TAG = "ESP_NOW_SENSOR_SENDER";

// 🟢 MAC ของ Receiver (เปลี่ยนให้ตรงกับเครื่องรับจริง)
static uint8_t receiver_mac[6] = {0x94, 0xB5, 0x55, 0xF8, 0x5D, 0x50};

// 📦 โครงสร้างข้อมูล Sensor
typedef struct {
    float temperature;
    float humidity;
    int light_level;
    char sensor_id[10];
    uint32_t timestamp;  // หน่วยเป็นมิลลิวินาที
} sensor_data_t;

// 📤 Callback หลังส่งข้อมูล
static void on_data_sent(const wifi_tx_info_t *info, esp_now_send_status_t status) {
    ESP_LOGI(TAG, "📤 Send status: %s",
             status == ESP_NOW_SEND_SUCCESS ? "✅ Success" : "❌ Failed");
}

// 🌐 เริ่มต้น ESP-NOW
static void init_espnow(void) {
    // เริ่มต้นระบบ network และ event loop
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    // ตั้งค่า Wi-Fi ให้เป็นโหมด Station
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());
    vTaskDelay(pdMS_TO_TICKS(500)); // รอ Wi-Fi พร้อม

    // เริ่มต้น ESP-NOW
    ESP_ERROR_CHECK(esp_now_init());
    ESP_ERROR_CHECK(esp_now_register_send_cb(on_data_sent));

    // เพิ่ม Peer (Receiver)
    esp_now_peer_info_t peer = {0};
    memcpy(peer.peer_addr, receiver_mac, 6);
    peer.channel = 0;
    peer.encrypt = false;
    if (!esp_now_is_peer_exist(receiver_mac)) {
        ESP_ERROR_CHECK(esp_now_add_peer(&peer));
    }

    ESP_LOGI(TAG, "🚀 ESP-NOW Sensor Node initialized");
}

// 🧠 main
void app_main(void) {
    // เตรียมระบบ NVS
    ESP_ERROR_CHECK(nvs_flash_init());
    init_espnow();

    // แสดง MAC ของอุปกรณ์นี้
    uint8_t mac[6];
    esp_wifi_get_mac(WIFI_IF_STA, mac);
    ESP_LOGI(TAG, "📍 Sensor Node MAC: %02X:%02X:%02X:%02X:%02X:%02X",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

    sensor_data_t sensor;

    while (1) {
        // ✅ จำลองค่าจากเซ็นเซอร์ (ในอนาคตสามารถเปลี่ยนเป็น DHT, LDR, etc.)
        sensor.temperature = 25.6 + (esp_random() % 100) / 10.0f; // 25.6–35.5 °C
        sensor.humidity = 60.0 + (esp_random() % 200) / 10.0f;    // 60–80 %
        sensor.light_level = esp_random() % 1024;                 // 0–1023
        strcpy(sensor.sensor_id, "TEMP_01");
        sensor.timestamp = esp_timer_get_time() / 1000;           // ms

        // 📡 ส่งข้อมูลผ่าน ESP-NOW
        esp_err_t res = esp_now_send(receiver_mac, (uint8_t *)&sensor, sizeof(sensor));
        if (res == ESP_OK) {
            ESP_LOGI(TAG, "📡 Sent → Temp: %.2f°C | Hum: %.1f%% | Light: %d | Time: %" PRIu32 " ms",
                     sensor.temperature, sensor.humidity,
                     sensor.light_level, sensor.timestamp);
        } else {
            ESP_LOGE(TAG, "❌ Send failed: %s", esp_err_to_name(res));
        }

        vTaskDelay(pdMS_TO_TICKS(5000)); // ส่งทุก 5 วินาที
    }
}