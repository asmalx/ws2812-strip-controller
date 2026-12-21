// Day and night: a full day in a loop. Night with faint stars, then a
// red-orange sunrise at the "horizon" (LED 0), a bright warm day with a soft
// glow around the sun and slow light clouds, a sunset, and night again.
// With a long cycle it can be a gentle wake-up light.
//
// Settings: 0 cycle (s), 1 stars (% of the LEDs), 2 sun size (LEDs),
//           3 clouds (%), 4 cloud speed (noise speed).
#include "kit.h"

namespace
{
// Sun height: Q12, -4096 (midnight) .. 4096 (noon).
constexpr int32_t SUN_ONE = 4096;
constexpr int32_t sunAt(int32_t hundredths) { return hundredths * SUN_ONE / 100; }

const Rgb NIGHT = {3, 4, 16};
const Rgb DAWN = {180, 40, 10};
const Rgb MORNING = {255, 140, 40};
const Rgb DAY = {255, 210, 150};
const Rgb HORIZON = {255, 60, 0};
const Rgb CLOUD = {255, 245, 235};
const Rgb STAR = {200, 200, 255};
const Rgb SUN_LOW = {255, 80, 0};
const Rgb SUN_HIGH = {255, 240, 200};

uint32_t dayMs;       // time in the cycle
uint32_t twinkle;     // star twinkle phase, 1/1000 of an angle step
uint32_t starSeed;

// 0..255 smooth step from x = e0 to x = e1 (e0 > e1 also works).
uint8_t smoothstep(int32_t e0, int32_t e1, int32_t x)
{
    int32_t t = (x - e0) * 256 / (e1 - e0);
    if (t <= 0)
        return 0;
    if (t >= 256)
        return 255;
    const int32_t s = t * t * (768 - 2 * t) >> 16;
    return (uint8_t)(s > 255 ? 255 : s);
}

// e^-x for x in Q8 (256 = 1), result 0..256.
uint16_t expNeg(uint32_t xQ8)
{
    const uint32_t y = xQ8 * 369 >> 8; // x * log2(e), Q8
    const uint32_t whole = y >> 8;
    if (whole >= 9)
        return 0;
    const uint32_t f = y & 0xFF;
    // 2^-f ~ 1 - 0.6565 f + 0.1565 f^2, Q16
    const uint32_t p = 65536 - (f * 43025 >> 8) + (f * f * 10257 >> 16);
    return (uint16_t)((p >> whole) >> 8);
}

// Random-looking but fixed bits for LED i.
uint32_t hashLed(uint32_t i)
{
    uint32_t x = i * 2654435761UL + starSeed;
    x ^= x >> 15;
    x *= 2246822519UL;
    x ^= x >> 13;
    return x;
}

// Sky colour for the sun height.
Rgb sky(int32_t sun)
{
    if (sun < sunAt(-15))
        return NIGHT;
    if (sun < sunAt(5))
        return mixColor(NIGHT, DAWN, smoothstep(sunAt(-15), sunAt(5), sun));
    if (sun < sunAt(30))
        return mixColor(DAWN, MORNING, smoothstep(sunAt(5), sunAt(30), sun));
    return mixColor(MORNING, DAY, smoothstep(sunAt(30), sunAt(80), sun));
}

void render(const Frame &f, Rgb *out)
{
    const uint32_t cycleMs = (uint32_t)f.params[0] * 1000;
    if (f.start)
    {
        dayMs = cycleMs * 15 / 100; // start in the night, before the sunrise
        twinkle = 0;
        starSeed = (uint32_t)randomRange(*f.rng, 0, 65535) << 16 | (uint32_t)randomRange(*f.rng, 0, 65535);
    }
    dayMs = (dayMs + f.dtMs) % cycleMs;
    twinkle = (twinkle + 31291UL * f.dtMs) % 65536000UL; // 3 rad/s

    // -cos: -1 at midnight, 1 at noon. Angle: dayMs / cycle * 65536.
    const uint16_t angle = (uint16_t)((dayMs << 12) / (cycleMs >> 4));
    const int32_t sun = -cos16(angle) >> 3; // Q12
    const Rgb base = sky(sun);
    const int32_t up = sun > 0 ? sun : 0;
    const int32_t n1 = f.ledCount > 1 ? f.ledCount - 1 : 1;
    const int32_t sunX = n1 * up >> 4; // Q8: the sun goes up from LED 0

    // Near the horizon the sky is redder at dawn and dusk.
    const uint8_t horizon = (uint8_t)(smoothstep(sunAt(-20), 0, sun) * (255 - smoothstep(sunAt(20), sunAt(60), sun)) >> 8);
    // The day look (flat light, sun glow, clouds) comes in from sun 0.3 to 0.5.
    const uint8_t day = smoothstep(sunAt(30), sunAt(50), sun);
    const uint8_t sunFade = smoothstep(sunAt(-10), sunAt(5), sun);
    const Rgb sunColor = mixColor(SUN_LOW, SUN_HIGH, smoothstep(0, sunAt(50), sun));
    const uint8_t starLight = smoothstep(sunAt(-10), sunAt(-30), sun);
    const uint8_t starLimit = (uint8_t)(f.params[1] * 255 / 100);
    const uint16_t starPhase = (uint16_t)(twinkle / 1000);
    const uint32_t clouds = (uint32_t)f.params[3] * day * 256 / 100 >> 8; // 0..255

    const int32_t radius = f.params[2] * 256;           // Q8
    const uint32_t invRadius = (1UL << 24) / radius;     // d / radius = d * invRadius >> 16 (Q8)
    const uint32_t heightStep = (256UL << 16) / n1;      // i * heightStep >> 16 = height, Q8 0..256
    // The sun glow on the day sky: e^-(d / (n/3))^2.
    const uint32_t invGlow = (3UL << 16) / f.ledCount;   // d * invGlow >> 16, Q8

    for (uint8_t i = 0; i < f.ledCount; i++)
    {
        const uint32_t h = i * heightStep >> 16; // 0..256
        Rgb color = mixColor(base, HORIZON, (uint8_t)(153 * expNeg(h * 4) * horizon >> 16));

        // Night and twilight: lighter near the horizon. Day: lighter near the sun, light clouds.
        const uint32_t night = 89 + (166 * (256 - h) >> 8); // 0.35 + 0.65 (1 - h)
        int32_t d = i * 256 - sunX;
        if (d < 0)
            d = -d;
        uint32_t light = night;
        if (day > 0)
        {
            const uint32_t g = (uint32_t)d * invGlow >> 16;
            const uint32_t glow = g < 768 ? expNeg(g * g >> 8) : 0; // 0..256
            const int32_t c = ((int32_t)f.coarse[i] + f.fine[i] - 3900) >> 2; // cloud where the noise is high
            const uint32_t cloud = (c < 0 ? 0 : c > 255 ? 255 : c) * clouds >> 8;
            color = mixColor(color, CLOUD, (uint8_t)cloud);
            uint32_t bright = 222 + (33 * glow >> 8) + (cloud >> 3);
            if (bright > 255)
                bright = 255;
            light = night + ((bright - night) * day >> 8);
        }
        out[i] = scaleColor(color, (uint8_t)light);

        if (sunFade > 0 && d < radius) // the sun: a bright disc
        {
            const uint32_t r = 256 - ((uint32_t)d * invRadius >> 16); // 1 - d / radius
            addLight(out, f.ledCount, i, sunColor, (uint8_t)((r * r >> 8) * sunFade >> 8));
        }
        if (starLight > 0)
        {
            const uint32_t bits = hashLed(i);
            if ((bits & 0xFF) < starLimit)
            {
                const int32_t tw = 128 + (sin16((uint16_t)((bits >> 8) + starPhase)) >> 8); // 0..256
                addLight(out, f.ledCount, i, STAR, (uint8_t)(64 * tw * starLight >> 16)); // 0.25 at the most
            }
        }
    }
}
} // namespace

// {name, min, max, default, decimals, flags, random min, random max}
extern const Mode DAY_AND_NIGHT = {"day and night", render,
    {{"cycle (s)", 10, 600, 60, 0, PARAM_LOG, 30, 120},
     {"stars (%)", 0, 30, 8, 0, 0, 4, 15},
     {"sun size (LEDs)", 2, 12, 4, 0, 0, 3, 6},
     {"clouds (%)", 0, 100, 40, 0, 0, 20, 60},
     {"cloud speed (rows/s)", 1, 2000, 150, 2, PARAM_LOG | PARAM_NOISE_SPEED, 60, 300}}};
