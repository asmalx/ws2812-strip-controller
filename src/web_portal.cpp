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
#if defined(ESP8266)
    WiFi.setSleepMode(WIFI_NONE_SLEEP);
#else
    WiFi.setSleep(false); // no modem sleep: the page answers fast
#endif
    WiFi.softAPConfig(ip_, ip_, IPAddress(255, 255, 255, 0));
    WiFi.softAP(ssid_, password_);
#if !defined(ESP8266)
    // Many ESP32-C3 "Super Mini" boards have a weak antenna design: at full
    // power the Wi-Fi often does not work. 8.5 dBm is enough for a room.
    WiFi.setTxPower(WIFI_POWER_8_5dBm);
#endif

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
    // "mode" is the mode on the strip now and "live" the settings it uses now
    // (random values near the user settings when "variation" > 0).
    // "modes" lists every mode with its settings; the page makes its controls
    // from it. "log": logarithmic slider. The JSON goes in parts (one per mode),
    // so that the ESP needs no big buffer.
    String json;
    json.reserve(700);
    json += '{';
    addNumber(json, "colorPeriodSec", settings_.colorPeriodSec);
    json += ',';
    addNumber(json, "modePeriodSec", settings_.modePeriodSec);
    json += ',';
    addNumber(json, "variation", settings_.variation);
    json += ',';
    addNumber(json, "modesMask", (long)settings_.modesMask);
    json += ',';
    addNumber(json, "mode", currentMode_);
    json += ",\"live\":[";
    for (uint8_t i = 0; i < MAX_PARAMS && MODES[currentMode_]->params[i].name; i++)
    {
        if (i)
            json += ',';
        json += liveParams_[i];
    }
    json += "],\"modes\":[";
    server_.setContentLength(CONTENT_LENGTH_UNKNOWN);
    server_.send(200, "application/json", json);

    for (uint8_t m = 0; m < MODE_COUNT; m++)
    {
        json = m ? ",{\"name\":\"" : "{\"name\":\"";
        json += MODES[m]->name;
        json += "\",\"params\":[";
        for (uint8_t i = 0; i < MAX_PARAMS && MODES[m]->params[i].name; i++)
        {
            const Param &p = MODES[m]->params[i];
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
            if (p.flags & PARAM_LOG)
                json += ",\"log\":true";
            json += '}';
        }
        json += "]}";
        server_.sendContent(json);
    }
    server_.sendContent("]}");
    server_.sendContent(""); // end of the chunked answer
}

void WebPortal::handleSet()
{
    if (server_.hasArg("cp"))
        settings_.setColorPeriod(server_.arg("cp").toInt());
    if (server_.hasArg("mp"))
        settings_.setModePeriod(server_.arg("mp").toInt());
    if (server_.hasArg("mask"))
        settings_.setModesMask(server_.arg("mask").toInt());
    if (server_.hasArg("var"))
        settings_.setVariation(server_.arg("var").toInt());

    // Mode settings: mode=N&p0=..&p1=..
    if (server_.hasArg("mode"))
    {
        const long mode = server_.arg("mode").toInt();
        char key[3] = {'p', '0', 0};
        for (uint8_t i = 0; i < MAX_PARAMS; i++)
        {
            key[1] = (char)('0' + i);
            if (mode >= 0 && mode < MODE_COUNT && server_.hasArg(key))
                settings_.setParam((uint8_t)mode, i, server_.arg(key).toInt());
        }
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
    // The web server only keeps headers listed in collectHeaders(), so
    // read the host with hostHeader(), not header("Host").
    if (server_.hostHeader() != ip_.toString())
    {
        redirectToPortal();
        return;
    }
    server_.send(404, "text/plain", "Not found");
}
