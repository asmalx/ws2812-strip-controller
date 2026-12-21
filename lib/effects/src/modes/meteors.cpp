// Meteors: bright heads fly along the strip; their tails break up into sparkles.
// Each meteor leaves its colour on the LEDs it passes. This trail fades by a
// random amount at each LED, so it breaks up.
//
// Settings: 0 meteors per second (1/10), 1 max speed (LED/s).
#include "kit.h"

namespace
{
constexpr uint8_t MAX_METEORS = 24; // 6 per second, up to 3 s each

const Rgb WHITE = {255, 255, 255};

// -ln(b) in Q16 for 16 fade steps b = 0.80..0.97 (the trail fade per 1/60 s).
const uint16_t FADE_LOG[16] = {14190, 13331, 12483, 11646, 10820, 10004, 9197, 8401,
                               7614,  6837,  6068,  5309,  4558,  3816,  3082,  2356};

struct Meteor
{
    bool active;
    Rgb color;
    uint16_t life; // ms until it burns out
    int32_t x;     // Q8
    int32_t v;     // Q8 LEDs per second, + or -
};

Meteor meteors[MAX_METEORS];
Rgb trail[255]; // colour left on each LED

// e^(-x), x in Q8 (256 = 1.0). Result in Q8 (256 = 1.0).
uint16_t expNeg(uint32_t x)
{
    if (x >= 8 * 256)
        return 0;
    const uint32_t y = x * 369 >> 8; // e^-x = 2^-y with y = x / ln 2
    const uint32_t f = y & 0xFF;
    const uint32_t r = 256 - (f * 168 >> 8) + (f * f * 40 >> 16); // 2^-f for f = 0..1
    return (uint16_t)(r >> (y >> 8));
}

void launch(const Frame &f)
{
    for (Meteor &m : meteors)
    {
        if (m.active)
            continue;
        Lfsr32 &rng = *f.rng;
        const bool forward = chance(rng, 500);
        const int32_t speed = f.params[1] * randomRange(rng, 90, 256); // Q8: 35..100 % of max
        m.active = true;
        m.x = forward ? -256 : f.ledCount * 256;
        m.v = forward ? speed : -speed;
        m.life = (uint16_t)randomRange(rng, 800, 3000);
        m.color = hsvToRgb(wrapHue(f.hue + randomRange(rng, -150, 150)), 120, 255);
        return;
    }
}

// Fade the trail. For a frame of dtMs, a fade b per 1/60 s becomes b^(dtMs * 60 / 1000).
void fadeTrail(const Frame &f)
{
    uint16_t factor[16]; // Q8
    for (uint8_t j = 0; j < 16; j++)
        factor[j] = expNeg((uint32_t)FADE_LOG[j] * f.dtMs * 60 / 1000 >> 8);

    Lfsr32 &rng = *f.rng;
    for (uint8_t i = 0; i < f.ledCount; i++)
    {
        const uint16_t k = factor[rng.nextByte() & 15];
        const uint8_t dither = rng.nextByte(); // random rounding: low values fade at the right speed
        Rgb &p = trail[i];
        p.r = (uint8_t)((p.r * k + dither) >> 8);
        p.g = (uint8_t)((p.g * k + dither) >> 8);
        p.b = (uint8_t)((p.b * k + dither) >> 8);
    }
}

// Keep the brighter of the trail colour and the meteor colour * weight / 256.
void leaveTrail(uint8_t n, int32_t i, Rgb c, uint16_t weight)
{
    if (i < 0 || i >= n)
        return;
    Rgb &p = trail[i];
    const uint8_t r = (uint8_t)(c.r * weight >> 8);
    const uint8_t g = (uint8_t)(c.g * weight >> 8);
    const uint8_t b = (uint8_t)(c.b * weight >> 8);
    p = {r > p.r ? r : p.r, g > p.g ? g : p.g, b > p.b ? b : p.b};
}

void moveMeteors(const Frame &f, Rgb *out)
{
    const uint8_t n = f.ledCount;
    for (Meteor &m : meteors)
    {
        if (!m.active)
            continue;
        m.x += m.v * f.dtMs / 1000;
        if (m.life <= f.dtMs || m.x < -2 * 256 || m.x > (n + 1) * 256)
        {
            m.active = false;
            continue;
        }
        m.life -= f.dtMs;
        const int32_t i = m.x >> 8;
        const uint16_t frac = (uint16_t)(m.x & 0xFF);
        leaveTrail(n, i, m.color, 256 - frac);
        leaveTrail(n, i + 1, m.color, frac);
        addLightAt(out, n, m.x, mixColor(m.color, WHITE, 153)); // bright head: 60 % white
    }
}
} // namespace

void renderMeteors(const Frame &f, Rgb *out)
{
    if (f.start)
    {
        for (Meteor &m : meteors)
            m.active = false;
        for (Rgb &p : trail)
            p = {0, 0, 0};
    }

    // params[0] is in 1/10 meteors per second = 10 per 100 s.
    if (eventInFrame(*f.rng, (uint16_t)(f.params[0] * 10), f.dtMs))
        launch(f);
    fadeTrail(f);
    moveMeteors(f, out);
    for (uint8_t i = 0; i < f.ledCount; i++)
    {
        out[i].r = add8(out[i].r, trail[i].r);
        out[i].g = add8(out[i].g, trail[i].g);
        out[i].b = add8(out[i].b, trail[i].b);
    }
}

// {name, min, max, default, decimals, flags, random min, random max}
extern const Mode METEORS = {"meteors", renderMeteors,
    {{"meteors per second", 1, 60, 10, 1, 0, 3, 30}, {"max speed (LED/s)", 10, 150, 70, 0, 0, 30, 120}}};
