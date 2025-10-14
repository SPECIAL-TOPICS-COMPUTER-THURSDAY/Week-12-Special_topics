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
#include "esp_timer.h"
#include "esp_mac.h"
#include "driver/gpio.h"
#include "driver/ledc.h"

static const char *TAG = "ESP_NOW_LED_RECEIVER";

// 🟢 ตั้งค่าขา LED (GPIO2 คือ LED บนบอร์ด ESP32 DevKit ทั่วไป)
#define LED_PIN 2

// 📦 โครงสร้างข้อมูลคำสั่งควบคุม LED
typedef struct {
    bool led_state;      // true = ON, false = OFF
    int brightness;      // 0–255
    char command[20];    // "SET_LED"
} led_control_t;

// 📤 Callback เมื่อส่งข้อมูลเสร็จ (ไม่จำเป็นมากใน Receiver แต่ใส่ไว้)
void on_data_sent(const wifi_tx_info_t *tx_info, esp_now_send_status_t status) {
    if (status == ESP_NOW_SEND_SUCCESS)
        ESP_LOGI(TAG, "✅ Message delivered successfully");
    else
        ESP_LOGE(TAG, "❌ Failed to deliver message");
}

// 📥 Callback เมื่อรับข้อมูล (ตามที่คุณให้มา)
void on_data_recv(const esp_now_recv_info_t *recv_info, const uint8_t *data, int len) {
    if (len != sizeof(led_control_t)) {
        ESP_LOGW(TAG, "⚠️ Received size mismatch: %d bytes", len);
        return;
    }

    led_control_t *cmd = (led_control_t *)data;

    if (strcmp(cmd->command, "SET_LED") == 0) {
        // ควบคุมสถานะ ON/OFF
        gpio_set_level(LED_PIN, cmd->led_state);

        // ตั้งค่าความสว่าง (ถ้าใช้ PWM)
        ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, cmd->brightness);
        ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);

        ESP_LOGI(TAG, "💡 LED: %s | Brightness: %d",
                 cmd->led_state ? "ON" : "OFF", cmd->brightness);
    } else {
        ESP_LOGW(TAG, "⚠️ Unknown command: %s", cmd->command);
    }
}

// ⚙️ ตั้งค่า PWM สำหรับปรับความสว่าง LED
void init_led(void) {
    // ตั้งโหมด PWM
    ledc_timer_config_t ledc_timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .timer_num = LEDC_TIMER_0,
        .duty_resolution = LEDC_TIMER_8_BIT, // 8-bit = 0-255
        .freq_hz = 5000,
        .clk_cfg = LEDC_AUTO_CLK
    };
    ledc_timer_config(&ledc_timer);

    // ตั้ง channel PWM
    ledc_channel_config_t ledc_channel = {
        .gpio_num = LED_PIN,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_0,
        .timer_sel = LEDC_TIMER_0,
        .duty = 0,
        .hpoint = 0
    };
    ledc_channel_config(&ledc_channel);

    // ตั้งค่า GPIO output สำหรับ on/off
    gpio_set_direction(LED_PIN, GPIO_MODE_OUTPUT);
}

// 🌐 ฟังก์ชันเริ่มต้น Wi-Fi + ESP-NOW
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

    ESP_LOGI(TAG, "🚀 ESP-NOW LED Controller initialized");
}

// 🧠 main
void app_main(void) {
    ESP_ERROR_CHECK(nvs_flash_init());
    init_led();
    init_espnow();

    // แสดง MAC ของบอร์ด Receiver
    uint8_t mac[6];
    esp_wifi_get_mac(WIFI_IF_STA, mac);
    ESP_LOGI(TAG, "📍 Receiver MAC: %02X:%02X:%02X:%02X:%02X:%02X",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

    while (1) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
