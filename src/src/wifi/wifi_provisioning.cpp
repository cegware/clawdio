#include "wifi_provisioning.h"
#include "../utils/debug.h"
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <esp_wifi.h>

namespace WifiProvisioning {

    static WebServer _server(80);
    static DNSServer _dns_server;
    static Preferences _prefs;
    static bool _is_running = false;
    static const byte DNS_PORT = 53;

    // Restart is deferred to tick() (see handleSave()) instead of being
    // called synchronously from inside the HTTP handler.
    static bool _restart_pending = false;
    static uint32_t _restart_at_ms = 0;

    static const char* AP_SSID = "ClawdIO-Setup";  // Open network, no password

    // Escapes a string for safe embedding inside a JSON string value —
    // SSIDs are arbitrary user-controlled bytes (quotes, backslashes,
    // control chars all legal in a WiFi SSID) and would otherwise corrupt
    // the /scan response and break the page's JSON.parse().
    static String _json_escape(const String& in) {
        String out;
        out.reserve(in.length() + 8);
        for (size_t i = 0; i < in.length(); i++) {
            char c = in[i];
            switch (c) {
                case '"':  out += "\\\""; break;
                case '\\': out += "\\\\"; break;
                case '\n': out += "\\n";  break;
                case '\r': out += "\\r";  break;
                case '\t': out += "\\t";  break;
                default:
                    if ((uint8_t)c < 0x20) {
                        char buf[8];
                        snprintf(buf, sizeof(buf), "\\u%04x", c);
                        out += buf;
                    } else {
                        out += c;
                    }
            }
        }
        return out;
    }

    // Nearby WiFi networks page shows, refreshed periodically by the client.
    static void handleScan() {
        int n = WiFi.scanComplete();
        if (n == WIFI_SCAN_FAILED) {
            WiFi.scanNetworks(true /* async */);
            _server.send(200, "application/json", "[]");
            return;
        }
        if (n == WIFI_SCAN_RUNNING) {
            _server.send(200, "application/json", "[]");
            return;
        }

        String json = "[";
        for (int i = 0; i < n; i++) {
            if (i > 0) json += ",";
            json += "{\"ssid\":\"" + _json_escape(WiFi.SSID(i)) + "\",\"rssi\":" + String(WiFi.RSSI(i)) + "}";
        }
        json += "]";

        WiFi.scanDelete();
        WiFi.scanNetworks(true); // kick off the next round for the next poll
        _server.send(200, "application/json", json);
    }

    static void handleLang() {
        if (_server.hasArg("v")) {
            String v = _server.arg("v");
            if (v == "en" || v == "pt") {
                save_lang_pref(v.c_str());
                _server.send(200, "text/plain", "ok");
                return;
            }
        }
        _server.send(400, "text/plain", "bad request");
    }

    static const char* _html_page = R"=====(
<!DOCTYPE html>
<html lang="pt-BR">
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>ClawdIO Setup</title>
    <style>
        :root { --bg: #000; --card: #0c0c0c; --accent: #fff; --accent-dim: #bbb; --text: #fff; --text-dim: #888; --border: #2a2a2a; }
        * { box-sizing: border-box; }
        body { font-family: 'Segoe UI', Tahoma, Geneva, Verdana, sans-serif; background: var(--bg); color: var(--text); display: flex; flex-direction: column; align-items: center; justify-content: center; min-height: 100vh; margin: 0; padding: 24px 12px; }
        .container { background: var(--card); padding: 28px; border-radius: 16px; box-shadow: 0 0 0 1px var(--border); width: 100%; max-width: 340px; border: 1px solid var(--border); }
        .logo { display: block; width: 160px; margin: 0 auto 12px; }
        h2 { text-align: center; color: var(--text); margin: 0 0 4px; font-size: 20px; }
        .subtitle { text-align: center; color: var(--text-dim); font-size: 13px; margin: 0 0 18px; }
        .lang-toggle { display: flex; justify-content: center; gap: 6px; margin-bottom: 18px; }
        .lang-btn { background: transparent; border: 1px solid var(--border); color: var(--text-dim); padding: 5px 14px; border-radius: 20px; font-size: 12px; font-weight: 600; cursor: pointer; }
        .lang-btn.active { background: var(--accent); color: #000; border-color: var(--accent); }
        label { font-weight: 600; font-size: 13px; margin-bottom: 6px; display: block; color: var(--text-dim); }
        input[type="text"], input[type="password"] { width: 100%; padding: 12px; margin-bottom: 16px; border: 1px solid var(--border); border-radius: 8px; box-sizing: border-box; font-size: 15px; background: #000; color: var(--text); }
        input::placeholder { color: #555; }
        button[type="submit"] { width: 100%; background: var(--accent); color: #000; border: none; padding: 14px; font-size: 15px; border-radius: 8px; cursor: pointer; font-weight: bold; transition: background 0.2s; }
        button[type="submit"]:hover { background: var(--accent-dim); }
        .networks { max-height: 160px; overflow-y: auto; border: 1px solid var(--border); border-radius: 8px; margin-bottom: 16px; }
        .net-item { display: flex; align-items: center; justify-content: space-between; gap: 10px; padding: 10px 12px; cursor: pointer; border-bottom: 1px solid var(--border); font-size: 14px; }
        .net-item:last-child { border-bottom: none; }
        .net-item:hover { background: #1a1a1a; }
        .net-name { overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
        .net-bar { width: 34px; height: 6px; background: #2a2a2a; border-radius: 3px; flex-shrink: 0; overflow: hidden; }
        .net-bar i { display: block; height: 100%; background: var(--accent); }
        .scanning { padding: 14px; text-align: center; color: var(--text-dim); font-size: 13px; }
        .rescan { text-align: right; margin: -10px 0 14px; }
        .rescan a { color: var(--text-dim); font-size: 12px; cursor: pointer; text-decoration: underline; }
    </style>
</head>
<body>
    <div class="container">
        <img class="logo" src="data:image/png;base64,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" alt="ANTHRIVE">
        <h2 data-i18n="title">Configurar WiFi</h2>
        <p class="subtitle" data-i18n="subtitle">Conecte o ClawdIO a sua rede</p>

        <div class="lang-toggle">
            <button type="button" class="lang-btn" id="btn-pt" onclick="applyLang('pt')">PT</button>
            <button type="button" class="lang-btn" id="btn-en" onclick="applyLang('en')">EN</button>
        </div>

        <label data-i18n="networks">Redes encontradas</label>
        <div class="networks" id="networks">
            <div class="scanning" data-i18n="scanning">Procurando redes...</div>
        </div>
        <div class="rescan"><a onclick="pollNetworks()" data-i18n="rescan">Atualizar</a></div>

        <form action="/save" method="POST">
            <label for="ssid" data-i18n="ssid_label">Rede WiFi (SSID)</label>
            <input type="text" id="ssid" name="ssid" required data-i18n-placeholder="ssid_placeholder" placeholder="Nome da rede">

            <label for="pass" data-i18n="pass_label">Senha</label>
            <input type="password" id="pass" name="pass" data-i18n-placeholder="pass_placeholder" placeholder="Deixe em branco se for aberta">

            <button type="submit" data-i18n="submit">Salvar e Conectar</button>
        </form>
    </div>

    <script>
        const I18N = {
            pt: {
                title: "Configurar WiFi", subtitle: "Conecte o ClawdIO a sua rede",
                networks: "Redes encontradas", scanning: "Procurando redes...", rescan: "Atualizar",
                ssid_label: "Rede WiFi (SSID)", ssid_placeholder: "Nome da rede",
                pass_label: "Senha", pass_placeholder: "Deixe em branco se for aberta",
                submit: "Salvar e Conectar"
            },
            en: {
                title: "Setup WiFi", subtitle: "Connect ClawdIO to your network",
                networks: "Networks found", scanning: "Scanning for networks...", rescan: "Refresh",
                ssid_label: "WiFi network (SSID)", ssid_placeholder: "Network name",
                pass_label: "Password", pass_placeholder: "Leave blank if open",
                submit: "Save & Connect"
            }
        };
        let currentLang = (navigator.language || "pt").toLowerCase().startsWith("en") ? "en" : "pt";
        let lastNetworks = [];

        function applyLang(lang) {
            currentLang = lang;
            document.querySelectorAll("[data-i18n]").forEach(function (el) {
                el.textContent = I18N[lang][el.getAttribute("data-i18n")];
            });
            document.querySelectorAll("[data-i18n-placeholder]").forEach(function (el) {
                el.placeholder = I18N[lang][el.getAttribute("data-i18n-placeholder")];
            });
            document.getElementById("btn-pt").classList.toggle("active", lang === "pt");
            document.getElementById("btn-en").classList.toggle("active", lang === "en");
            document.documentElement.lang = lang === "en" ? "en" : "pt-BR";
            fetch("/lang?v=" + lang).catch(function () {});
        }

        function signalPct(rssi) {
            var pct = Math.round(((rssi + 90) / 60) * 100);
            return Math.max(6, Math.min(100, pct));
        }

        function renderNetworks(list) {
            var el = document.getElementById("networks");
            if (!list.length) {
                el.innerHTML = '<div class="scanning">' + I18N[currentLang].scanning + '</div>';
                return;
            }
            list.sort(function (a, b) { return b.rssi - a.rssi; });
            el.innerHTML = "";
            list.forEach(function (net) {
                var item = document.createElement("div");
                item.className = "net-item";
                var name = document.createElement("span");
                name.className = "net-name";
                name.textContent = net.ssid;
                var bar = document.createElement("span");
                bar.className = "net-bar";
                var fill = document.createElement("i");
                fill.style.width = signalPct(net.rssi) + "%";
                bar.appendChild(fill);
                item.appendChild(name);
                item.appendChild(bar);
                item.onclick = function () { document.getElementById("ssid").value = net.ssid; };
                el.appendChild(item);
            });
        }

        function pollNetworks() {
            fetch("/scan").then(function (r) { return r.json(); }).then(function (list) {
                if (list.length) lastNetworks = list;
                renderNetworks(list.length ? list : lastNetworks);
            }).catch(function () {});
        }

        applyLang(currentLang);
        pollNetworks();
        setInterval(pollNetworks, 3000);
    </script>
</body>
</html>
)=====";

    static void handleRoot() {
        _server.send(200, "text/html", _html_page);
    }

    static void handleSave() {
        if (_server.hasArg("ssid")) {
            String ssid = _server.arg("ssid");
            String pass = _server.hasArg("pass") ? _server.arg("pass") : "";

            save_credentials(ssid.c_str(), pass.c_str());

            char lang[3] = "pt";
            get_lang_pref(lang, sizeof(lang));
            bool en = (strcmp(lang, "en") == 0);

            String title = en ? "Credentials saved!" : "Credenciais salvas!";
            String body = en
                ? ("<p>ClawdIO will restart and try connecting to <b>" + ssid + "</b>.</p><p>You can close this page.</p>")
                : ("<p>O ClawdIO vai reiniciar e tentar conectar a rede <b>" + ssid + "</b>.</p><p>Pode fechar esta pagina.</p>");

            String success_html =
                "<html><head><meta name='viewport' content='width=device-width, initial-scale=1.0'>"
                "<style>body{font-family:sans-serif;text-align:center;padding:40px 24px;background:#000;color:#fff;}"
                "h2{color:#fff;}</style></head><body><h2>" + title + "</h2>" + body + "</body></html>";
            _server.send(200, "text/html", success_html);

            // Don't call ESP.restart() synchronously here — this handler runs
            // nested inside _server.handleClient(), and restarting while a
            // background WiFi.scanNetworks() (used by the network picker) is
            // still in flight is a known ESP32 AP+STA hang: the response
            // never fully flushes and the device just sits there instead of
            // rebooting. Cancel the scan, drop back to plain AP (no more STA
            // scanning needed once we're about to reboot), and let tick()
            // fire the actual restart on a later loop iteration once we're
            // safely back outside the WebServer's own call stack.
            WiFi.scanDelete();
            WiFi.mode(WIFI_AP);
            _restart_pending = true;
            _restart_at_ms = millis() + 1500;
        } else {
            _server.send(400, "text/plain", "Missing SSID");
        }
    }

    static void handleNotFound() {
        // Redirect to root for captive portal
        _server.sendHeader("Location", String("http://") + _server.client().localIP().toString(), true);
        _server.send(302, "text/plain", "");
    }

    void start() {
        if (_is_running) return;

        LOG_WIFI("Starting AP Mode: %s", AP_SSID);

        // AP+STA (not plain AP) so the station radio can scan for nearby
        // networks — powers the setup page's network picker — while the
        // softAP keeps serving the portal at the same time.
        WiFi.mode(WIFI_AP_STA);
        WiFi.softAP(AP_SSID);  // Open network — no password, zero setup friction
        WiFi.scanNetworks(true /* async */);

        delay(500); // Give AP some time to stabilize

        IPAddress IP = WiFi.softAPIP();
        LOG_WIFI("AP IP address: %s", IP.toString().c_str());

        // Setup DNS Server for Captive Portal
        _dns_server.start(DNS_PORT, "*", IP);

        // Setup Web Server
        _server.on("/", handleRoot);
        _server.on("/save", handleSave);
        _server.on("/scan", handleScan);
        _server.on("/lang", handleLang);
        _server.onNotFound(handleNotFound); // Catch-all for captive portal
        _server.begin();

        _is_running = true;
        LOG_WIFI("Provisioning server started");
    }

    void stop() {
        if (!_is_running) return;
        _server.stop();
        _dns_server.stop();
        WiFi.scanDelete();
        WiFi.softAPdisconnect(true);
        _is_running = false;
        LOG_WIFI("Provisioning server stopped");
    }

    void tick() {
        if (_is_running) {
            _dns_server.processNextRequest();
            _server.handleClient();
        }
        if (_restart_pending && (int32_t)(millis() - _restart_at_ms) >= 0) {
            LOG_WIFI("Restarting to apply new WiFi credentials...");
            ESP.restart();
        }
    }

    bool has_credentials() {
        _prefs.begin("wifi", true); // Read-only
        bool has_ssid = _prefs.isKey("ssid");
        _prefs.end();
        return has_ssid;
    }

    bool get_credentials(char* ssid, size_t ssid_len, char* password, size_t pass_len) {
        _prefs.begin("wifi", true); // Read-only
        if (!_prefs.isKey("ssid")) {
            _prefs.end();
            return false;
        }

        String s = _prefs.getString("ssid", "");
        String p = _prefs.getString("pass", "");
        _prefs.end();

        if (s.length() == 0) return false;

        strncpy(ssid, s.c_str(), ssid_len - 1);
        ssid[ssid_len - 1] = '\0';

        strncpy(password, p.c_str(), pass_len - 1);
        password[pass_len - 1] = '\0';

        return true;
    }

    void save_credentials(const char* ssid, const char* password) {
        _prefs.begin("wifi", false); // Read/Write
        _prefs.putString("ssid", ssid);
        _prefs.putString("pass", password);
        _prefs.end();
        LOG_WIFI("Credentials saved to NVS");
    }

    void clear_credentials() {
        _prefs.begin("wifi", false);
        _prefs.remove("ssid");
        _prefs.remove("pass");
        _prefs.end();
        LOG_WIFI("Credentials cleared from NVS");
    }

    // Own NVS namespace ("prefs"), separate from "wifi", so a
    // clear_credentials() (WiFi reset / setup fallback) never touches it.
    bool has_lang_pref() {
        _prefs.begin("prefs", true);
        bool has = _prefs.isKey("lang");
        _prefs.end();
        return has;
    }

    bool get_lang_pref(char* lang, size_t lang_len) {
        _prefs.begin("prefs", true);
        if (!_prefs.isKey("lang")) {
            _prefs.end();
            return false;
        }
        String l = _prefs.getString("lang", "");
        _prefs.end();

        if (l.length() == 0) return false;

        strncpy(lang, l.c_str(), lang_len - 1);
        lang[lang_len - 1] = '\0';
        return true;
    }

    void save_lang_pref(const char* lang) {
        _prefs.begin("prefs", false);
        _prefs.putString("lang", lang);
        _prefs.end();
        LOG_WIFI("Language preference saved to NVS: %s", lang);
    }

} // namespace WifiProvisioning
