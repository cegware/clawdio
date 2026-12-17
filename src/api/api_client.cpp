#include "api_client.h"
#include "../config/config.h"
#include "../config/secrets.h"
#include "../state/app_state.h"
#include "../state/state_machine.h"
#include "../display/display_engine.h"
#include "../utils/debug.h"

#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Arduino.h>
#include <WiFiUdp.h>

// =============================================================
// API Client Implementation
// =============================================================

static HTTPClient _http;
static WiFiUDP _udp;
static String _dynamic_endpoint = "";
static const int DISCOVERY_PORT = 52944;

// True when secrets.h sets a real endpoint (anything but the example address).
static bool has_fixed_endpoint() {
    return strlen(API_ENDPOINT) > 0 && strstr(API_ENDPOINT, "192.168.1.100") == nullptr;
}

void ApiClient::init() {
    LOG_API("API Client initialized");
    LOG_API("Default Endpoint: %s", API_ENDPOINT);
}

bool ApiClient::discover_server() {
    if (_dynamic_endpoint.length() > 0) return true;

    // A fixed endpoint in secrets.h wins: UDP broadcast does not cross
    // subnets/VLANs, so waiting for discovery there only delays every reconnect.
    if (has_fixed_endpoint()) {
        _dynamic_endpoint = API_ENDPOINT;
        LOG_API("Using fixed endpoint: %s", API_ENDPOINT);
        return true;
    }

    LOG_API("Starting UDP Discovery...");
    DisplayEngine::update_notification(L("Procurando PC...", "Searching for PC..."));
    
    _udp.begin(DISCOVERY_PORT);
    
    // Broadcast discover message
    IPAddress broadcastIp(255, 255, 255, 255);
    _udp.beginPacket(broadcastIp, DISCOVERY_PORT);
    _udp.print("CLAWDIO_DISCOVER");
    _udp.endPacket();
    
    // Wait for response up to 2 seconds
    uint32_t start = millis();
    while (millis() - start < 2000) {
        int packetSize = _udp.parsePacket();
        if (packetSize) {
            char buf[64];
            int len = _udp.read(buf, sizeof(buf) - 1);
            if (len > 0) {
                buf[len] = '\0';
                String msg = String(buf);
                if (msg.startsWith("CLAWDIO_HERE:")) {
                    // "CLAWDIO_HERE:" is 13 chars (was 14 for the old "CLAUDIAL_HERE:" prefix).
                    String portStr = msg.substring(13);
                    _dynamic_endpoint = "http://" + _udp.remoteIP().toString() + ":" + portStr + "/api/status";
                    LOG_API("Discovered server: %s", _dynamic_endpoint.c_str());
                    DisplayEngine::update_notification("");
                    _udp.stop();
                    return true;
                }
            }
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    
    LOG_API("Discovery timeout.");
    DisplayEngine::update_notification(L("PC Nao Encontrado", "PC Not Found"));
    _udp.stop();
    return false;
}

void ApiClient::reset_discovery() {
    _dynamic_endpoint = "";
}

bool ApiClient::fetch_status() {
    if (g_app_data.wifi_status != APP_WIFI_CONNECTED) {
        return false;
    }
    
    if (_dynamic_endpoint.length() == 0) {
        if (!discover_server()) {
            // "PC OFFLINE" — identical in both languages, still routed
            // through L() for consistency/searchability.
            strncpy(g_app_data.last_error, L("PC OFFLINE", "PC OFFLINE"), sizeof(g_app_data.last_error));
            g_app_data.activity = ACTIVITY_ERROR;
            return false;
        }
    }
    
    _http.begin(_dynamic_endpoint);
    _http.setTimeout(API_TIMEOUT_MS);
    
    int httpCode = _http.GET();
    
    if (httpCode != HTTP_CODE_OK) {
        LOG_API("HTTP error: %d", httpCode);
        _http.end();
        g_app_data.tokens.valid = false;
        // "DAEMON OFFLINE" — identical in both languages, still routed
        // through L() for consistency/searchability.
        strncpy(g_app_data.last_error, L("DAEMON OFFLINE", "DAEMON OFFLINE"), sizeof(g_app_data.last_error));
        g_app_data.activity = ACTIVITY_ERROR;
        DisplayEngine::update_notification(L("DAEMON OFFLINE", "DAEMON OFFLINE"));
        return false;
    }
    
    String payload = _http.getString();
    _http.end();
    
    // Parse JSON response
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, payload);
    
    if (err) {
        LOG_API("JSON parse error: %s", err.c_str());
        g_app_data.activity = ACTIVITY_ERROR;
        return false;
    }
    
    // Extract fields: {"s":45, "sr":120, "w":28, "wr":7200, "pi":60, "ok":true, "st":false, "act":"idle", "src":"jsonl"}
    if (doc["s"].is<uint8_t>()) {
        uint8_t new_s = doc["s"].as<uint8_t>();
        if (g_app_data.tokens.session_pct >= 20 && new_s < 10) {
            g_app_data.weekly_reset = true;
        }
        g_app_data.tokens.session_pct = new_s;
    }
    if (doc["sr"].is<uint32_t>()) g_app_data.tokens.session_reset_min = doc["sr"].as<uint32_t>();
    
    if (doc["w"].is<uint8_t>()) {
        uint8_t new_w = doc["w"].as<uint8_t>();
        if (g_app_data.tokens.weekly_pct >= 20 && new_w < 10) {
            g_app_data.weekly_reset = true;
        }
        g_app_data.tokens.weekly_pct = new_w;
    }
    if (doc["wr"].is<uint32_t>()) g_app_data.tokens.weekly_reset_min = doc["wr"].as<uint32_t>();
    if (doc["pi"].is<uint32_t>()) g_app_data.tokens.poll_interval_sec = doc["pi"].as<uint32_t>();
    if (doc["ok"].is<bool>()) g_app_data.tokens.valid = doc["ok"].as<bool>();
    if (doc["st"].is<bool>()) g_app_data.tokens.stale = doc["st"].as<bool>();

    // GUI-configurable usage-% thresholds (Settings page). Omitted entirely
    // by payloads that don't set them (e.g. the CLI) - the field just keeps
    // whatever it was (config.h's TOKEN_*_PCT on first boot), same pattern
    // as 'lang' below.
    if (doc["twp"].is<uint8_t>()) g_app_data.tokens.warning_pct = doc["twp"].as<uint8_t>();
    if (doc["tlp"].is<uint8_t>()) g_app_data.tokens.low_pct = doc["tlp"].as<uint8_t>();
    if (doc["tcp"].is<uint8_t>()) g_app_data.tokens.critical_pct = doc["tcp"].as<uint8_t>();
    
    if (doc["src"].is<const char*>()) {
        strncpy(g_app_data.tokens.source, doc["src"].as<const char*>(), sizeof(g_app_data.tokens.source) - 1);
        g_app_data.tokens.source[sizeof(g_app_data.tokens.source) - 1] = '\0';
    } else {
        strcpy(g_app_data.tokens.source, "api");
    }

    // 'lang': UI language ("pt"/"en") for on-screen text. Omitted payloads
    // (e.g. from the CLI, which has no language concept) leave the current
    // value untouched rather than resetting to the default — a single
    // dropped/malformed packet shouldn't flip the language back.
    if (doc["lang"].is<const char*>()) {
        strncpy(g_app_data.lang, doc["lang"].as<const char*>(), sizeof(g_app_data.lang) - 1);
        g_app_data.lang[sizeof(g_app_data.lang) - 1] = '\0';
    }

    g_app_data.last_error[0] = '\0';
    bool has_error = false;
    if (doc["err"].is<const char*>()) {
        const char* err_str = doc["err"].as<const char*>();
        strncpy(g_app_data.last_error, err_str, sizeof(g_app_data.last_error) - 1);
        g_app_data.last_error[sizeof(g_app_data.last_error) - 1] = '\0';
        has_error = true;
    } 
    
    bool act_is_idle = true;
    if (doc["act"].is<const char*>()) {
        const char* act_str = doc["act"].as<const char*>();
        if (strcmp(act_str, "thinking") == 0) { g_app_data.activity = ACTIVITY_THINKING; act_is_idle = false; }
        else if (strcmp(act_str, "reading") == 0) { g_app_data.activity = ACTIVITY_READING; act_is_idle = false; }
        else if (strcmp(act_str, "writing") == 0) { g_app_data.activity = ACTIVITY_WRITING; act_is_idle = false; }
        else if (strcmp(act_str, "building") == 0) { g_app_data.activity = ACTIVITY_BUILDING; act_is_idle = false; }
        else if (strcmp(act_str, "done") == 0) { g_app_data.activity = ACTIVITY_DONE; act_is_idle = false; }
    }

    if (doc["det"].is<const char*>()) {
        strncpy(g_app_data.activity_detail, doc["det"].as<const char*>(), sizeof(g_app_data.activity_detail) - 1);
        g_app_data.activity_detail[sizeof(g_app_data.activity_detail) - 1] = '\0';
    } else {
        g_app_data.activity_detail[0] = '\0';
    }

    // Priority: Local Activity > Error > Idle
    if (act_is_idle) {
        if (has_error) {
            if (strcmp(g_app_data.last_error, "rate_limit") == 0) {
                g_app_data.activity = ACTIVITY_RATE_LIMIT;
            } else if (strcmp(g_app_data.last_error, "token_expired") == 0 ||
                       strcmp(g_app_data.last_error, "no_token") == 0) {
                g_app_data.activity = ACTIVITY_LOGIN_REQUIRED;
            } else {
                g_app_data.activity = ACTIVITY_ERROR;
            }
        } else {
            g_app_data.activity = ACTIVITY_IDLE;
        }
    }

    // Feed raw session+weekly telemetry to the display engine — it alone
    // decides which pair of values (session vs weekly) to render, so the
    // label/number/arc/timer can never end up showing mismatched data.
    DisplayEngine::update_tokens(g_app_data.tokens);

    g_app_data.tokens.fresh = true;
    g_app_data.last_api_update_ms = millis();
    
    if (!g_app_data.tokens.valid) {
        if (strcmp(g_app_data.last_error, "token_expired") == 0 ||
            strcmp(g_app_data.last_error, "no_token") == 0) {
            DisplayEngine::update_notification(L("FACA LOGIN", "LOGIN REQUIRED"));
        } else {
            DisplayEngine::update_notification(L("FALHA NA AUTH", "Auth FAILED"));
        }
    } else if (g_app_data.tokens.stale) {
        DisplayEngine::update_notification(L("DADOS DESATUALIZADOS", "Data STALE"));
    } else {
        DisplayEngine::update_notification("");
    }
    
    LOG_API("Status: 5h=%d%% (reset %luh %02lum), 7d=%d%%",
            g_app_data.tokens.session_pct,
            g_app_data.tokens.session_reset_min / 60, g_app_data.tokens.session_reset_min % 60,
            g_app_data.tokens.weekly_pct);

    // Control-panel debug override: force any single state on screen
    // (act/s/w above still get applied normally — this just controls what
    // the state machine + display show). "auto" hands control back.
    if (doc["dbg_state"].is<const char*>()) {
        const char* dbg = doc["dbg_state"].as<const char*>();
        if (strcmp(dbg, "auto") == 0) {
            StateMachine::exit_debug_override();
        } else {
            app_state_t forced = StateMachine::parse_state_key(dbg);
            if (forced != STATE_COUNT) {
                StateMachine::enter_debug_state(forced);
            }
        }
    }

    return true;
}
