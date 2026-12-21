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

int WebPortal::takeShowRequest()
{
    const int request = showRequest_;
    showRequest_ = -1;
    return request;
}

// Add "key":value to a JSON object.
static void addNumber(String &json, const char *key, long value)
{
    json += '"';
    json += key;
    json += "\":";
    json += value;
}

void WebPortal::handleState()
{
    // "speed" is in 1/100 rows per second. "mode" is the mode on the strip now.
    // "modes" lists every mode with its settings; the page makes its controls from it.
    String json;
    json.reserve(2600);
    json += '{';
    addNumber(json, "speed", settings_.speed);
    json += ',';
    addNumber(json, "colorPeriodSec", settings_.colorPeriodSec);
    json += ',';
    addNumber(json, "modePeriodSec", settings_.modePeriodSec);
    json += ',';
    addNumber(json, "modesMask", settings_.modesMask);
    json += ',';
    addNumber(json, "mode", currentMode_);
    json += ",\"modes\":[";
    for (uint8_t m = 0; m < MODE_COUNT; m++)
    {
        json += m ? ",{\"name\":\"" : "{\"name\":\"";
        json += MODES[m].name;
        json += "\",\"params\":[";
        for (uint8_t i = 0; i < MAX_PARAMS && MODES[m].params[i].name; i++)
        {
            const Param &p = MODES[m].params[i];
            json += i ? ",{\"name\":\"" : "{\"name\":\"";
            json += p.name;
            json += "\",";
            addNumber(json, "min", p.min);
            json += ',';
            addNumber(json, "max", p.max);
            json += ',';
            addNumber(json, "decimals", p.decimals);
            json += ',';
            addNumber(json, "value", settings_.params[m][i]);
            json += '}';
        }
        json += "]}";
    }
    json += "]}";
    server_.send(200, "application/json", json);
}

void WebPortal::handleSet()
{
    if (server_.hasArg("sp"))
        settings_.setSpeed(server_.arg("sp").toInt());
    if (server_.hasArg("cp"))
        settings_.setColorPeriod(server_.arg("cp").toInt());
    if (server_.hasArg("mp"))
        settings_.setModePeriod(server_.arg("mp").toInt());
    if (server_.hasArg("mask"))
        settings_.setModesMask(server_.arg("mask").toInt());

    // Mode settings: mode=N&p0=..&p1=..
    if (server_.hasArg("mode"))
    {
        const long mode = server_.arg("mode").toInt();
        const char *keys[MAX_PARAMS] = {"p0", "p1", "p2", "p3"};
        for (uint8_t i = 0; i < MAX_PARAMS; i++)
            if (mode >= 0 && mode < MODE_COUNT && server_.hasArg(keys[i]))
                settings_.setParam((uint8_t)mode, i, server_.arg(keys[i]).toInt());
    }

    // show=N: show mode N now. It is also enabled, so that it stays on.
    if (server_.hasArg("show"))
    {
        const long mode = server_.arg("show").toInt();
        if (mode >= 0 && mode < MODE_COUNT)
        {
            settings_.setModesMask(settings_.modesMask | (1L << mode));
            showRequest_ = (int)mode;
        }
    }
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
