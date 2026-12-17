#pragma once
#include <Arduino.h>

// =============================================================
// Debug Logging — Compile-time on/off
// =============================================================

#define DEBUG_ENABLED  1

#if DEBUG_ENABLED
    // Serial is only "true" once a host has the USB serial port open, so never
    // block on it: with no monitor attached the firmware would hang here forever.
    #define DBG_INIT(baud)     do { Serial.begin(baud); Serial.setTxTimeoutMs(0); \
                                    uint32_t _t0 = millis(); \
                                    while (!Serial && millis() - _t0 < 1500) { delay(10); } } while (0)
    #define DBG(tag, fmt, ...) Serial.printf("[%8lu][%-6s] " fmt "\n", millis(), tag, ##__VA_ARGS__)
    #define DBG_PLAIN(fmt, ...) Serial.printf(fmt, ##__VA_ARGS__)
#else
    #define DBG_INIT(baud)
    #define DBG(tag, fmt, ...)
    #define DBG_PLAIN(fmt, ...)
#endif

// Module-level convenience macros
#define LOG_WIFI(fmt, ...)  DBG("WIFI",  fmt, ##__VA_ARGS__)
#define LOG_API(fmt, ...)   DBG("API",   fmt, ##__VA_ARGS__)
#define LOG_ANIM(fmt, ...)  DBG("ANIM",  fmt, ##__VA_ARGS__)
#define LOG_DISP(fmt, ...)  DBG("DISP",  fmt, ##__VA_ARGS__)
#define LOG_STATE(fmt, ...) DBG("STATE", fmt, ##__VA_ARGS__)
#define LOG_SPRITE(fmt, ...) DBG("SPR",  fmt, ##__VA_ARGS__)
#define LOG_MAIN(fmt, ...)  DBG("MAIN",  fmt, ##__VA_ARGS__)
