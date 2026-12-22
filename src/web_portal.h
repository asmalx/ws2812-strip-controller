#pragma once
#include <Arduino.h>
#include <DNSServer.h>
#include "settings.h"

#if defined(ESP8266)
#include <ESP8266WebServer.h>
#include <ESP8266WiFi.h>
using HttpServer = ESP8266WebServer;
#else // ESP32 family (ESP32-C3)
#include <WebServer.h>
#include <WiFi.h>
using HttpServer = WebServer;
#endif

// Wi-Fi access point with a captive portal and the settings page.
class WebPortal
{
public:
    WebPortal(const char *ssid, const char *password);

    void begin();  // start the AP, DNS and HTTP servers
    void handle(); // call from loop()

    const Settings &settings() const { return settings_; }

    // The mode that the strip shows now; /state reports it.
    // The mode on the strip now, and the settings it uses now (Animation::params()).
    void setCurrentMode(uint8_t mode, const int16_t *params)
    {
        currentMode_ = mode;
        memcpy(liveParams_, params, sizeof(liveParams_));
    }

    // A mode that the user wants to see now (the "show" button), or -1.
    // Each request is returned once.
    int takeShowRequest();

private:
    void handleState();
    void handleSet();
    void redirectToPortal();
    void handleNotFound();

    const char *ssid_;
    const char *password_;
    const IPAddress ip_{192, 168, 4, 1};

    DNSServer dns_;
    HttpServer server_{80};
    Settings settings_;
    uint8_t currentMode_ = 0;
    int16_t liveParams_[MAX_PARAMS] = {};
    int showRequest_ = -1;
};
