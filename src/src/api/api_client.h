#pragma once

// API Client — HTTP client for fetching Claude status data

namespace ApiClient {
    void init();
    
    // Discover server via UDP broadcast
    bool discover_server();
    
    // Reset discovered endpoint
    void reset_discovery();
    
    // Fetch status from API endpoint
    // Returns true if successful and updates g_app_data
    bool fetch_status();
}
