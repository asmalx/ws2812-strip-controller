// Twinkle: lights that fade in and out, each with its own inner clock.
// Each light has a phase 0..1. When the phase reaches 1, the light blinks: it
// fades in, then slowly out. A blink can push the clocks of near lights a little
// forward (pulse coupling), so they slowly learn to blink together, like fireflies.
// With no coupling, they are independent twinkle lights, like a string of holiday lights.
// Every 90 s the lights move to new places and start again.
//
// Settings: 0 sync (1/100: phase push from a blink at distance 0; 0 = independent),
//           1 reach (LEDs: the push gets weaker with distance), 2 lights (% of the LEDs),
//           3 period (1/10 s between blinks), 4 fade in (% of the period),
//           5 colors: 0 fireflies (yellow-green, they fly a little), 1 warm white,
//             2 near the main colour, 3 many colours.
#include "kit.h"

namespace
{
constexpr uint8_t MAX_LIGHTS = 128; // 9 bytes of RAM each; more than one light per 2 LEDs looks the same
constexpr uint8_t MIN_LIGHTS = 4;
constexpr uint32_t ROUND_MS = 90000;
constexpr uint16_t LONG_AGO = 10000; // ms; since-blink time stops here
const Rgb WARM_WHITE = {255, 170, 80};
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

// The lights, as separate arrays (no padding).
uint16_t posQ8[MAX_LIGHTS];     // position, Q8
uint16_t phase[MAX_LIGHTS];     // Q16: 65536 = blink
uint16_t sinceBlink[MAX_LIGHTS]; // ms, stops at LONG_AGO
uint8_t speed[MAX_LIGHTS];      // the clock runs at 0.85 + 0.3 * speed / 256 of the period
uint8_t tint[MAX_LIGHTS];       // random colour of this blink
bool queued[MAX_LIGHTS];        // in the list of lights that blink in this frame
uint8_t lightCount;
uint32_t clockMs;               // time in this round

void scatter(const Frame &f, uint8_t count, bool onLeds)
{
    Lfsr32 &rng = *f.rng;
    const uint8_t n = f.ledCount;
    lightCount = count;
    for (uint8_t k = 0; k < count; k++)
    {
        // Spread evenly: one light in each part of the strip, at a random place in it.
        uint32_t x = ((uint32_t)k * n * 256 + (uint32_t)randomRange(rng, 0, n * 256 - 1)) / count;
        if (onLeds) // lights of a string sit on the LEDs
            x &= ~0xFFu;
        posQ8[k] = (uint16_t)x;
        phase[k] = (uint16_t)randomRange(rng, 0, 65535);
        sinceBlink[k] = LONG_AGO;
        speed[k] = rng.nextByte();
        tint[k] = rng.nextByte();
        queued[k] = false;
    }
}

// Random step of about gauss(0, 0.4 LED/s) * dt, in Q8, rounded at random (no drift).
int32_t walkStep(Lfsr32 &rng, uint16_t dtMs)
{
    // The sum of 4 random bytes is close to a bell curve: mean 510, deviation 147.8.
    const int32_t g = rng.nextByte() + rng.nextByte() + rng.nextByte() + rng.nextByte() - 510;
    const int32_t stepQ16 = g * dtMs * 727 / 4096; // 0.4 * 65536 / 1000 / 147.8 = 727 / 4096
    return (stepQ16 + rng.nextByte()) >> 8;
}

// Blink the lights in 'queue'. A blink pushes the phase of the others forward;
// a pushed light that reaches 1 blinks too in the same frame.
void blink(const Frame &f, uint8_t *queue, uint16_t queuedCount)
{
    const uint32_t pushScale = (uint32_t)f.params[0] * 658; // sync / 100 / 255, Q24
    const uint32_t reachInv = 65536 / (uint32_t)f.params[1];   // 1 / reach, Q16
    while (queuedCount > 0)
    {
        const uint8_t k = queue[--queuedCount];
        queued[k] = false;
        phase[k] = 0;
        sinceBlink[k] = 0;
        tint[k] = f.rng->nextByte();
        if (pushScale == 0)
            continue;
        for (uint8_t j = 0; j < lightCount; j++)
        {
            if (phase[j] == 0 || queued[j])
                continue;
            const int32_t dx = (int32_t)posQ8[j] - posQ8[k];
            const uint8_t near = expNeg((uint32_t)(dx < 0 ? -dx : dx) * reachInv >> 16);
            const uint32_t p = phase[j] + (pushScale * near >> 8);
            if (p >= 65536)
            {
                phase[j] = 65535;
                queued[j] = true;
                queue[queuedCount++] = j;
            }
            else
            {
                phase[j] = (uint16_t)p;
            }
        }
    }
}

void render(const Frame &f, Rgb *out)
{
    const uint8_t n = f.ledCount;
    const uint8_t colors = (uint8_t)f.params[5];
    const bool fireflies = colors == 0;
    uint16_t count = (uint16_t)((uint32_t)n * f.params[2] / 100);
    count = count < MIN_LIGHTS ? MIN_LIGHTS : (count > MAX_LIGHTS ? MAX_LIGHTS : count);

    clockMs += f.dtMs;
    if (f.start || clockMs > ROUND_MS || count != lightCount)
    {
        clockMs = 0;
        scatter(f, (uint8_t)count, !fireflies);
    }

    // Per frame: the clock speed, the fade-in and fade-out times.
    const uint32_t periodMs = (uint32_t)f.params[3] * 100;
    const uint32_t baseRate = (1UL << 24) / periodMs;                   // phase per ms, Q24
    uint32_t riseMs = periodMs * f.params[4] / 100;
    riseMs = riseMs < 1 ? 1 : riseMs;
    const uint32_t riseInv = (255UL << 16) / riseMs;                    // 255 / rise, Q16
    const uint32_t decay = 262144 / (periodMs * 175 / 1000);            // 1 / (0.175 period), Q18

    const Rgb firefly = hsvToRgb(360, 220, 255); // yellow-green
    uint8_t queue[MAX_LIGHTS];
    uint16_t queuedCount = 0;
    const int32_t maxX = (n - 1) * 256;
    for (uint8_t k = 0; k < lightCount; k++)
    {
        const uint32_t t = sinceBlink[k] + f.dtMs;
        sinceBlink[k] = (uint16_t)(t > LONG_AGO ? LONG_AGO : t);
        const uint32_t rate = baseRate * (218 + (speed[k] * 77 >> 8)) >> 8; // 0.85..1.15 x
        const uint32_t p = phase[k] + (rate * f.dtMs >> 8);
        if (fireflies) // fireflies fly a slow random walk
        {
            const int32_t x = posQ8[k] + walkStep(*f.rng, f.dtMs);
            posQ8[k] = (uint16_t)(x < 0 ? 0 : (x > maxX ? maxX : x));
        }
        if (p >= 65536)
        {
            phase[k] = 65535;
            queued[k] = true;
            queue[queuedCount++] = k;
        }
        else
        {
            phase[k] = (uint16_t)p;
        }
    }
    blink(f, queue, queuedCount);

    for (uint8_t k = 0; k < lightCount; k++)
    {
        // Fade in (squared), then fade out: exp(-t / (0.175 period)).
        const uint32_t t = sinceBlink[k];
        uint8_t glow;
        if (t < riseMs)
        {
            const uint32_t x = t * riseInv >> 16; // 0..255
            glow = (uint8_t)(x * x >> 8);
        }
        else
        {
            glow = expNeg((t - riseMs) * decay >> 10);
        }
        if (glow == 0)
            continue;

        if (fireflies)
        {
            const int32_t x = posQ8[k];
            addLightAt(out, n, x, firefly, glow);
            addLightAt(out, n, x - 256, firefly, (uint8_t)(glow * 38 >> 8)); // 15 % on each side
            addLightAt(out, n, x + 256, firefly, (uint8_t)(glow * 38 >> 8));
            continue;
        }
        Rgb color;
        if (colors == 1)
            color = WARM_WHITE;
        else if (colors == 2)
            color = hsvToRgb(wrapHue((int32_t)f.hue + (tint[k] * 200 >> 8) - 100), 220, 255);
        else
            color = hsvToRgb((uint16_t)(tint[k] * 6), 240, 255);
        // Bright lights go a little to white, like real bulbs.
        addLightAt(out, n, posQ8[k], mixColor(color, WHITE, glow >> 2), glow);
    }
}
} // namespace

// {name, min, max, default, decimals, flags, random min, random max}
extern const Mode TWINKLE = {"twinkle", render,
    {{"sync", 0, 40, 12, 2, 0, 0, 25}, {"reach (LEDs)", 3, 100, 30, 0, 0, 10, 60},
     {"lights (%)", 3, 100, 12, 0, 0, 12, 60}, {"period (s)", 5, 60, 20, 1, 0, 15, 30},
     {"fade in (%)", 1, 50, 4, 0, 0, 3, 30}, {"colors", 0, 3, 0, 0, 0, 0, 3}}};
