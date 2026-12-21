// Raindrops: drops fall on dark water; each makes two rings that move out and fade.
//
// Settings: 0 drops per second (1/10), 1 ring speed (LED/s), 2 ring life (1/10 s).
#include "kit.h"

namespace
{
constexpr uint8_t MAX_DROPS = 64; // 8 drops/s * 6 s life = 48 on average at most
constexpr uint16_t SPLASH_MS = 120;
constexpr int32_t RING_REACH = 4 * 256; // Q8: the ring is drawn up to 4 LEDs from its radius

const Rgb WHITE = {255, 255, 255};

// 255 * exp(-i / 8), i = 0..64.
const uint8_t EXP_TABLE[65] = {
    255, 225, 199, 175, 155, 136, 120, 106, 94, 83, 73, 64, 57, 50, 44, 39, 35,
    30, 27, 24, 21, 18, 16, 14, 13, 11, 10, 9, 8, 7, 6, 5, 5, 4,
    4, 3, 3, 2, 2, 2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};

// 255 * exp(-x), x in Q8 (256 = 1.0), x >= 0.
uint8_t expNeg(uint32_t x)
{
    const uint32_t i = x >> 5; // table step: 1/8 = 32 in Q8
    if (i >= 64)
        return 0;
    const uint32_t frac = x & 31;
    return (uint8_t)(EXP_TABLE[i] - (((EXP_TABLE[i] - EXP_TABLE[i + 1]) * frac) >> 5));
}

// True if a drop falls in this frame, for a rate in 1/100 drops per second.
// (eventInFrame() in kit.h overflows: randomRange() needs a range < 65536.)
bool dropInFrame(Lfsr32 &rng, uint16_t ratePer100s, uint16_t dtMs)
{
    const uint32_t r = ((uint32_t)rng.nextByte() << 8) | rng.nextByte(); // 0..65535
    return r < ((uint32_t)ratePer100s * dtMs * 671 >> 10);              // rate * dt * 65536 / 100000
}

struct Drop
{
    bool active;
    uint8_t size; // 128..255 = 0.5..1.0
    uint16_t x;   // Q8, 0..ledCount
    uint16_t age; // ms
    uint16_t hue;
};

Drop drops[MAX_DROPS];

void addDrop(const Frame &f)
{
    for (Drop &d : drops)
    {
        if (d.active)
            continue;
        Lfsr32 &rng = *f.rng;
        d.active = true;
        d.x = (uint16_t)randomRange(rng, 0, f.ledCount * 256);
        d.age = 0;
        d.size = (uint8_t)randomRange(rng, 128, 255);
        d.hue = wrapHue((int32_t)f.hue + randomRange(rng, -80, 80));
        return;
    }
}

// Ring light on LEDs lo..hi: brightness 'fade' * exp(-((|i - x| - radius) / 1.3)^2).
void drawRing(const Frame &f, Rgb *out, const Drop &d, int32_t radius, int32_t lo, int32_t hi, Rgb color,
              uint8_t fade)
{
    if (lo < 0)
        lo = 0;
    if (hi >= f.ledCount)
        hi = f.ledCount - 1;
    for (int32_t i = lo; i <= hi; i++)
    {
        const int32_t distance = i * 256 - d.x;
        const int32_t fromRing = (distance < 0 ? -distance : distance) - radius; // Q8
        if (fromRing <= -RING_REACH || fromRing >= RING_REACH)
            continue;
        const int32_t u = fromRing * 197 >> 8; // / 1.3
        const uint8_t ring = expNeg((uint32_t)(u * u) >> 8);
        addLight(out, f.ledCount, i, color, (uint8_t)(fade * ring / 255));
    }
}
} // namespace

void renderRaindrops(const Frame &f, Rgb *out)
{
    if (f.start)
    {
        for (Drop &d : drops)
            d.active = false;
    }

    if (dropInFrame(*f.rng, (uint16_t)(f.params[0] * 10), f.dtMs))
        addDrop(f);

    for (uint8_t i = 0; i < f.ledCount; i++) // dark water, moved a little by the noise
        out[i] = hsvToRgb(f.hue, 255, (uint8_t)(6 + (f.coarse[i] * 18 >> 12)));

    const uint16_t lifeMs = (uint16_t)(f.params[2] * 100);
    for (Drop &d : drops)
    {
        if (!d.active)
            continue;
        d.age += f.dtMs;
        if (d.age > lifeMs)
        {
            d.active = false;
            continue;
        }
        const int32_t radius = (int32_t)f.params[1] * d.age * 256 / 1000;            // Q8
        const uint8_t fade = (uint8_t)(d.size * expNeg(d.age * 1677u >> 12) / 255); // size * exp(-1.6 t)
        const Rgb color = hsvToRgb(d.hue, 150, 255);                                // pale: water reflects the sky

        // Only the LEDs near the two ring fronts get light; one range if they meet.
        const int32_t left = (d.x - radius) >> 8;
        const int32_t right = (d.x + radius) >> 8;
        if (right - left < 10)
            drawRing(f, out, d, radius, left - 4, right + 5, color, fade);
        else
        {
            drawRing(f, out, d, radius, left - 4, left + 5, color, fade);
            drawRing(f, out, d, radius, right - 4, right + 5, color, fade);
        }

        if (d.age < SPLASH_MS)
            addLightAt(out, f.ledCount, d.x, WHITE, (uint8_t)(d.size * (SPLASH_MS - d.age) / SPLASH_MS));
    }
}
