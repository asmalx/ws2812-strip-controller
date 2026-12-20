#pragma once
#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <DNSServer.h>

struct LedSettings
{
    // Periods in seconds (UI semantics; not guaranteed precise).
    // smoothness: is a mode smoothness
    // colorPeriodSec: how long a full hue cycle takes
    // modePeriodSec:  how long each mode stays active before switching
    uint8_t smoothness = 1;   // 1..255
    uint16_t colorPeriodSec = 6;   // 1..1800
    uint16_t modePeriodSec  = 10;  // 1..3600

    // Bitmask for enabled modes (bit0..bit2). Never allowed to be 0.
    uint8_t modesMask = 0x01;
};

class AccessPoint
{
public:
    AccessPoint(const char* ssid, const char* pass);

    void begin();
    void handle();

    LedSettings getSettingsSnapshot() const;

private:
    void setupRoutes();

    void handleRoot();
    void handleState();
    void handleSet();

    // Captive portal helpers
    bool isCaptivePortalRequest_() const;
    void handleCaptivePortal_();
    void handleNotFound_();

    static uint16_t clampU16_(long v, uint16_t lo, uint16_t hi);

private:
    const char* ssid_;
    const char* pass_;

    IPAddress apIp_{192, 168, 4, 1};
    IPAddress netmask_{255, 255, 255, 0};

    DNSServer dns_;
    ESP8266WebServer server_{80};

    LedSettings settings_;
};
