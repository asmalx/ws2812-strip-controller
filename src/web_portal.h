#pragma once
#include <Arduino.h>
#include <DNSServer.h>
#include <ESP8266WebServer.h>
#include <ESP8266WiFi.h>
#include "settings.h"

// Wi-Fi access point with a captive portal and the settings page.
class WebPortal
{
public:
    WebPortal(const char *ssid, const char *password);

    void begin();  // start the AP, DNS and HTTP servers
    void handle(); // call from loop()

    Settings settings() const { return settings_; }

private:
    void handleState();
    void handleSet();
    void redirectToPortal();
    void handleNotFound();

    const char *ssid_;
    const char *password_;
    const IPAddress ip_{192, 168, 4, 1};

    DNSServer dns_;
    ESP8266WebServer server_{80};
    Settings settings_;
};
