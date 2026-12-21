// Fireflies: they blink at random, then slowly learn to blink together.
// Each firefly has an inner clock (phase 0..1). When the clock reaches 1, it
// blinks and starts again. A blink pushes the clocks of near fireflies a little
// forward (pulse coupling). After each round they fly to new places and start again.
//
// Settings: 0 coupling (1/100: phase push from a blink at distance 0),
//           1 reach (LEDs: the push gets weaker with distance), 2 round (s).
#include "kit.h"

namespace
{
constexpr uint8_t MAX_FLIES = 32; // one per 8 LEDs, at least 4
constexpr uint32_t PHASE_ONE = 1UL << 24; // phase 1.0, Q24
constexpr uint16_t ON_MS = 80;            // fast on ...
constexpr uint16_t OFF_MS = 350;          // ... slow off (exp time)
constexpr uint16_t LONG_AGO = 10000;      // ms; since-blink time stops here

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

struct Firefly
{
    int32_t x;           // Q16 (more than Q8, for the slow random walk)
    uint32_t phase;      // Q24, 1.0 = blink
    uint16_t rate;       // phase per ms: PHASE_ONE / period
    uint16_t sinceBlink; // ms, stops at LONG_AGO
    bool queued;         // in the list of flies that blink in this frame
};

Firefly flies[MAX_FLIES];
uint8_t flyCount;
uint32_t clockMs; // time in this round

void scatter(const Frame &f)
{
    Lfsr32 &rng = *f.rng;
    flyCount = f.ledCount / 8 < 4 ? 4 : f.ledCount / 8;
    for (uint8_t k = 0; k < flyCount; k++)
    {
        Firefly &fly = flies[k];
        fly.x = randomRange(rng, 0, (f.ledCount - 1) * 256) << 8;
        fly.phase = (uint32_t)randomRange(rng, 0, 65535) << 8;
        fly.rate = (uint16_t)(PHASE_ONE / (uint32_t)randomRange(rng, 1800, 2200)); // period 1.8..2.2 s
        fly.sinceBlink = LONG_AGO;
        fly.queued = false;
    }
}

// Random step of about gauss(0, 0.4 LED/s) * dt, in Q16.
int32_t walkStep(Lfsr32 &rng, uint16_t dtMs)
{
    // The sum of 4 random bytes is close to a bell curve: mean 510, deviation 147.8.
    const int32_t g = rng.nextByte() + rng.nextByte() + rng.nextByte() + rng.nextByte() - 510;
    return g * dtMs * 727 / 4096; // 0.4 * 65536 / 1000 / 147.8 = 727 / 4096
}

// Blink the flies in 'queue'. A blink pushes the phase of the others forward;
// a pushed fly that reaches 1 blinks too in the same frame.
void blink(const Frame &f, uint8_t *queue, uint8_t queued)
{
    const uint32_t couplingQ24 = (uint32_t)f.params[0] * 658; // coupling / 100 / 255, Q24
    const uint16_t reach = (uint16_t)f.params[1];
    while (queued > 0)
    {
        Firefly &fly = flies[queue[--queued]];
        fly.queued = false;
        fly.phase = 0;
        fly.sinceBlink = 0;
        for (uint8_t k = 0; k < flyCount; k++)
        {
            Firefly &other = flies[k];
            if (other.phase == 0)
                continue;
            const int32_t dx = (other.x - fly.x) >> 8; // Q8
            other.phase += couplingQ24 * expNeg((uint32_t)(dx < 0 ? -dx : dx) / reach);
            if (other.phase >= PHASE_ONE && !other.queued)
            {
                other.queued = true;
                queue[queued++] = k;
            }
        }
    }
}
} // namespace

void renderFireflies(const Frame &f, Rgb *out)
{
    if (f.start)
    {
        clockMs = 0;
        scatter(f);
    }
    clockMs += f.dtMs;
    if (clockMs > (uint32_t)f.params[2] * 1000)
    {
        clockMs = 0;
        scatter(f);
    }

    uint8_t queue[MAX_FLIES];
    uint8_t queued = 0;
    const int32_t maxX = (f.ledCount - 1) << 16;
    for (uint8_t k = 0; k < flyCount; k++)
    {
        Firefly &fly = flies[k];
        fly.sinceBlink = (uint16_t)(fly.sinceBlink + f.dtMs > LONG_AGO ? LONG_AGO : fly.sinceBlink + f.dtMs);
        fly.phase += (uint32_t)fly.rate * f.dtMs;
        fly.x += walkStep(*f.rng, f.dtMs); // slow random walk
        fly.x = fly.x < 0 ? 0 : (fly.x > maxX ? maxX : fly.x);
        if (fly.phase >= PHASE_ONE)
        {
            fly.queued = true;
            queue[queued++] = k;
        }
    }
    blink(f, queue, queued);

    const Rgb color = hsvToRgb(360, 220, 255); // yellow-green
    for (uint8_t k = 0; k < flyCount; k++)
    {
        const Firefly &fly = flies[k];
        const uint16_t t = fly.sinceBlink;
        const uint8_t glow = t < ON_MS ? (uint8_t)(t * 255 / ON_MS) : expNeg((uint32_t)(t - ON_MS) * 731 >> 10);
        const int32_t x = fly.x >> 8; // Q8
        addLightAt(out, f.ledCount, x, color, glow);
        addLightAt(out, f.ledCount, x - 256, color, (uint8_t)(glow * 38 >> 8)); // 15 % on each side
        addLightAt(out, f.ledCount, x + 256, color, (uint8_t)(glow * 38 >> 8));
    }
}

// {name, min, max, default, decimals, flags, random min, random max}
extern const Mode TWINKLE = {"twinkle", renderFireflies,
    {{"coupling", 0, 40, 12, 2, 0, 0, 25}, {"reach (LEDs)", 3, 100, 30, 0, 0, 10, 60}, {"round (s)", 20, 300, 90, 0, 0, 40, 180}}};
