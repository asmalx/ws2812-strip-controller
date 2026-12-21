// Fireplace: two flames grow from the middle of the strip to the ends.
// Each flame is a row of heat cells: the heat cools down, rises away from the
// middle and new sparks start near the base.
//
// Settings: 0 cooling (1/100: higher = shorter flames),
//           1 sparking (1/100: chance of a new spark per step).
#include "kit.h"

namespace
{
constexpr uint8_t MAX_HALF = 128; // cells per flame: half of 255 LEDs, rounded up
constexpr uint16_t STEPS_PER_SECOND = 60; // the heat simulation runs at a fixed rate

uint8_t flames[2][MAX_HALF]; // heat 0..255, index 0 = base (middle of the strip)
uint16_t pending;            // time not simulated yet, in 1/60000 s (1000 = one step)

// One step of one flame with 'half' cells. maxCool: most cooling per cell, Q8 heat.
void step(const Frame &f, uint8_t *heat, uint8_t half, uint16_t maxCool)
{
    Lfsr32 &rng = *f.rng;
    for (uint8_t i = 0; i < half; i++) // cool down by a random amount
    {
        const uint8_t cool = (uint8_t)(((uint32_t)rng.nextByte() * maxCool + 0x8000) >> 16);
        heat[i] = heat[i] > cool ? (uint8_t)(heat[i] - cool) : 0;
    }
    for (uint8_t i = half - 1; i >= 2; i--) // heat rises and spreads out
        heat[i] = (uint8_t)(((heat[i - 1] + 2 * heat[i - 2] + 1) * 683) >> 11); // (a + 2b) / 3
    const uint8_t ember = (uint8_t)randomRange(rng, 89, 140); // glowing embers at the base: 0.35..0.55
    if (heat[0] < ember)
        heat[0] = ember;
    if (chance(rng, (uint16_t)(f.params[1] * 10))) // new spark near the base
    {
        const uint8_t i = (uint8_t)randomRange(rng, 0, (half < 6 ? half : 6) - 1);
        heat[i] = add8(heat[i], (uint16_t)randomRange(rng, 153, 255)); // + 0.6..1.0
    }
}
} // namespace

void renderFireplace(const Frame &f, Rgb *out)
{
    const uint8_t half = (uint8_t)((f.ledCount + 1) / 2);
    if (f.start)
    {
        for (uint8_t i = 0; i < MAX_HALF; i++)
            flames[0][i] = flames[1][i] = 0;
        pending = 0;
    }

    // Most cooling per cell and step: cooling * 10 / half + 0.01, as Q8 heat (255 * 256 = 1.0).
    uint32_t maxCool = (uint32_t)f.params[0] * 6528 / half + 653;
    if (maxCool > 255 * 256)
        maxCool = 255 * 256;

    pending += f.dtMs * STEPS_PER_SECOND;
    while (pending >= 1000)
    {
        pending -= 1000;
        step(f, flames[0], half, (uint16_t)maxCool);
        step(f, flames[1], half, (uint16_t)maxCool);
    }

    const uint8_t middle = f.ledCount / 2;
    for (uint8_t i = 0; i < half; i++)
    {
        addLight(out, f.ledCount, middle + i, heatColor((uint8_t)(flames[0][i] * 230 >> 8))); // heat * 0.9
        addLight(out, f.ledCount, middle - 1 - i, heatColor((uint8_t)(flames[1][i] * 230 >> 8)));
    }
}

// {name, min, max, default, decimals, flags, random min, random max}
extern const Mode FIRE = {"fire", renderFireplace,
    {{"cooling", 10, 150, 55, 2, 0, 30, 100}, {"sparking", 5, 100, 50, 2, 0, 25, 90}}};
