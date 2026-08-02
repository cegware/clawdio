#pragma once

#include <Arduino.h>

namespace WifiProvisioning {

    // Start the AP and web server for configuration
    void start();

    // Stop the AP and web server
    void stop();

    // Run the provisioning loop
    void tick();

    // Check if credentials exist in NVS
    bool has_credentials();

    // Get the configured SSID and Password from NVS
    // Returns true if found and copied, false otherwise
    bool get_credentials(char* ssid, size_t ssid_len, char* password, size_t pass_len);

    // Save new credentials to NVS
    void save_credentials(const char* ssid, const char* password);

    // Clear credentials from NVS (for testing or reset)
    void clear_credentials();

    // --- Device-level language preference ---
    // Separate from WiFi credentials (own NVS namespace) so it survives a
    // clear_credentials() call and can be set independently from the setup
    // portal's language toggle, before/without submitting the WiFi form.

    // Check if a language preference has been saved
    bool has_lang_pref();

    // Get the saved language ("pt" or "en") into `lang`. Returns true if found.
    bool get_lang_pref(char* lang, size_t lang_len);

    // Save the language preference ("pt" or "en")
    void save_lang_pref(const char* lang);

} // namespace WifiProvisioning
