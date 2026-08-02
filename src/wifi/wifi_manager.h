#pragma once

#include <stdint.h>

// WiFi Manager — Connection and reconnection logic

namespace WiFiManager {
    void init();
    void connect();
    void disconnect();
    bool is_connected();
    uint8_t get_status();  // 0=off, 1=connecting, 2=connected, 3=failed
    int8_t get_rssi();
}
