#include <stdio.h>
#include <stdlib.h>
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

static const char *TAG = "ESP_NOW_SENSOR_RECEIVER";

// 📦 โครงสร้างข้อมูล Sensor
typedef struct {
    float temperature;
    float humidity;
    int light_level;
    char sensor_id[10];
    uint32_t timestamp;
} sensor_data_t;

// 📤 Callback หลังส่งข้อมูล (optional)
void on_data_sent(const wifi_tx_info_t *tx_info, esp_now_send_status_t status) {
    if (status == ESP_NOW_SEND_SUCCESS)
        ESP_LOGI(TAG, "✅ Message ACK sent successfully");
    else
        ESP_LOGE(TAG, "❌ Message ACK failed");
}

// 📥 Callback เมื่อรับข้อมูลจาก Sensor Node
void on_data_recv(const esp_now_recv_info_t *recv_info, const uint8_t *data, int len) {
    if (len != sizeof(sensor_data_t)) {
        ESP_LOGW(TAG, "⚠️ Data size mismatch: %d bytes", len);
        return;
    }

    sensor_data_t sensor;
    memcpy(&sensor, data, sizeof(sensor));

    ESP_LOGI(TAG, "📥 Data from %s (%02X:%02X:%02X:%02X:%02X:%02X)",
             sensor.sensor_id,
             recv_info->src_addr[0], recv_info->src_addr[1], recv_info->src_addr[2],
             recv_info->src_addr[3], recv_info->src_addr[4], recv_info->src_addr[5]);

    ESP_LOGI(TAG, "🌡️ Temp: %.2f°C | 💧 Humidity: %.1f%% | 💡 Light: %d | 🕒 Time: %" PRIu32 " ms",
             sensor.temperature, sensor.humidity,
             sensor.light_level, sensor.timestamp);
}

// 🌐 เริ่มต้น ESP-NOW
void init_espnow(void) {
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_ERROR_CHECK(esp_now_init());
    ESP_ERROR_CHECK(esp_now_register_send_cb(on_data_sent));
    ESP_ERROR_CHECK(esp_now_register_recv_cb(on_data_recv));

    ESP_LOGI(TAG, "🚀 ESP-NOW Data Collector Ready");
}

// 🧠 main
void app_main(void) {
    ESP_ERROR_CHECK(nvs_flash_init());
    init_espnow();

    // แสดง MAC ของ Receiver
    uint8_t mac[6];
    esp_wifi_get_mac(WIFI_IF_STA, mac);
    ESP_LOGI(TAG, "📍 Receiver MAC: %02X:%02X:%02X:%02X:%02X:%02X",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

    while (1) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
