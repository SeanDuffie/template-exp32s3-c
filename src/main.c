#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "nvs_flash.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_https_ota.h"
#include "led_strip.h"

#define RGB_LED_PIN 38
#define WIFI_SSID "YOUR_SSID"
#define WIFI_PASS "YOUR_PASSWORD"
#define OTA_URL "https://192.168.1.100:8070/firmware.bin" // Server hosting the update

static const char *TAG = "MAIN";
static led_strip_handle_t led_strip;

// Wi-Fi Event Handler
static void wifi_event_handler(void* arg, esp_event_base_t event_base, int32_t event_id, void* event_data) {
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        esp_wifi_connect();
        ESP_LOGI(TAG, "Retrying Wi-Fi connection...");
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t* event = (ip_event_got_ip_t*) event_data;
        ESP_LOGI(TAG, "Connected. IP: " IPSTR, IP2STR(&event->ip_info.ip));
    }
}

// OTA Task
void ota_task(void *pvParameter) {
    ESP_LOGI(TAG, "Starting OTA update from %s", OTA_URL);
    
    // 1. Define the HTTP connection parameters
    esp_http_client_config_t client_config = {
        .url = OTA_URL,
        .cert_pem = NULL, // Require server certificate in production
        .skip_cert_common_name_check = true
    };

    // 2. Wrap it in the OTA configuration struct required by ESP-IDF v5+
    esp_https_ota_config_t ota_config = {
        .http_config = &client_config,
    };

    // 3. Pass the wrapper struct to the OTA function
    esp_err_t ret = esp_https_ota(&ota_config);
    
    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "OTA Success. Rebooting...");
        esp_restart();
    } else {
        ESP_LOGE(TAG, "OTA Failed...");
    }
    vTaskDelete(NULL);
}

void app_main(void) {
    // 1. Initialize NVS (Required for Wi-Fi)
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    // 2. Initialize Wi-Fi
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL, NULL);
    esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL, NULL);

    wifi_config_t wifi_config = {
        .sta = { .ssid = WIFI_SSID, .password = WIFI_PASS },
    };
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());

    // 3. Initialize LED Strip
    led_strip_config_t strip_config = { .strip_gpio_num = RGB_LED_PIN, .max_leds = 1 };
    led_strip_rmt_config_t rmt_config = { .resolution_hz = 10 * 1000 * 1000 };
    ESP_ERROR_CHECK(led_strip_new_rmt_device(&strip_config, &rmt_config, &led_strip));

    // Optional: Trigger OTA task based on a condition (e.g., button press or timer)
    // xTaskCreate(&ota_task, "ota_task", 8192, NULL, 5, NULL);

    // 4. Main Loop
    static int led_state = 0;
    while (1) {
        led_state += 1;
        if (led_state == 1) {
            led_strip_set_pixel(led_strip, 50, 0, 0, 0); // Red
        } else if (led_state == 2) {
            led_strip_set_pixel(led_strip, 0, 50, 0, 0); // Green
        } else if (led_state == 3) {
            led_strip_set_pixel(led_strip, 0, 0, 50, 0); // Blue
            led_state = 0;
        } else {
            led_strip_clear(led_strip);
        }
        led_strip_refresh(led_strip);
        
        printf("Heartbeat: System Nominal\n");
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}