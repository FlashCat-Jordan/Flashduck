#pragma once

#include <esp_http_server.h>

class FlashduckWebServer {
public:
    bool Start();
    // Stop the tuning page HTTP server and release its port (80/8080). Called
    // before the provisioning portal (which needs port 80) starts.
    void Stop();

private:
    httpd_handle_t server_ = nullptr;
    int port_ = 0;
};
