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
#include "esp_mac.h"   // ✅ สำหรับ MACSTR, MAC2STR

static const char* TAG = "ESP_NOW_MESH";

// ✅ Node ID (เปลี่ยนให้ต่างกันในแต่ละบอร์ด)
#define MY_NODE_ID "MESH_NODE_B"

// ✅ Broadcast address ใช้สำหรับ discovery + mesh forwarding
static uint8_t broadcast_mac[6] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};

// ✅ โครงสร้างข้อมูลเพื่อน (Peers)
typedef struct {
    uint8_t mac[6];
    char node_id[20];
    bool is_active;
    uint32_t last_seen;
} peer_info_t;

#define MAX_PEERS 10
static peer_info_t known_peers[MAX_PEERS];
static int peer_count = 0;

// ✅ ข้อมูลข้อความ mesh
typedef struct {
    char sender_id[20];
    char target_id[20];     // "ALL" = broadcast
    char message[150];
    uint8_t message_type;   // 1=Data, 2=Discovery, 3=Heartbeat
    uint32_t sequence_num;
    uint32_t timestamp;
    uint8_t hop_count;
} mesh_data_t;

static uint32_t mesh_sequence = 0;

// ---------- ฟังก์ชันประกาศล่วงหน้า ----------
void send_mesh_message(const char* target, const char* message, uint8_t msg_type);
void send_discovery(void);
void print_peer_list(void);

// ✅ ค้นหา peer จาก MAC
int find_peer_by_mac(const uint8_t* mac) {
    for (int i = 0; i < peer_count; i++) {
        if (memcmp(known_peers[i].mac, mac, 6) == 0) {
            return i;
        }
    }
    return -1;
}

// ✅ เพิ่ม peer ใหม่
void add_peer(const uint8_t* mac, const char* node_id) {
    int index = find_peer_by_mac(mac);

    if (index >= 0) {
        strcpy(known_peers[index].node_id, node_id);
        known_peers[index].is_active = true;
        known_peers[index].last_seen = esp_timer_get_time() / 1000;
    } else if (peer_count < MAX_PEERS) {
        memcpy(known_peers[peer_count].mac, mac, 6);
        strcpy(known_peers[peer_count].node_id, node_id);
        known_peers[peer_count].is_active = true;
        known_peers[peer_count].last_seen = esp_timer_get_time() / 1000;

        esp_now_peer_info_t peer_info = {};
        memcpy(peer_info.peer_addr, mac, 6);
        peer_info.channel = 0;
        peer_info.ifidx = WIFI_IF_STA;   // ✅ ใช้ enum ที่ถูกต้อง
        peer_info.encrypt = false;
        ESP_ERROR_CHECK(esp_now_add_peer(&peer_info));

        ESP_LOGI(TAG, "➕ Added peer: %s (%02X:%02X:%02X:%02X:%02X:%02X)",
                 node_id, mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
        peer_count++;
    }
}

// ✅ Callback หลังส่งข้อมูล (API ใหม่: wifi_tx_info_t*)
void on_data_sent(const wifi_tx_info_t *info, esp_now_send_status_t status) {
    if (status == ESP_NOW_SEND_SUCCESS) {
        ESP_LOGD(TAG, "📡 Send OK");
    } else {
        ESP_LOGW(TAG, "⚠️ Send FAIL");
    }
}

// ✅ Callback เมื่อรับข้อมูล (API ใหม่: esp_now_recv_info_t*)
void on_data_recv(const esp_now_recv_info_t *recv_info, const uint8_t *data, int len) {
    if (len < sizeof(mesh_data_t)) {
        ESP_LOGW(TAG, "⚠️ Data too short (%d)", len);
        return;
    }

    const uint8_t *mac_addr = recv_info->src_addr;
    mesh_data_t recv_data;
    memcpy(&recv_data, data, sizeof(mesh_data_t));

    add_peer(mac_addr, recv_data.sender_id);

    ESP_LOGI(TAG, "📥 From %s (%02X:%02X:%02X:%02X:%02X:%02X)",
             recv_data.sender_id, MAC2STR(mac_addr));
    ESP_LOGI(TAG, "   Target:%s | Msg:%s | Hop:%d",
             recv_data.target_id, recv_data.message, recv_data.hop_count);

    bool for_me = (strcmp(recv_data.target_id, "ALL") == 0) ||
                  (strcmp(recv_data.target_id, MY_NODE_ID) == 0);

    if (for_me) {
        ESP_LOGI(TAG, "✅ Message processed");
        if (strcmp(recv_data.target_id, MY_NODE_ID) == 0) {
            send_mesh_message(recv_data.sender_id, "Message received!", 1);
        }
    } else {
        if (recv_data.hop_count < 5) {
            recv_data.hop_count++;
            ESP_LOGI(TAG, "🔁 Forwarding message...");
            esp_now_send(broadcast_mac, (uint8_t*)&recv_data, sizeof(mesh_data_t));
        }
    }
}

// ✅ ส่งข้อความ mesh
void send_mesh_message(const char* target, const char* message, uint8_t msg_type) {
    mesh_data_t mesh_msg = {0};
    strcpy(mesh_msg.sender_id, MY_NODE_ID);
    strcpy(mesh_msg.target_id, target);
    strncpy(mesh_msg.message, message, sizeof(mesh_msg.message) - 1);
    mesh_msg.message_type = msg_type;
    mesh_msg.sequence_num = ++mesh_sequence;
    mesh_msg.timestamp = esp_timer_get_time() / 1000;
    mesh_msg.hop_count = 0;

    ESP_LOGI(TAG, "📤 Sending to %s: %s", target, message);
    esp_now_send(broadcast_mac, (uint8_t*)&mesh_msg, sizeof(mesh_msg));
}

// ✅ ส่ง discovery message
void send_discovery(void) {
    char msg[100];
    sprintf(msg, "Discovery from %s - I am alive!", MY_NODE_ID);
    send_mesh_message("ALL", msg, 2);
}

// ✅ แสดง peer ทั้งหมด
void print_peer_list(void) {
    ESP_LOGI(TAG, "👥 Known Peers (%d):", peer_count);
    for (int i = 0; i < peer_count; i++) {
        ESP_LOGI(TAG, "   %s: %02X:%02X:%02X:%02X:%02X:%02X %s",
                 known_peers[i].node_id,
                 known_peers[i].mac[0], known_peers[i].mac[1],
                 known_peers[i].mac[2], known_peers[i].mac[3],
                 known_peers[i].mac[4], known_peers[i].mac[5],
                 known_peers[i].is_active ? "✅" : "❌");
    }
}

// ✅ เริ่มต้น ESP-NOW
void init_espnow(void) {
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_ERROR_CHECK(esp_now_init());
    ESP_ERROR_CHECK(esp_now_register_recv_cb(on_data_recv));
    ESP_ERROR_CHECK(esp_now_register_send_cb(on_data_sent));

    esp_now_peer_info_t peer_info = {};
    memcpy(peer_info.peer_addr, broadcast_mac, 6);
    peer_info.channel = 0;
    peer_info.ifidx = WIFI_IF_STA;
    peer_info.encrypt = false;
    ESP_ERROR_CHECK(esp_now_add_peer(&peer_info));

    ESP_LOGI(TAG, "🚀 ESP-NOW Mesh initialized");
}

// ✅ main
void app_main(void) {
    ESP_ERROR_CHECK(nvs_flash_init());
    init_espnow();

    uint8_t mac[6];
    esp_wifi_get_mac(WIFI_IF_STA, mac);
    ESP_LOGI(TAG, "🏷️ Node ID: %s", MY_NODE_ID);
    ESP_LOGI(TAG, "📍 MAC: " MACSTR, MAC2STR(mac));
    ESP_LOGI(TAG, "🕸️  ESP-NOW Mesh Network started");

    int cycle = 0;
    while (1) {
        if (cycle % 6 == 0) {
            send_discovery();
        } else if (cycle % 6 == 3) {
            print_peer_list();
        }

        if (cycle > 2 && cycle % 10 == 0) {
            char test_msg[100];
            sprintf(test_msg, "Test message #%d from %s", cycle / 10, MY_NODE_ID);
            send_mesh_message("ALL", test_msg, 1);
        }

        cycle++;
        vTaskDelay(pdMS_TO_TICKS(5000));
    }
}
