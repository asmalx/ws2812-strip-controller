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
static const uint8_t  yHz         = 30;    // field update frequency (fixed for now)
static const uint8_t  brightness  = 230;   // constant V

// Hue scale: 0..1535 (6*256)
static const uint16_t HSV_HUE_STEPS = 1536;
static const uint16_t HSV_HUE_MAX   = 1535;

// ------------------------ AP/UI ------------------------
// Captive portal AP
AccessPoint ap("LED-Config", "12345678");

// ------------------------ RNG / PERLIN / LED ------------------------
OneDimRandomGenerator* gen  = new LFSR32(21);
TwoDimRandomGenerator* gen2 = new PerlinNoise(gen, LEDS, CELL_COARSE);
TwoDimRandomGenerator* gen3 = new PerlinNoise(gen, LEDS, CELL_FINE);

// Keep constructor signature compatible (port ignored on ESP8266 DMA)
WS2812Driver* ledLineDriver = new WS2812Driver(0, 0, LEDS);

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
static uint16_t hueC      = 0;
static uint16_t hueTarget = 0;
static uint32_t lastHueUpdateMs = 0;

static void updateHueCenter(uint32_t tNow, uint16_t colorPeriodSec)
{
    // Transition time to new random hue center (seconds, not precise by design)
    uint32_t periodMs = (uint32_t)colorPeriodSec * 1000UL;
    if (periodMs < 1000UL) periodMs = 1000UL;

    static bool initialized = false;
    if (!initialized) {
        hueC = randHueCenter();
        hueTarget = randHueCenter();
        initialized = true;
    }
    if (hueC == hueTarget) hueTarget = randHueCenter();

    // Update step every 50ms to keep CPU predictable under Wi-Fi
    if ((tNow - lastHueUpdateMs) < 50) return;
    lastHueUpdateMs = tNow;

    int16_t d = (int16_t)hueTarget - (int16_t)hueC;
    if (d > (int16_t)(HSV_HUE_STEPS / 2))  d -= HSV_HUE_STEPS;
    if (d < (int16_t)(-HSV_HUE_STEPS / 2)) d += HSV_HUE_STEPS;

    uint32_t ticks = periodMs / 50UL;
    if (ticks < 1) ticks = 1;

    uint16_t ad = (d < 0) ? (uint16_t)(-d) : (uint16_t)d;
    uint16_t step = (uint16_t)(ad / ticks);
    if (step < 1) step = 1;

    if (d > 0) hueC = wrapHue1536((int32_t)hueC + step);
    else       hueC = wrapHue1536((int32_t)hueC - step);

    if (step >= ad) hueC = hueTarget;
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

static inline uint32_t yPeriodMicros(LedSettings s) {
    uint8_t hz = s.smoothness;
    if (hz < 5) hz = 5;
    if (hz > 300) hz = 300;
    return 1000000UL / (uint32_t)hz;
}

// ------------------------ MODE AUTO SWITCH (period in seconds) ------------------------
static uint32_t lastModeSwitchMs = 0;

// ------------------------ SETUP / LOOP ------------------------
void setup()
{
    ap.begin();

    hueC = randHueCenter();
    hueTarget = randHueCenter();
    lastHueUpdateMs = nowMs();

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
        nextYMicros += yPeriodMicros(s);

        if      (renderMode == MODE_CLOUD)       renderCloudFrame();
        else if (renderMode == MODE_BICOLOR_GAP) renderBicolorGapFrame();
        else                                     renderSatCloudFrame();
    }
}
