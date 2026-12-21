// Sand pile: grains of sand fall from the top and stack at the bottom.
// The colour changes slowly, so the pile shows layers. When the strip is
// full, the floor opens and the sand runs out. Then it starts again.
//
// Settings: 0 grains per second for 100 LEDs (1/10), 1 gravity (LED/s^2), 2 grains in one
//           colour layer, 3 colour spread of the layers (degrees).
#include "kit.h"

namespace
{
constexpr uint8_t MAX_GRAINS = 128; // falling at the same time; a power of 2 (ring buffer)
constexpr uint16_t DRAIN_SPEED = 7864; // 30 LEDs/s: Q8 LEDs per ms, Q10

// All grains fall from the same LED with the same gravity, so a falling grain
// needs only its age: it lands in the order of birth. Hues are stored as
// hue / 6 (0..255) to save RAM.
uint16_t grainAge[MAX_GRAINS]; // ms
uint8_t grainHue[MAX_GRAINS];
uint8_t first;          // oldest falling grain
uint8_t falling;        // number of falling grains
uint8_t pile[255];      // hue / 6 of each grain in the pile, from the floor up
uint8_t pileSize;
uint16_t count;         // grains since the strip was empty
int32_t waitMs;         // until the next grain
int32_t drainQ8;        // >= 0: the sand runs out; the value is the floor offset

uint8_t packHue(int32_t hue)
{
    return (uint8_t)(wrapHue(hue) * 683 >> 12); // / 6
}

// Set LED i to the brighter of its light and c * k / 256. i outside the strip: no effect.
void maxLight(Rgb *out, uint8_t n, int32_t i, Rgb c, uint16_t k)
{
    if (i < 0 || i >= n)
        return;
    Rgb &p = out[i];
    const uint8_t r = (uint8_t)(c.r * k >> 8), g = (uint8_t)(c.g * k >> 8), b = (uint8_t)(c.b * k >> 8);
    p = {p.r > r ? p.r : r, p.g > g ? p.g : g, p.b > b ? p.b : b};
}

// Like addLightAt(), but keeps the brighter light instead of adding it: grains
// close together near the top do not add up to white.
void maxLightAt(Rgb *out, uint8_t n, int32_t xQ8, Rgb c)
{
    const uint16_t frac = xQ8 & 0xFF;
    maxLight(out, n, xQ8 >> 8, c, 256 - frac);
    maxLight(out, n, (xQ8 >> 8) + 1, c, frac);
}

void render(const Frame &f, Rgb *out)
{
    const uint8_t n = f.ledCount;
    Lfsr32 &rng = *f.rng;
    if (f.start)
    {
        falling = pileSize = 0;
        count = 0;
        waitMs = 0;
        drainQ8 = -1;
    }

    const int32_t top = (n - 1) * 256;
    // Fall distance in Q8: g / 2 * t^2 = ((age^2 >> 10) * c) >> 8, c = g * 256 * 2^18 / 2e6.
    const uint32_t c = (uint32_t)f.params[1] * 8590 >> 8;

    if (drainQ8 >= 0) // empty the strip: the pile falls down through the floor
    {
        drainQ8 += (int32_t)f.dtMs * DRAIN_SPEED >> 10;
        if (drainQ8 >= pileSize * 256)
        {
            pileSize = 0;
            count = 0;
            drainQ8 = -1;
        }
    }
    else
    {
        waitMs -= f.dtMs;
        if (waitMs <= 0 && pileSize + falling < n && falling < MAX_GRAINS)
        {
            const int32_t spread = f.params[3] * 64 / 15; // degrees -> hue steps
            const int32_t layer = count / f.params[2];
            const int32_t offset = spread > 0 ? (layer * 97) % spread - spread / 2 : 0;
            const uint8_t k = (uint8_t)((first + falling) & (MAX_GRAINS - 1));
            grainAge[k] = 0;
            grainHue[k] = packHue(f.hue + offset + randomRange(rng, -20, 20));
            falling++;
            count++;
            // params[0] is in 1/10 grains per second for 100 LEDs, so the pile fills in the
            // same time on every strip length (short strips count as 20 LEDs).
            waitMs += 1000000L / ((int32_t)f.params[0] * (n < 20 ? 20 : n));
            if (waitMs < 0)
                waitMs = 0;
        }
        else if (waitMs < 0)
            waitMs = 0;

        for (uint8_t j = 0; j < falling; j++)
        {
            uint16_t &age = grainAge[(first + j) & (MAX_GRAINS - 1)];
            age = (uint16_t)(age + f.dtMs);
        }
        // The oldest grains land on the pile.
        while (falling > 0)
        {
            const uint32_t age = grainAge[first];
            if ((int32_t)((age * age >> 10) * c >> 8) < top - pileSize * 256)
                break;
            pile[pileSize++] = grainHue[first];
            first = (uint8_t)((first + 1) & (MAX_GRAINS - 1));
            falling--;
        }
        if (pileSize >= n)
            drainQ8 = 0;
    }

    const int32_t shift = drainQ8 > 0 ? drainQ8 : 0;
    for (uint8_t k = 0; k < pileSize; k++)
        addLightAt(out, n, k * 256 - shift, hsvToRgb(pile[k] * 6, 210, 200));
    for (uint8_t j = 0; j < falling; j++)
    {
        const uint8_t k = (uint8_t)((first + j) & (MAX_GRAINS - 1));
        const uint32_t age = grainAge[k];
        maxLightAt(out, n, top - (int32_t)((age * age >> 10) * c >> 8), hsvToRgb(grainHue[k] * 6, 150, 255));
    }
}
} // namespace

// {name, min, max, default, decimals, flags, random min, random max}
extern const Mode SAND_PILE = {"sand pile", render,
    {{"grains/s per 100 LEDs", 5, 400, 60, 1, 0, 20, 120}, {"gravity (LED/s2)", 10, 250, 80, 0, 0, 40, 200},
      {"grains per layer", 1, 20, 6, 0, 0, 3, 15}, {"color spread (deg)", 0, 180, 94, 0, 0, 30, 150}}};
