// Thunderstorm: dark blue-violet clouds; sometimes lightning flickers through them.
// A strike is 2..5 quick flashes. Each flash lights a ragged set of LEDs around the
// strike centre, and the clouds around the bolt glow a little.
//
// Settings: 0 strike gap (1/10 s, average), 1 afterglow (1/100 s).
#include "kit.h"

namespace
{
constexpr uint8_t MAX_STRIKES = 6; // at the shortest gap, about 4 strikes overlap
constexpr uint8_t MAX_FLASHES = 5;
constexpr uint16_t FLASH_MS = 50; // a flash is fully on for this time, then it fades

const Rgb BOLT = {210, 215, 255};

struct Flash
{
    uint16_t start;   // ms after the start of the strike
    uint8_t strength; // 102..255
    uint32_t seed;    // makes the same set of lit LEDs again in each frame
};

struct Strike
{
    bool active;
    uint8_t flashCount;   // 2..5
    uint16_t age;         // ms
    int32_t centre;       // Q8
    int32_t halfWidth;    // Q8, 4..18 LEDs
    uint16_t slope;       // 700 * 65536 / halfWidth: makes the chance to light an LED fall with distance
    Flash flashes[MAX_FLASHES];
};

Strike strikes[MAX_STRIKES];
int32_t nextStrikeMs;
Rgb cloud; // cloud colour at full brightness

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

// Add c * k / 256 to p; light stops at 255.
void addScaled(Rgb &p, Rgb c, uint16_t k)
{
    p.r = add8(p.r, (uint16_t)(c.r * k >> 8));
    p.g = add8(p.g, (uint16_t)(c.g * k >> 8));
    p.b = add8(p.b, (uint16_t)(c.b * k >> 8));
}

void newStrike(const Frame &f)
{
    for (Strike &s : strikes)
    {
        if (s.active)
            continue;
        Lfsr32 &rng = *f.rng;
        s.active = true;
        s.age = 0;
        s.centre = randomRange(rng, 0, f.ledCount * 256);
        s.halfWidth = randomRange(rng, 4 * 256, 18 * 256);
        s.slope = (uint16_t)(700 * 65536 / s.halfWidth);
        s.flashCount = (uint8_t)randomRange(rng, 2, MAX_FLASHES);
        uint16_t t = 0;
        for (uint8_t k = 0; k < s.flashCount; k++)
        {
            Flash &fl = s.flashes[k];
            fl.start = t;
            fl.strength = (uint8_t)randomRange(rng, 102, 255); // 0.4..1.0
            fl.seed = (uint32_t)randomRange(rng, 0, 65535) << 16 | (uint32_t)randomRange(rng, 0, 65535);
            t += (uint16_t)randomRange(rng, 40, 160);
        }
        return;
    }
}

// Light the ragged bolt of one flash, with brightness k (0..255).
// The LEDs near the centre are lit with a chance of 95 %; at the ends, 25 %.
void drawBolt(const Frame &f, const Strike &s, const Flash &fl, uint16_t k, Rgb *out)
{
    Lfsr32 pattern(fl.seed); // the same seed gives the same LEDs in every frame
    const int32_t first = (s.centre - s.halfWidth) >> 8;
    const int32_t last = (s.centre + s.halfWidth) >> 8;
    for (int32_t i = first; i <= last; i++)
    {
        int32_t distance = i * 256 - s.centre;
        if (distance < 0)
            distance = -distance;
        const int32_t litChance = 950 - (distance * s.slope >> 16); // per mille
        const bool lit = randomRange(pattern, 0, 999) < litChance;
        if (lit && i >= 0 && i < f.ledCount)
            addScaled(out[i], BOLT, (uint16_t)(k * randomRange(*f.rng, 179, 256) >> 8)); // flicker 0.7..1
    }
}

void drawStrike(const Frame &f, Strike &s, Rgb *out)
{
    const uint16_t afterglowMs = (uint16_t)(f.params[1] * 10);
    s.age += f.dtMs;
    if (s.age > s.flashes[s.flashCount - 1].start + FLASH_MS + afterglowMs)
    {
        s.active = false;
        return;
    }

    uint16_t total = 0; // brightness of all flashes, for the cloud glow
    for (uint8_t j = 0; j < s.flashCount; j++)
    {
        const Flash &fl = s.flashes[j];
        if (s.age < fl.start)
            continue;
        const uint16_t t = s.age - fl.start;
        uint16_t k = fl.strength;
        if (t >= FLASH_MS) // fade: e^(-t / (afterglow / 3))
            k = (uint16_t)(k * expNeg((uint32_t)(t - FLASH_MS) * 768 / afterglowMs) >> 8);
        if (k < 3)
            continue;
        drawBolt(f, s, fl, k, out);
        total += k;
    }

    // The clouds light up around the bolt: 12 % of the flash, e^(-distance / 20 LEDs).
    const uint16_t glow = (uint16_t)(total * 31 >> 8);
    if (glow == 0)
        return;
    for (int32_t i = 0; i < f.ledCount; i++)
    {
        int32_t distance = i * 256 - s.centre;
        if (distance < 0)
            distance = -distance;
        addScaled(out[i], BOLT, (uint16_t)(glow * expNeg((uint32_t)distance * 13 >> 8) >> 8));
    }
}
} // namespace

void renderThunderstorm(const Frame &f, Rgb *out)
{
    if (f.start)
    {
        for (Strike &s : strikes)
            s.active = false;
        nextStrikeMs = 1500;
        cloud = hsvToRgb(1150, 200, 255);
    }

    // Clouds: dim blue-violet (brightness 3..25), shaped by the noise.
    for (uint8_t i = 0; i < f.ledCount; i++)
        addScaled(out[i], cloud, (uint16_t)(3 + (f.coarse[i] * 22 >> 12)));

    nextStrikeMs -= f.dtMs;
    if (nextStrikeMs <= 0)
    {
        newStrike(f);
        nextStrikeMs = f.params[0] * randomRange(*f.rng, 40, 160); // 0.4..1.6 x the gap (1/10 s -> ms)
    }
    for (Strike &s : strikes)
        if (s.active)
            drawStrike(f, s, out);
}

// {name, min, max, default, decimals, flags, random min, random max}
extern const Mode THUNDERSTORM = {"thunderstorm", renderThunderstorm,
    {{"strike gap (s)", 5, 200, 55, 1, 0, 20, 120}, {"afterglow (s)", 3, 50, 12, 2, 0, 6, 30},
      {"cloud speed (rows/s)", 1, 5000, DEFAULT_NOISE_SPEED, 2, PARAM_LOG | PARAM_NOISE_SPEED, 50, 1500}}};
