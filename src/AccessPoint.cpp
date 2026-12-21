#include "AccessPoint.h"

static const uint8_t DNS_PORT = 53;
static const char kIndexHtml[] PROGMEM = R"HTML(
<!doctype html>
<html>
<head>
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>LED Config</title>
  <style>
    body { font-family: sans-serif; margin: 16px; }
    .row { margin: 14px 0; }
    .label { display: block; margin-bottom: 6px; }
    input[type=range] { width: 100%; }
    .modes { display: grid; grid-template-columns: 1fr; gap: 8px; }
    .box { padding: 10px; border: 1px solid #ccc; border-radius: 10px; }
    .small { color:#555; font-size: 13px; }
  </style>
</head>
<body>
  <h2>ESP8266 LED Config</h2>
  <div class="small">
    Captive portal enabled: open any webpage after connecting to Wi-Fi.
  </div>

  <div class="row box">
    <span class="label">Smoothness (how gently colors switch): <b id="spVal">0</b></span>
    <input id="sp" type="range" min="1" max="255" value="6">
    <div class="small">Larger = smoother</div>
  </div>

  <div class="row box">
    <span class="label">Color switch period (seconds): <b id="cpVal">0</b>s</span>
    <input id="cp" type="range" min="1" max="1800" value="6">
    <div class="small">Larger = slower color change speed</div>
  </div>

  <div class="row box">
    <span class="label">Mode period (seconds per each mode): <b id="mpVal">0</b>s</span>
    <input id="mp" type="range" min="1" max="3600" value="10">
    <div class="small">How long the current mode stays active before switching</div>
  </div>

  <div class="row box">
    <div class="label">Modes</div>
    <div class="modes">
      <label><input id="m1" type="checkbox"> Mode 1 (color clouds)</label>
      <label><input id="m2" type="checkbox"> Mode 2 (color dichotomy)</label>
      <label><input id="m3" type="checkbox"> Mode 3 (hue clouds)</label>
    </div>
    <div class="small">At least one mode is always kept enabled.</div>
  </div>

<script>
async function getState() {
  const r = await fetch('/state', { cache: 'no-store' });
  const s = await r.json();
  sp.value = s.smoothness;
  cp.value = s.colorPeriodSec;
  mp.value = s.modePeriodSec;
  m1.checked = (s.modesMask & 1) !== 0;
  m2.checked = (s.modesMask & 2) !== 0;
  m3.checked = (s.modesMask & 4) !== 0;
  spVal.textContent = sp.value;
  cpVal.textContent = cp.value;
  mpVal.textContent = mp.value;
}

let t = null;
function scheduleSend() {
  if (t) clearTimeout(t);
  t = setTimeout(sendState, 120);
}

async function sendState() {
  const mask = (m1.checked?1:0) | (m2.checked?2:0) | (m3.checked?4:0);
  const url = `/set?sp=${sp.value}&cp=${cp.value}&mp=${mp.value}&mask=${mask}`;
  await fetch(url, { method: 'GET', cache: 'no-store' });
  spVal.textContent = sp.value;
  cpVal.textContent = cp.value;
  mpVal.textContent = mp.value;
}

sp.oninput = scheduleSend;
cp.oninput = scheduleSend;
mp.oninput = scheduleSend;
m1.onchange = scheduleSend;
m2.onchange = scheduleSend;
m3.onchange = scheduleSend;

getState();
</script>
</body>
</html>
)HTML";

AccessPoint::AccessPoint(const char *ssid, const char *pass)
    : ssid_(ssid), pass_(pass)
{
}

uint16_t AccessPoint::clampU16_(long v, uint16_t lo, uint16_t hi)
{
    if (v < (long)lo)
        return lo;
    if (v > (long)hi)
        return hi;
    return (uint16_t)v;
}

void AccessPoint::begin()
{
    WiFi.mode(WIFI_AP);
    WiFi.setSleepMode(WIFI_NONE_SLEEP);

    // Force deterministic AP IP (common captive-portal default).
    WiFi.softAPConfig(apIp_, apIp_, netmask_);
    WiFi.softAP(ssid_, pass_);

    // DNS: answer everything with our AP IP.
    dns_.setErrorReplyCode(DNSReplyCode::NoError);
    dns_.start(DNS_PORT, "*", apIp_);

    setupRoutes();
    server_.begin();
}

void AccessPoint::handle()
{
    dns_.processNextRequest();
    server_.handleClient();
}

LedSettings AccessPoint::getSettingsSnapshot() const
{
    return settings_;
}

void AccessPoint::setupRoutes()
{
    server_.on("/", [this]()
               { handleRoot(); });
    server_.on("/state", [this]()
               { handleState(); });
    server_.on("/set", [this]()
               { handleSet(); });

    // Common captive-portal probe URLs (different OSes).
    server_.on("/generate_204", [this]()
               { handleCaptivePortal_(); }); // Android
    server_.on("/gen_204", [this]()
               { handleCaptivePortal_(); }); // Android
    server_.on("/hotspot-detect.html", [this]()
               { handleCaptivePortal_(); }); // Apple
    server_.on("/library/test/success.html", [this]()
               { handleCaptivePortal_(); }); // Apple
    server_.on("/ncsi.txt", [this]()
               { handleCaptivePortal_(); }); // Windows
    server_.on("/connecttest.txt", [this]()
               { handleCaptivePortal_(); }); // Windows 10/11
    server_.on("/fwlink", [this]()
               { handleCaptivePortal_(); }); // Windows

    server_.onNotFound([this]()
                       { handleNotFound_(); });
}

void AccessPoint::handleRoot()
{
    server_.send_P(200, "text/html", kIndexHtml);
}

void AccessPoint::handleState()
{
    char buf[160];
    snprintf(buf, sizeof(buf),
             "{\"smoothness\":%u,\"colorPeriodSec\":%u,\"modePeriodSec\":%u,\"modesMask\":%u}",
             (unsigned)settings_.smoothness,
             (unsigned)settings_.colorPeriodSec,
             (unsigned)settings_.modePeriodSec,
             (unsigned)settings_.modesMask);

    server_.send(200, "application/json", buf);
}

void AccessPoint::handleSet()
{
    if (server_.hasArg("sp"))
    {
        settings_.smoothness = (uint8_t)clampU16_(server_.arg("sp").toInt(), 1, 255);
    }

    if (server_.hasArg("cp"))
    {
        settings_.colorPeriodSec = clampU16_(server_.arg("cp").toInt(), 1, 1800);
    }
    if (server_.hasArg("mp"))
    {
        settings_.modePeriodSec = clampU16_(server_.arg("mp").toInt(), 1, 3600);
    }
    if (server_.hasArg("mask"))
    {
        uint8_t mask = (uint8_t)clampU16_(server_.arg("mask").toInt(), 0, 7);
        if (mask == 0)
            mask = 0x01; // never allow "no modes"
        settings_.modesMask = mask;
    }

    server_.send(200, "text/plain", "OK");
}

void AccessPoint::handleCaptivePortal_()
{
    // 302 to root; OS captive portal helpers will open it.
    server_.sendHeader("Location", String("http://") + apIp_.toString() + "/", true);
    server_.send(302, "text/plain", "");
}

bool AccessPoint::isCaptivePortalRequest_() const
{
    // If the Host header is not our AP IP, the client is trying to reach some
    // other site: redirect it to our page (captive portal behaviour).
    // Note: hasHeader("Host") would always be false here because
    // ESP8266WebServer only stores headers registered via collectHeaders();
    // the Host header is exposed separately through hostHeader().
    return server_.hostHeader() != apIp_.toString();
}

void AccessPoint::handleNotFound_()
{
    if (isCaptivePortalRequest_())
    {
        handleCaptivePortal_();
        return;
    }
    server_.send(404, "text/plain", "Not found");
}
