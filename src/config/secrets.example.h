#pragma once

// =============================================================
// WiFi & API Credentials
//
// Copy this file to "secrets.h" (same folder) and fill in your
// own values. secrets.h is gitignored and must never be committed.
// =============================================================

#define WIFI_SSID       "your-wifi-ssid"
#define WIFI_PASSWORD   "your-wifi-password"

// API endpoint — the local daemon's HTTP server (host running ClawdIO Desktop / cli.py).
// Leave the port as-is unless you changed CLAWDIO_PORT.
// Example: "http://192.168.1.100:52943/api/status"
#define API_ENDPOINT    "http://192.168.1.100:52943/api/status"
