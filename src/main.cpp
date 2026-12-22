// WS2812 strip controller: ESP8266 / ESP32-C3 glue for the 'effects' library.
#include <Arduino.h>
#include <NeoPixelBus.h>
#include "animation.h"
#include "web_portal.h"

// ---- Configuration ---------------------------------------------------------
constexpr uint8_t LED_COUNT = 99;
constexpr uint32_t RANDOM_SEED = 21;
// Frames per second sent to the strip. The speed setting does not change it:
// slow speeds move the noise by a fraction of a row per frame.
constexpr uint32_t FRAME_RATE_HZ = 50;
constexpr uint32_t FRAME_US = 1000000UL / FRAME_RATE_HZ;

// Wi-Fi access point. Set the real credentials in secrets.ini (git-ignored):
// copy secrets.ini.example to secrets.ini and edit it.
#ifndef AP_SSID
#define AP_SSID "LED-Config"
#endif
#ifndef AP_PASS
#warning "AP_PASS is not set: using the placeholder password. Create secrets.ini."
#define AP_PASS "change-me-please"
#endif
static_assert(sizeof(AP_PASS) - 1 >= 8 && sizeof(AP_PASS) - 1 <= 63,
              "AP_PASS must have 8..63 characters (WPA2), otherwise softAP() fails");

// ---- Objects ---------------------------------------------------------------
#if defined(ESP8266)
// The ESP8266 DMA method always sends data on GPIO3 (RX0).
NeoPixelBus<NeoGrbFeature, NeoEsp8266Dma800KbpsMethod> strip(LED_COUNT);
#else
// ESP32-C3: the RMT peripheral sends the data, on any GPIO. Default: GPIO10.
// Do not use GPIO2, 8 or 9 (boot pins) or 18, 19 (USB).
#ifndef LED_PIN
#define LED_PIN 10
#endif
NeoPixelBus<NeoGrbFeature, NeoEsp32Rmt0Ws2812xMethod> strip(LED_COUNT, LED_PIN);
#endif
WebPortal portal(AP_SSID, AP_PASS);
Animation *animation = nullptr; // created in setup(), when millis() is valid

static uint32_t nextFrameUs = 0;

#ifdef BUTTON_PIN
// A press of the board button starts the next checked mode with random
// settings, as the mode cycle does (Animation::next()). The status LED, if
// the board has one, blinks once. BUTTON_PIN: input, LOW when pressed.
constexpr uint32_t DEBOUNCE_MS = 30;
constexpr uint32_t BLINK_MS = 80;
static uint32_t ledOffMs = 0;

static void statusLed(bool on)
{
#ifdef STATUS_LED_PIN
    digitalWrite(STATUS_LED_PIN, on ? LOW : HIGH); // the LED lights when the pin is LOW
#else
    (void)on;
#endif
}

static void pollButton()
{
    static bool down = false;
    static uint32_t changedMs = 0;
    const uint32_t nowMs = millis();
    const bool pressed = digitalRead(BUTTON_PIN) == LOW;
    if (pressed != down && nowMs - changedMs >= DEBOUNCE_MS) // ignore contact bounce
    {
        down = pressed;
        changedMs = nowMs;
        if (pressed)
        {
            animation->next();
            statusLed(true);
            ledOffMs = nowMs + BLINK_MS;
        }
    }
    if (ledOffMs && (int32_t)(nowMs - ledOffMs) >= 0)
    {
        statusLed(false);
        ledOffMs = 0;
    }
}
#endif

static void showFrame()
{
    Rgb colors[LED_COUNT];
    animation->render(colors);
    for (uint8_t i = 0; i < LED_COUNT; i++)
        strip.SetPixelColor(i, RgbColor(colors[i].r, colors[i].g, colors[i].b));
    strip.Show();
}

void setup()
{
    strip.Begin(); // configures DMA / RMT: must run after the SDK is initialised
    strip.Show();
    portal.begin();

    animation = new Animation(LED_COUNT, RANDOM_SEED, millis());
    nextFrameUs = micros();

#ifdef BUTTON_PIN
    pinMode(BUTTON_PIN, INPUT_PULLUP);
#endif
#ifdef STATUS_LED_PIN
    pinMode(STATUS_LED_PIN, OUTPUT);
    digitalWrite(STATUS_LED_PIN, HIGH); // off
#endif
}

void loop()
{
    portal.handle();
#ifdef BUTTON_PIN
    pollButton();
#endif

    const uint32_t nowUs = micros();
    if ((int32_t)(nowUs - nextFrameUs) < 0)
        return;

    nextFrameUs += FRAME_US;
    // After a stall (Wi-Fi work), resync. Do not render a burst of catch-up frames.
    if ((int32_t)(nowUs - nextFrameUs) >= 0)
        nextFrameUs = nowUs + FRAME_US;

    const int show = portal.takeShowRequest();
    if (show >= 0)
        animation->show((uint8_t)show);
    animation->update(millis(), portal.settings());
    portal.setCurrentMode(animation->mode(), animation->params());
    showFrame();
}
