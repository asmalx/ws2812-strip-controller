// Aurora: soft green and violet curtains move slowly and shimmer.
// Each curtain has a place, a width and a colour. It moves, grows bright and
// fades away; then a new one comes. Thin rays flicker inside the light.
//
// Settings: 0 curtains per 100 LEDs, 1 drift (1/10 LED/s), 2 shimmer (%: strength of the rays),
//           3 width (LEDs: average half width of a curtain).
#include "kit.h"

namespace
{
constexpr uint8_t MAX_CURTAINS = 16;
constexpr uint16_t GREEN = 540, TEAL = 700, VIOLET = 1250;
const uint16_t HUES[] = {GREEN, GREEN, GREEN, TEAL, VIOLET};

// Rays: two slow waves of different lengths that move apart.
// Angles: 65536 = one turn. Per LED: 0.9 and 0.37 rad. Per second: 2.3 and -1.1 rad.
constexpr uint16_t RAY_A_PER_LED = 9387, RAY_B_PER_LED = 3859;
constexpr uint32_t RAY_A_PER_S = 23991, RAY_B_PER_S = 65536 - 11474;

struct Curtain
{
    int32_t x;      // Q16 (Q8 is too coarse for slow curtains)
    uint16_t width; // Q8 half width, >= 1 LED
    int16_t v;      // Q8 LEDs per second
    Rgb color;
    uint16_t age;   // ms
    uint16_t life;  // ms
};

Curtain curtains[MAX_CURTAINS];
uint8_t curtainCount; // curtains that are set up
uint32_t rayA, rayB;  // ray phases, 1/1000 of an angle step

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

void newCurtain(const Frame &f, Curtain &c)
{
    Lfsr32 &rng = *f.rng;
    const int32_t w = f.params[3] * randomRange(rng, 118, 394); // Q8: 0.46..1.54 x the setting
    c.x = randomRange(rng, 0, f.ledCount * 256 - 1) << 8;
    c.width = (uint16_t)(w < 256 ? 256 : w);
    c.v = (int16_t)(randomRange(rng, -256, 256) * f.params[1] / 10);
    c.color = hsvToRgb(wrapHue(HUES[randomRange(rng, 0, 4)] + randomRange(rng, -40, 40)), 230, 255);
    c.age = 0;
    c.life = (uint16_t)randomRange(rng, 6000, 14000);
}

void render(const Frame &f, Rgb *out)
{
    // The setting is per 100 LEDs; a short strip still gets 2, so it is not dark when one fades.
    int32_t wanted = (f.params[0] * f.ledCount + 50) / 100;
    const int32_t least = f.params[0] < 2 ? f.params[0] : 2;
    wanted = wanted < least ? least : wanted > MAX_CURTAINS ? MAX_CURTAINS : wanted;
    if (f.start)
    {
        curtainCount = 0;
        rayA = rayB = 0;
    }
    if (curtainCount > wanted)
        curtainCount = (uint8_t)wanted;
    while (curtainCount < wanted)
    {
        Curtain &c = curtains[curtainCount++];
        newCurtain(f, c);
        c.age = (uint16_t)randomRange(*f.rng, 0, c.life); // start at different ages
    }

    rayA = (rayA + RAY_A_PER_S * f.dtMs) % 65536000UL;
    rayB = (rayB + RAY_B_PER_S * f.dtMs) % 65536000UL;
    const uint16_t phaseA = (uint16_t)(rayA / 1000), phaseB = (uint16_t)(rayB / 1000);
    const uint16_t shimmer = (uint16_t)(f.params[2] * 256 / 100); // 0..256

    // Each curtain now: place (Q8), 2^24 / width (d / width = d * inv >> 16, Q8),
    // and brightness: sin^2 fades it in and out.
    int32_t x[MAX_CURTAINS];
    uint32_t inv[MAX_CURTAINS];
    uint8_t light[MAX_CURTAINS];
    for (uint8_t k = 0; k < curtainCount; k++)
    {
        Curtain &c = curtains[k];
        c.age += f.dtMs;
        c.x += c.v * f.dtMs * 256 / 1000;
        if (c.age >= c.life)
            newCurtain(f, c);
        x[k] = c.x >> 8;
        inv[k] = (1UL << 24) / c.width;
        const int32_t s = sin16((uint16_t)((uint32_t)c.age * 32768 / c.life)); // 0..pi
        light[k] = (uint8_t)(s * s >> 22);                                      // 0..255
    }

    for (uint8_t i = 0; i < f.ledCount; i++)
    {
        // ray: 0.5 + 0.25 sin(a) + 0.25 sin(b) -> 0..256
        const int32_t ray = 128 + (sin16((uint16_t)(i * RAY_A_PER_LED + phaseA)) >> 9) +
                            (sin16((uint16_t)(i * RAY_B_PER_LED + phaseB)) >> 9);
        const uint32_t rays = 256 - shimmer + (shimmer * (uint32_t)ray >> 8); // 0..256
        for (uint8_t k = 0; k < curtainCount; k++)
        {
            const Curtain &c = curtains[k];
            int32_t d = i * 256 - x[k];
            if (d < 0)
                d = -d;
            if (d >= c.width)
                continue;
            const uint32_t dw = (uint32_t)d * inv[k] >> 16; // Q8, 0..255
            const uint32_t shape = expNeg(3 * (dw * dw >> 8));   // exp(-3 d^2), 0..256
            const uint32_t k8 = (light[k] * shape >> 8) * rays >> 8;
            addLight(out, f.ledCount, i, c.color, (uint8_t)(k8 > 255 ? 255 : k8));
        }
    }
}
} // namespace

// {name, min, max, default, decimals, flags, random min, random max}
extern const Mode AURORA = {"aurora", render,
    {{"curtains (per 100 LEDs)", 1, 8, 4, 0, 0, 4, 6},
     {"drift (LED/s)", 2, 100, 20, 1, 0, 5, 40},
     {"shimmer (%)", 0, 100, 50, 0, 0, 20, 80},
     {"width (LEDs)", 3, 40, 13, 0, 0, 11, 17}}};
