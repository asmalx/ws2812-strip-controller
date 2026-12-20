#include <Arduino.h>
#include "RandomGenerators.h"
#include "ws2812Driver.h"
#include "AccessPoint.h"

// ------------------------ CONFIG ------------------------
static const uint16_t LEDS = 99;

static const uint8_t  CELL_COARSE = 42;
static const uint8_t  CELL_FINE   = 11;

static const uint8_t  SAT_DEFAULT = 255;
static const uint16_t HUE_SPAN    = 50;    // +/- around center in cloud mode
static const uint8_t  brightness  = 230;   // constant V

// Hue scale: 0..1535 (6*256)
static const uint16_t HSV_HUE_STEPS = 1536;
static const uint16_t HSV_HUE_MAX   = 1535;

// ------------------------ AP/UI ------------------------
// Captive portal AP. Set the real credentials in secrets.ini (git-ignored):
// copy secrets.ini.example to secrets.ini and edit it.
#ifndef AP_SSID
#define AP_SSID "LED-Config"
#endif
#ifndef AP_PASS
#warning "AP_PASS is not set: using the placeholder password. Create secrets.ini."
#define AP_PASS "change-me-please"
#endif
static_assert(sizeof(AP_PASS) - 1 >= 8 && sizeof(AP_PASS) - 1 <= 63,
              "AP_PASS must be 8..63 characters (WPA2), otherwise softAP() fails");

AccessPoint ap(AP_SSID, AP_PASS);

// ------------------------ RNG / PERLIN / LED ------------------------
OneDimRandomGenerator* gen  = new LFSR32(21);
TwoDimRandomGenerator* gen2 = new PerlinNoise(gen, LEDS, CELL_COARSE);
TwoDimRandomGenerator* gen3 = new PerlinNoise(gen, LEDS, CELL_FINE);

// Created in setup(): NeoPixelBus::Begin() configures I2S/DMA and must not
// run from a global constructor, before the SDK is initialised.
WS2812Driver* ledLineDriver = nullptr;

// ------------------------ ARRAYS ------------------------
static uint16_t noiseArr1[LEDS];
static uint16_t noiseArr2[LEDS];

// ------------------------ MODES ------------------------
typedef enum { MODE_CLOUD = 0, MODE_BICOLOR_GAP = 1, MODE_SAT_CLOUD = 2 } RenderMode;
static uint8_t renderMode = MODE_CLOUD;

// ------------------------ TIME HELPERS ------------------------
static inline uint32_t nowMs() { return millis(); }

static inline uint16_t wrapHue1536(int32_t h) {
    while (h < 0) h += (int32_t)HSV_HUE_STEPS;
    while (h >= (int32_t)HSV_HUE_STEPS) h -= (int32_t)HSV_HUE_STEPS;
    return (uint16_t)h;
}

static inline uint16_t randHueCenter() {
    uint16_t hi = gen->nextUint8();
    uint16_t lo = gen->nextUint8();
    uint16_t x  = (hi << 8) | lo;
    return (uint16_t)((uint32_t)x * (uint32_t)HSV_HUE_MAX / 65535UL);
}

// ------------------------ HUE CENTER DRIFT ------------------------
// The theme hue moves from hueFrom to hueTarget along the shorter way round
// the colour wheel, taking exactly colorPeriodSec, with an ease-in/ease-out
// (smoothstep) curve. Then a new random target is chosen.
static uint16_t hueC      = 0;
static uint16_t hueFrom   = 0;
static uint16_t hueTarget = 0;
static uint32_t hueStartMs = 0;

// Shortest signed distance from a to b on the 0..1535 hue circle.
static inline int16_t hueDelta(uint16_t a, uint16_t b)
{
    int16_t d = (int16_t)b - (int16_t)a;
    if (d >  (int16_t)(HSV_HUE_STEPS / 2)) d -= HSV_HUE_STEPS;
    if (d < -(int16_t)(HSV_HUE_STEPS / 2)) d += HSV_HUE_STEPS;
    return d;
}

// smoothstep in Q16: p in [0..65536] -> 3p^2 - 2p^3, result in [0..65536]
static inline uint32_t smoothstepQ16(uint32_t p)
{
    const uint64_t p2 = ((uint64_t)p * p) >> 16;
    const uint64_t p3 = (p2 * p) >> 16;
    return (uint32_t)(3 * p2 - 2 * p3);
}

static void startHueTransition(uint32_t tNow)
{
    hueFrom = hueC;
    hueTarget = randHueCenter();
    hueStartMs = tNow;
}

static void updateHueCenter(uint32_t tNow, uint16_t colorPeriodSec)
{
    uint32_t periodMs = (uint32_t)colorPeriodSec * 1000UL;
    if (periodMs < 1000UL) periodMs = 1000UL;

    const uint32_t elapsed = tNow - hueStartMs;
    if (elapsed >= periodMs) {
        hueC = hueTarget;
        startHueTransition(tNow);
        return;
    }

    const uint32_t progress = (uint32_t)(((uint64_t)elapsed << 16) / periodMs);  // Q16
    const int32_t  d = hueDelta(hueFrom, hueTarget);
    const int32_t  off = (int32_t)(((int64_t)d * (int64_t)smoothstepQ16(progress)) >> 16);
    hueC = wrapHue1536((int32_t)hueFrom + off);
}

// ------------------------ FIELD -> OFFSET ------------------------
static inline int16_t sumToOffset(uint16_t sum) {
    // sum approx in [0..8190]; center at ~4095
    int16_t s = (int16_t)sum - 4095;          // ~[-4095..+4095]
    int32_t o = (int32_t)s * (int32_t)HUE_SPAN;
    o >>= 10;                                 // /1024 approx scale (matches your old intent)
    return (int16_t)o;                        // ~[-HUE_SPAN..+HUE_SPAN]
}

// ------------------------ RENDERERS ------------------------
static inline void sampleField() {
    gen2->nextSequence(noiseArr1);
    gen3->nextSequence(noiseArr2);
}

static void renderCloudFrame()
{
    sampleField();
    const uint8_t  sat = SAT_DEFAULT;
    const uint8_t  val = brightness;
    const uint16_t C   = hueC;

    for (uint16_t i = 0; i < LEDS; i++) {
        uint16_t sum = (uint16_t)(noiseArr1[i] + noiseArr2[i]);
        int16_t off  = sumToOffset(sum);
        uint16_t hue = wrapHue1536((int32_t)C + (int32_t)off);
        ledLineDriver->updBuffer((uint8)i, hue, sat, val);
    }
    ledLineDriver->refreshLeds();
}

static void renderBicolorGapFrame()
{
    sampleField();

    const uint16_t hueA = hueC;
    const uint16_t hueB = wrapHue1536((int32_t)hueC + (int32_t)(HSV_HUE_STEPS / 2));

    const uint8_t sat = SAT_DEFAULT;

    for (uint16_t i = 0; i < LEDS; i++) {
        uint16_t sum = (uint16_t)(noiseArr1[i] + noiseArr2[i]);
        int16_t  s   = (int16_t)sum - 4095;
        uint16_t u   = (s < 0) ? (uint16_t)(-s) : (uint16_t)s;

        // You had a dynamic brightness here; keep it (bounded)
        uint8_t val = (u > 100) ? (uint8_t)(u >> 4) : 1;
        ledLineDriver->updBuffer((uint8)i, (s < 0) ? hueA : hueB, sat, val);
    }
    ledLineDriver->refreshLeds();
}

static void renderSatCloudFrame()
{
    sampleField();

    const uint16_t hue = hueC;       // constant theme color
    const uint8_t  val = brightness;

    for (uint16_t i = 0; i < LEDS; i++) {
        uint16_t sum = (uint16_t)(noiseArr1[i] + noiseArr2[i]);
        // Map ~0..8190 -> ~0..511; clamp to 255
        uint16_t sat16 = sum >> 4;
        uint8_t sat = (sat16 > 255) ? 255 : (uint8_t)sat16;

        ledLineDriver->updBuffer((uint8)i, hue, sat, val);
    }
    ledLineDriver->refreshLeds();
}

// ------------------------ MODE SELECTION FROM MASK ------------------------
static inline uint8_t nextEnabledMode(uint8_t current, uint8_t mask)
{
    for (uint8_t i = 1; i <= 3; i++) {
        uint8_t m = (current + i) % 3;
        if (mask & (1u << m)) return m;
    }
    return 0; // mask should never be 0; AP code enforces this
}

// ------------------------ Y-AXIS SCHEDULER ------------------------
static uint32_t nextYMicros = 0;

// Frame rate in Hz comes from the UI "smoothness" value (1..255), min 5 Hz.
static inline uint32_t yPeriodMicros(const LedSettings& s) {
    uint8_t hz = s.smoothness;
    if (hz < 5) hz = 5;
    return 1000000UL / (uint32_t)hz;
}

// ------------------------ MODE AUTO SWITCH (period in seconds) ------------------------
static uint32_t lastModeSwitchMs = 0;

// ------------------------ SETUP / LOOP ------------------------
void setup()
{
    // Keep constructor signature compatible (port ignored on ESP8266 DMA)
    ledLineDriver = new WS2812Driver(0, 0, LEDS);

    ap.begin();

    hueC = randHueCenter();
    startHueTransition(nowMs());

    nextYMicros = micros();
    lastModeSwitchMs = nowMs();
}

void loop()
{
    ap.handle();

    const uint32_t tNow = nowMs();
    const LedSettings s = ap.getSettingsSnapshot();

    // Hue drift uses UI "color period seconds"
    updateHueCenter(tNow, s.colorPeriodSec);

    // Auto mode switching uses UI "mode period seconds" and enabled mask.
    // Measured from the last switch (not a precomputed deadline) so a shorter
    // period applies immediately; a mode unticked in the UI is left at once.
    uint32_t modePeriodMs = (uint32_t)s.modePeriodSec * 1000UL;
    if (modePeriodMs == 0) modePeriodMs = 1000UL;
    const bool currentDisabled = (s.modesMask & (1u << renderMode)) == 0;
    if (currentDisabled || (tNow - lastModeSwitchMs) >= modePeriodMs) {
        renderMode = nextEnabledMode(renderMode, s.modesMask);
        lastModeSwitchMs = tNow;
    }

    // Perlin Y motion at yHz
    const uint32_t nowUs = micros();
    if ((int32_t)(nowUs - nextYMicros) >= 0) {
        const uint32_t period = yPeriodMicros(s);
        nextYMicros += period;
        // If we fell behind (Wi-Fi work, frame-rate decrease), resync instead
        // of rendering a burst of catch-up frames.
        if ((int32_t)(nowUs - nextYMicros) >= 0) nextYMicros = nowUs + period;

        if      (renderMode == MODE_CLOUD)       renderCloudFrame();
        else if (renderMode == MODE_BICOLOR_GAP) renderBicolorGapFrame();
        else                                     renderSatCloudFrame();
    }
}
