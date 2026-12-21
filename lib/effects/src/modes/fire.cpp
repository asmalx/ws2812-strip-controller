// Fire: the strip is split into flames. Each flame is a row of heat cells: the
// heat cools down, rises away from the base and new sparks start near the base.
// Flames come in back-to-back pairs (the bases touch), so 2 flames are a fireplace
// that grows from the middle to the ends, and many flames are a row of short
// flickering candles. Sometimes a draft makes all flames flicker hard for a moment.
//
// Settings: 0 cooling (1/100: higher = shorter flames),
//           1 sparking (1/100: chance of a new spark per step),
//           2 flames, 3 flicker (%: how much the brightness of a flame changes),
//           4 drafts (1/100 per second).
#include "kit.h"

namespace
{
constexpr uint8_t MAX_FLAMES = 12;
constexpr uint16_t STEPS_PER_SECOND = 60; // the heat simulation runs at a fixed rate
constexpr uint16_t DRAFT_MS = 1500;       // a draft calms down in 1.5 s
constexpr uint8_t MIN_FLAME_LEN = 3;
constexpr uint8_t MIN_COOL_LEN = 11;       // shorter flames cool like a flame of this length

uint8_t heat[255];               // heat 0..255 of each LED; per flame, cell 0 is the base
uint8_t level[MAX_FLAMES];       // brightness of a flame, 0..255
uint8_t target[MAX_FLAMES];      // the level follows this
uint16_t pending;                // time not simulated yet, in 1/60000 s (1000 = one step)
uint16_t draft;                  // 0..DRAFT_MS: strength of the draft, goes down by itself

// One step of one flame with 'len' cells (len >= 1). maxCool: most cooling per cell, Q8 heat.
void step(const Frame &f, uint8_t *cells, uint8_t len, uint16_t maxCool)
{
    Lfsr32 &rng = *f.rng;
    for (uint8_t i = 0; i < len; i++) // cool down by a random amount
    {
        const uint8_t cool = (uint8_t)(((uint32_t)rng.nextByte() * maxCool + 0x8000) >> 16);
        cells[i] = cells[i] > cool ? (uint8_t)(cells[i] - cool) : 0;
    }
    for (uint8_t i = len - 1; i >= 2; i--) // heat rises and spreads out
        cells[i] = (uint8_t)(((cells[i - 1] + 2 * cells[i - 2] + 1) * 683) >> 11); // (a + 2b) / 3
    const uint8_t ember = (uint8_t)randomRange(rng, 89, 140); // glowing embers at the base: 0.35..0.55
    if (cells[0] < ember)
        cells[0] = ember;
    if (chance(rng, (uint16_t)(f.params[1] * 10))) // new spark near the base
    {
        uint8_t zone = len / 3; // the first third of the flame, at most 6 cells
        zone = zone < 1 ? 1 : (zone > 6 ? 6 : zone);
        const uint8_t i = (uint8_t)randomRange(rng, 0, zone - 1);
        cells[i] = add8(cells[i], (uint16_t)randomRange(rng, 153, 255)); // + 0.6..1.0
    }
}

// First LED of flame k of 'count' flames.
uint8_t flameStart(uint8_t k, uint8_t count, uint8_t n)
{
    return (uint8_t)((uint16_t)k * n / count);
}

void render(const Frame &f, Rgb *out)
{
    const uint8_t n = f.ledCount;
    uint8_t count = (uint8_t)f.params[2];
    if (count > n / MIN_FLAME_LEN) // a flame has at least 3 LEDs
        count = n < MIN_FLAME_LEN ? 1 : n / MIN_FLAME_LEN;
    if (f.start)
    {
        for (uint8_t &h : heat)
            h = 0;
        for (uint8_t k = 0; k < MAX_FLAMES; k++)
            level[k] = target[k] = 255;
        pending = 0;
        draft = 0;
    }

    // Drafts: a gust makes all flames flicker hard, then it calms down.
    if (eventInFrame(*f.rng, (uint16_t)f.params[4], f.dtMs))
        draft = DRAFT_MS;
    draft = draft > f.dtMs ? (uint16_t)(draft - f.dtMs) : 0;
    const uint8_t gust = (uint8_t)((uint32_t)draft * 170 >> 10); // 0..249 (draft / 1.5 s)
    // Flicker 0..255: the setting + 0.6 x the draft.
    const uint16_t flicker16 = (uint16_t)(f.params[3] * 655 >> 8) + (gust * 154 >> 8);
    const uint8_t flicker = flicker16 > 255 ? 255 : (uint8_t)flicker16;

    // The flames: a new random target about 12 times per second, the level follows it.
    Lfsr32 &rng = *f.rng;
    const uint16_t follow = (uint16_t)(f.dtMs * 18 * 256 / 1000); // Q8 part of the way per frame
    for (uint8_t k = 0; k < count; k++)
    {
        if (eventInFrame(rng, 1200, f.dtMs))
        {
            const uint8_t r = rng.nextByte();
            target[k] = (uint8_t)(255 - (flicker * (r * r >> 8) >> 8)); // 1 - flicker * random^2
        }
        const int16_t d = target[k] - level[k];
        level[k] = (uint8_t)(level[k] + (follow >= 256 ? d : d * follow / 256));
    }

    pending += f.dtMs * STEPS_PER_SECOND;
    while (pending >= 1000)
    {
        pending -= 1000;
        for (uint8_t k = 0; k < count; k++)
        {
            const uint8_t start = flameStart(k, count, n);
            const uint8_t len = (uint8_t)(flameStart(k + 1, count, n) - start);
            if (len == 0)
                continue;
            // Most cooling per cell and step: cooling * 10 / len + 0.01, as Q8 heat (255 * 256 = 1.0).
            // A draft cools up to 2 x more: shorter, jumpier flames.
            uint32_t maxCool = ((uint32_t)f.params[0] * 6528 / (len < MIN_COOL_LEN ? MIN_COOL_LEN : len) + 653) * (256 + gust) >> 8;
            if (maxCool > 255 * 256)
                maxCool = 255 * 256;
            step(f, heat + start, len, (uint16_t)maxCool);
        }
    }

    for (uint8_t k = 0; k < count; k++)
    {
        const uint8_t start = flameStart(k, count, n);
        const uint8_t len = (uint8_t)(flameStart(k + 1, count, n) - start);
        // Pairs grow back to back: an even flame has its base at its end, an odd one at its start.
        // A last flame without a partner has its base at its start.
        const bool reverse = (k & 1) == 0 && k + 1 < count;
        const uint16_t k230 = (uint16_t)level[k] * 230 >> 8; // heat * 0.9 * level
        for (uint8_t i = 0; i < len; i++)
        {
            const uint8_t led = reverse ? (uint8_t)(start + len - 1 - i) : (uint8_t)(start + i);
            addLight(out, n, led, heatColor((uint8_t)(heat[start + i] * k230 >> 8)));
        }
    }
}
} // namespace

// {name, min, max, default, decimals, flags, random min, random max}
extern const Mode FIRE = {"fire", render,
    {{"cooling", 10, 150, 55, 2, 0, 40, 85}, {"sparking", 5, 100, 50, 2, 0, 25, 80},
     {"flames", 1, 12, 2, 0, 0, 2, 12}, {"flicker (%)", 0, 100, 0, 0, 0, 0, 40},
     {"drafts (/s)", 0, 50, 8, 2, 0, 0, 20}}};
