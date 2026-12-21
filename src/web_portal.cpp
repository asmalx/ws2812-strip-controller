#include "web_portal.h"
#include "modes.h"
#include "web_page.h"

static const uint8_t DNS_PORT = 53;

WebPortal::WebPortal(const char *ssid, const char *password)
    : ssid_(ssid), password_(password)
{
}

void WebPortal::begin()
{
    WiFi.mode(WIFI_AP);
    WiFi.setSleepMode(WIFI_NONE_SLEEP);
    WiFi.softAPConfig(ip_, ip_, IPAddress(255, 255, 255, 0));
    WiFi.softAP(ssid_, password_);

    // Answer every DNS query with our IP, so any address opens the portal.
    dns_.setErrorReplyCode(DNSReplyCode::NoError);
    dns_.start(DNS_PORT, "*", ip_);

    server_.on("/", [this]() { server_.send_P(200, "text/html", WEB_PAGE); });
    server_.on("/state", [this]() { handleState(); });
    server_.on("/set", [this]() { handleSet(); });

    // Connectivity-check URLs of Android, Apple and Windows: redirect them,
    // so the OS shows the "sign in to network" page.
    const char *probes[] = {"/generate_204", "/gen_204", "/hotspot-detect.html",
                            "/library/test/success.html", "/ncsi.txt",
                            "/connecttest.txt", "/fwlink"};
    for (const char *uri : probes)
        server_.on(uri, [this]() { redirectToPortal(); });

    server_.onNotFound([this]() { handleNotFound(); });
    server_.begin();
}

void WebPortal::handle()
{
    dns_.processNextRequest();
    server_.handleClient();
}

void WebPortal::handleState()
{
    // The first four keys are the same as in the first firmware version.
    // "modes" lists the mode names; the page makes one checkbox per name.
    String json;
    json.reserve(160);
    json += "{\"smoothness\":" + String(settings_.frameRateHz);
    json += ",\"colorPeriodSec\":" + String(settings_.colorPeriodSec);
    json += ",\"modePeriodSec\":" + String(settings_.modePeriodSec);
    json += ",\"modesMask\":" + String(settings_.modesMask);
    json += ",\"modes\":[";
    for (uint8_t i = 0; i < MODE_COUNT; i++)
    {
        if (i > 0)
            json += ',';
        json += '"';
        json += MODES[i].name;
        json += '"';
    }
    json += "]}";
    server_.send(200, "application/json", json);
}

void WebPortal::handleSet()
{
    if (server_.hasArg("sp"))
        settings_.setFrameRate(server_.arg("sp").toInt());
    if (server_.hasArg("cp"))
        settings_.setColorPeriod(server_.arg("cp").toInt());
    if (server_.hasArg("mp"))
        settings_.setModePeriod(server_.arg("mp").toInt());
    if (server_.hasArg("mask"))
        settings_.setModesMask(server_.arg("mask").toInt());
    server_.send(200, "text/plain", "OK");
}

void WebPortal::redirectToPortal()
{
    server_.sendHeader("Location", String("http://") + ip_.toString() + "/", true);
    server_.send(302, "text/plain", "");
}

void WebPortal::handleNotFound()
{
    // A request for another host is a captive-portal case: redirect it.
    // ESP8266WebServer only keeps headers listed in collectHeaders(), so
    // read the host with hostHeader(), not header("Host").
    if (server_.hostHeader() != ip_.toString())
    {
        redirectToPortal();
        return;
    }
    server_.send(404, "text/plain", "Not found");
}
