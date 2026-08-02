#include "contextual_messenger.h"
#include "display_engine.h"
#include "../wifi/wifi_provisioning.h"
#include <Arduino.h>
#include <string.h>

namespace ContextualMessenger {

    static uint32_t _last_rotate_ms = 0;
    static uint8_t _msg_index = 0;
    static app_state_t _current_state = STATE_BOOT;

    // Once a device-level language preference is saved (via the setup portal's
    // language toggle), g_app_data.lang is fixed to it. Until then, nobody
    // knows what language the person setting this device up reads — so the
    // pre-connection states (boot/connecting/wifi setup) alternate PT/EN
    // instead of silently defaulting to Portuguese.
    static bool _lang_locked = false;

    static bool _is_pre_connection_state(app_state_t state) {
        return state == STATE_BOOT || state == STATE_CONNECTING_WIFI || state == STATE_WIFI_SETUP;
    }

    // Last real activity_detail string actually shown, so tick() only
    // touches the display when it changes instead of redrawing every tick.
    static char _last_shown_detail[32] = "";

    static bool _is_activity_state(app_state_t state) {
        return state == STATE_THINKING || state == STATE_READING ||
               state == STATE_WORKING || state == STATE_COMPILING;
    }

    // Time between message rotations (ms)
    static const uint32_t ROTATE_INTERVAL_MS = 4000;

    // Message lists — every state the mascot narrates has both a PT and EN
    // variant, picked at lookup time via _pick() below. Arrays have static
    // storage duration at namespace scope, so language selection can't be
    // baked in at initialization — it has to be a runtime check against
    // g_app_data.lang on every call, to pick up a language change live.
    static const char* msg_idle_pt[] = { "", "Tudo tranquilo!", "Pronto pra ajudar", "" };
    static const char* msg_idle_en[] = { "", "All quiet!", "Ready to help", "" };
    static const char* msg_thinking_pt[] = { "Pensando...", "Hmm...", "Processando..." };
    static const char* msg_thinking_en[] = { "Thinking...", "Hmm...", "Processing..." };
    static const char* msg_working_pt[] = { "Escrevendo...", "Quase la...", "Codando..." };
    static const char* msg_working_en[] = { "Writing...", "Almost there...", "Coding..." };
    static const char* msg_reading_pt[] = { "Lendo...", "Analisando...", "Estudando..." };
    static const char* msg_reading_en[] = { "Reading...", "Analyzing...", "Studying..." };
    static const char* msg_compiling_pt[] = { "Compilando...", "Testando...", "Rodando..." };
    static const char* msg_compiling_en[] = { "Compiling...", "Testing...", "Running..." };
    // Language-neutral, shared for both — no translation needed.
    static const char* msg_sleeping[] = { "Zzz...", "...", "Zzz..." };
    static const char* msg_sad_pt[] = { "Tokens baixos...", "Economiza ai..." };
    static const char* msg_sad_en[] = { "Low tokens...", "Save some..." };
    static const char* msg_error_pt[] = { "Ops...", "Algo errou", "Verificando..." };
    static const char* msg_error_en[] = { "Oops...", "Something's wrong", "Checking..." };
    static const char* msg_rate_limited_pt[] = { "CALMA AI! (429)", "Esperando...", "Ja ja volta" };
    static const char* msg_rate_limited_en[] = { "EASY THERE! (429)", "Waiting...", "Back soon..." };
    static const char* msg_login_required_pt[] = { "FACA LOGIN", "Rode: claude login", "Sem token..." };
    static const char* msg_login_required_en[] = { "LOGIN REQUIRED", "Run: claude login", "No token..." };
    static const char* msg_connecting_pt[] = { "CONECTANDO...", "Buscando WiFi...", "Quase la..." };
    static const char* msg_connecting_en[] = { "CONNECTING...", "Looking for WiFi...", "Almost there..." };
    static const char* msg_wifi_setup_pt[] = { "Conecte em:", "ClawdIO-Setup", "Rede aberta", "Abra navegador" };
    static const char* msg_wifi_setup_en[] = { "Connect to:", "ClawdIO-Setup", "Open network", "Open browser" };
    static const char* msg_love_morning_pt[] = { "Bom dia!", "Senti saudade!" };
    static const char* msg_love_morning_en[] = { "Good morning!", "Missed you!" };
    static const char* msg_love_afternoon_pt[] = { "Boa tarde!", "Que bom te ver!" };
    static const char* msg_love_afternoon_en[] = { "Good afternoon!", "Great to see you!" };
    static const char* msg_love_night_pt[] = { "Boa noite!", "Trabalhando tarde?" };
    static const char* msg_love_night_en[] = { "Good evening!", "Working late?" };
    static const char* msg_celebration_pt[] = { "RESET! \\o/", "Tokens CHEIOS!" };
    static const char* msg_celebration_en[] = { "RESET! \\o/", "TOKENS FULL!" };
    static const char* msg_cool_pt[] = { "B)", "Suave..." };
    static const char* msg_cool_en[] = { "B)", "Smooth..." };

    // Picks the PT or EN variant of a message array based on g_app_data.lang
    // and writes its length into `count` — the common body every bilingual
    // case in get_messages_for_state() below shares.
    template <size_t N>
    static const char** _pick(const char* (&pt)[N], const char* (&en)[N], uint8_t& count) {
        count = N;
        return (strcmp(g_app_data.lang, "en") == 0) ? en : pt;
    }

    static const char** get_messages_for_state(app_state_t state, uint8_t& count) {
        switch (state) {
            case STATE_IDLE: return _pick(msg_idle_pt, msg_idle_en, count);
            case STATE_THINKING: return _pick(msg_thinking_pt, msg_thinking_en, count);
            case STATE_WORKING: return _pick(msg_working_pt, msg_working_en, count);
            case STATE_READING: return _pick(msg_reading_pt, msg_reading_en, count);
            case STATE_COMPILING: return _pick(msg_compiling_pt, msg_compiling_en, count);
            case STATE_SLEEPING: count = sizeof(msg_sleeping)/sizeof(msg_sleeping[0]); return msg_sleeping;
            case STATE_LOW_TOKENS:
            case STATE_SAD: return _pick(msg_sad_pt, msg_sad_en, count);
            case STATE_ERROR: return _pick(msg_error_pt, msg_error_en, count);
            case STATE_RATE_LIMITED: return _pick(msg_rate_limited_pt, msg_rate_limited_en, count);
            case STATE_LOGIN_REQUIRED: return _pick(msg_login_required_pt, msg_login_required_en, count);
            case STATE_CONNECTING_WIFI: return _pick(msg_connecting_pt, msg_connecting_en, count);
            case STATE_WIFI_SETUP: return _pick(msg_wifi_setup_pt, msg_wifi_setup_en, count);
            case STATE_LOVE: {
                time_t now;
                struct tm timeinfo;
                time(&now);
                localtime_r(&now, &timeinfo);

                if (timeinfo.tm_year > (2020 - 1900)) { // time is set
                    if (timeinfo.tm_hour < 12) {
                        return _pick(msg_love_morning_pt, msg_love_morning_en, count);
                    } else if (timeinfo.tm_hour < 18) {
                        return _pick(msg_love_afternoon_pt, msg_love_afternoon_en, count);
                    } else {
                        return _pick(msg_love_night_pt, msg_love_night_en, count);
                    }
                }

                // Default if time not set
                return _pick(msg_love_morning_pt, msg_love_morning_en, count);
            }
            case STATE_CELEBRATION: return _pick(msg_celebration_pt, msg_celebration_en, count);
            case STATE_COOL: return _pick(msg_cool_pt, msg_cool_en, count);
            default: count = 0; return nullptr;
        }
    }

    void init() {
        _last_rotate_ms = millis();
        _msg_index = 0;

        char saved_lang[3];
        if (WifiProvisioning::has_lang_pref() && WifiProvisioning::get_lang_pref(saved_lang, sizeof(saved_lang))) {
            strncpy(g_app_data.lang, saved_lang, sizeof(g_app_data.lang) - 1);
            g_app_data.lang[sizeof(g_app_data.lang) - 1] = '\0';
            _lang_locked = true;
        }
    }

    void on_state_change(app_state_t new_state) {
        _current_state = new_state;
        _msg_index = 0;
        _last_rotate_ms = millis();
        _last_shown_detail[0] = '\0';

        // Real, specific detail from the daemon (e.g. "Lendo main.py") beats
        // the generic canned message ("Lendo...") whenever it's available —
        // this is what makes the mascot feel like it knows what it's doing
        // instead of just narrating its own state name.
        if (_is_activity_state(new_state) && g_app_data.activity_detail[0] != '\0') {
            strncpy(_last_shown_detail, g_app_data.activity_detail, sizeof(_last_shown_detail) - 1);
            _last_shown_detail[sizeof(_last_shown_detail) - 1] = '\0';
            DisplayEngine::update_notification(_last_shown_detail);
            return;
        }

        uint8_t count;
        const char** msgs = get_messages_for_state(_current_state, count);

        // Use focus mode text directly if in focus mode, else use notification
        if (msgs && count > 0) {
            // Wait, DisplayEngine::set_focus_mode overwrites the text, but notification handles non-focus mode
            DisplayEngine::update_notification(msgs[0]);
        } else {
            DisplayEngine::update_notification("");
        }
    }

    void tick() {
        // Real detail takes over the notification line entirely while it's
        // available, updating live as soon as it changes rather than waiting
        // for the canned rotation's 4s cadence. Falls back to the canned
        // messages below whenever the daemon has nothing specific to show
        // (e.g. genuine internal reasoning has no file/command to report).
        if (_is_activity_state(_current_state) && g_app_data.activity_detail[0] != '\0') {
            if (strcmp(_last_shown_detail, g_app_data.activity_detail) != 0) {
                strncpy(_last_shown_detail, g_app_data.activity_detail, sizeof(_last_shown_detail) - 1);
                _last_shown_detail[sizeof(_last_shown_detail) - 1] = '\0';
                DisplayEngine::update_notification(_last_shown_detail);
            }
            return;
        }
        if (_last_shown_detail[0] != '\0') {
            _last_shown_detail[0] = '\0';
        }

        uint32_t now = millis();
        if (now - _last_rotate_ms >= ROTATE_INTERVAL_MS) {
            _last_rotate_ms = now;

            // No saved preference yet — alternate PT/EN each rotation on the
            // states a first-time setup actually sees, so it reads in
            // *some* language the person understands instead of always PT.
            if (!_lang_locked && _is_pre_connection_state(_current_state)) {
                bool was_en = (strcmp(g_app_data.lang, "en") == 0);
                strncpy(g_app_data.lang, was_en ? "pt" : "en", sizeof(g_app_data.lang) - 1);
                g_app_data.lang[sizeof(g_app_data.lang) - 1] = '\0';
            }

            uint8_t count;
            const char** msgs = get_messages_for_state(_current_state, count);

            if (msgs && count > 0) {
                _msg_index = (_msg_index + 1) % count;
                DisplayEngine::update_notification(msgs[_msg_index]);

                // If it's a focus mode state that requires rotation (like WIFI_SETUP)
                if (_current_state == STATE_WIFI_SETUP || _current_state == STATE_CONNECTING_WIFI) {
                    DisplayEngine::set_focus_mode(true, msgs[_msg_index]);
                }
            }
        }
    }

} // namespace ContextualMessenger
