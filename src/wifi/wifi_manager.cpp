#include "wifi_manager.h"
#include "wifi_provisioning.h"
#include "../config/secrets.h"
#include "../config/config.h"
#include "../state/app_state.h"
#include "../utils/debug.h"

#include <WiFi.h>

// =============================================================
// WiFi Manager Implementation
// =============================================================

static bool _initialized = false;

void WiFiManager::init() {
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    _initialized = true;
    LOG_WIFI("WiFi Manager initialized");
}

void WiFiManager::connect() {
    if (!_initialized) init();
    
    char ssid[64] = {0};
    char pass[64] = {0};
    
    if (WifiProvisioning::has_credentials()) {
        WifiProvisioning::get_credentials(ssid, sizeof(ssid), pass, sizeof(pass));
    } else {
        // Fallback to secrets.h or enter setup mode if secrets are default
        if (strlen(WIFI_SSID) > 0 && strcmp(WIFI_SSID, "YOUR_WIFI_SSID") != 0 &&
            strcmp(WIFI_SSID, "your-wifi-ssid") != 0) {
            strncpy(ssid, WIFI_SSID, sizeof(ssid) - 1);
            strncpy(pass, WIFI_PASSWORD, sizeof(pass) - 1);
        } else {
            LOG_WIFI("No credentials found, entering setup mode");
            g_app_data.wifi_status = APP_WIFI_NEEDS_SETUP;
            return;
        }
    }
    
    LOG_WIFI("Connecting to: %s", ssid);
    g_app_data.wifi_status = APP_WIFI_CONNECTING;
    
    WiFi.begin(ssid, pass);
    
    // Wait up to 10 seconds for connection
    uint32_t start = millis();
    while (WiFi.status() != WL_CONNECTED && (millis() - start) < WIFI_RETRY_DELAY_MS) {
        delay(100);
    }
    
    if (WiFi.status() == WL_CONNECTED) {
        g_app_data.wifi_status = APP_WIFI_CONNECTED;
        LOG_WIFI("Connected! IP: %s, RSSI: %d dBm", 
                 WiFi.localIP().toString().c_str(), WiFi.RSSI());
                 
        // Sync time for contextual greetings (timezone set in config.h)
        configTzTime(TIME_ZONE, "pool.ntp.org");
    } else {
        g_app_data.wifi_status = APP_WIFI_FAILED;
        LOG_WIFI("Connection failed (status: %d)", WiFi.status());
    }
}

void WiFiManager::disconnect() {
    WiFi.disconnect();
    g_app_data.wifi_status = APP_WIFI_OFF;
    LOG_WIFI("Disconnected");
}

bool WiFiManager::is_connected() {
    bool connected = (WiFi.status() == WL_CONNECTED);
    
    // Update shared state
    if (connected && g_app_data.wifi_status != APP_WIFI_CONNECTED) {
        g_app_data.wifi_status = APP_WIFI_CONNECTED;
    } else if (!connected && g_app_data.wifi_status == APP_WIFI_CONNECTED) {
        g_app_data.wifi_status = APP_WIFI_FAILED;
    }
    
    return connected;
}

uint8_t WiFiManager::get_status() {
    return (uint8_t)g_app_data.wifi_status;
}

int8_t WiFiManager::get_rssi() {
    return WiFi.RSSI();
}
