// Cell division: a reaction-diffusion model (Gray-Scott).
// Two chemicals, u and v, react and spread along the strip. With these rates a
// spot of v grows and splits into two, again and again, like dividing cells.
// When the number of cells does not change for 6 s (the strip is full), all
// cells but one die, and the one left divides again.
//
// Settings: 0 steps per second (simulation speed).
#include "kit.h"

namespace
{
// u and v are Q15: 32768 = 1.0. They stay in 0..1, so int16 is enough (1.0 is stored as 32767).
constexpr int32_t ONE = 32768;
// Rates in Q15: feed F = 0.04, kill K = 0.06, diffusion DU = 0.2, DV = 0.1 (per step).
constexpr int32_t FEED = 1311;
constexpr int32_t FEED_KILL = 3277; // F + K
constexpr int32_t DIFFUSE_U = 6554;
constexpr int32_t DIFFUSE_V = 3277;
constexpr int32_t ROUND = 1 << 14;    // add before >> 15, so that rounding has no bias
constexpr uint8_t MAX_STEPS = 150;    // per frame: 1500 steps/s x 100 ms
constexpr int32_t CELL_MIN = 6554;    // a cell is a peak of v above 0.2
constexpr uint32_t STABLE_MS = 6000;  // no division for this long: all cells but one die

int16_t u[255];
int16_t v[255];
uint8_t isCell[32]; // one bit per LED: a peak of v
uint32_t pendingSteps; // steps to run, in 1/1000 step
uint8_t cellCount;
uint32_t sameForMs; // time since the cell count last changed

int16_t clamp15(int32_t x)
{
    return (int16_t)(x < 0 ? 0 : x > 32767 ? 32767 : x);
}

// A new spot of v, 9 LEDs wide, around LED x.
void seed(const Frame &f, int32_t x)
{
    for (int32_t i = x - 4; i <= x + 4; i++)
    {
        if (i >= 0 && i < f.ledCount)
        {
            u[i] = ONE / 2;
            v[i] = (int16_t)(ONE / 4 + randomRange(*f.rng, 0, ONE / 20)); // 0.25..0.30
        }
    }
}

// One step of the model for all LEDs. The ends of the strip are closed (no flow out).
void step(uint8_t n)
{
    int32_t leftU = u[0], leftV = v[0]; // old values of LED i - 1
    for (uint8_t i = 0; i < n; i++)
    {
        const int32_t cu = u[i], cv = v[i];
        const int32_t rightU = i + 1 < n ? u[i + 1] : cu;
        const int32_t rightV = i + 1 < n ? v[i + 1] : cv;
        const int32_t lapU = leftU + rightU - 2 * cu;
        const int32_t lapV = leftV + rightV - 2 * cv;
        const int32_t uvv = (((cu * cv + ROUND) >> 15) * cv + ROUND) >> 15;
        u[i] = clamp15(cu + ((DIFFUSE_U * lapU + FEED * (ONE - cu) + ROUND) >> 15) - uvv);
        v[i] = clamp15(cv + ((DIFFUSE_V * lapV - FEED_KILL * cv + ROUND) >> 15) + uvv);
        leftU = cu;
        leftV = cv;
    }
}

// Mark the peaks of v above 0.2; returns how many. With integers two LEDs of a peak
// can have the same value: only the first one counts, so the count does not flicker.
uint8_t findCells(uint8_t n)
{
    uint8_t count = 0;
    for (uint8_t &b : isCell)
        b = 0;
    for (uint8_t i = 1; i + 1 < n; i++)
    {
        if (v[i] > CELL_MIN && v[i] > v[i - 1] && v[i] >= v[i + 1])
        {
            isCell[i >> 3] |= (uint8_t)(1 << (i & 7));
            count++;
        }
    }
    return count;
}

// All cells but a random one die: v drops to 1/10 around them (+-6 LEDs).
void killAllButOne(const Frame &f, uint8_t count)
{
    const int32_t keep = randomRange(*f.rng, 0, count - 1);
    int32_t k = 0;
    for (int32_t x = 1; x + 1 < f.ledCount; x++)
    {
        if (!(isCell[x >> 3] & (1 << (x & 7))))
            continue;
        if (k++ == keep)
            continue;
        for (int32_t i = x - 6; i <= x + 6; i++)
        {
            if (i >= 0 && i < f.ledCount)
                v[i] = (int16_t)(v[i] * 3277 >> 15);
        }
    }
}
} // namespace

void renderCellDivision(const Frame &f, Rgb *out)
{
    const uint8_t n = f.ledCount;
    if (f.start)
    {
        for (int16_t &x : u)
            x = ONE - 1;
        for (int16_t &x : v)
            x = 0;
        pendingSteps = 0;
        cellCount = 0;
        sameForMs = 0;
        seed(f, randomRange(*f.rng, 30, 70) * n / 100);
    }

    pendingSteps += (uint32_t)f.dtMs * f.params[0];
    uint32_t steps = pendingSteps / 1000;
    pendingSteps -= steps * 1000;
    if (steps > MAX_STEPS)
        steps = MAX_STEPS;
    for (uint32_t s = 0; s < steps; s++)
        step(n);

    const uint8_t count = findCells(n);
    if (count == 0)
        seed(f, randomRange(*f.rng, 20, 80) * n / 100);
    sameForMs = count == cellCount ? sameForMs + f.dtMs : 0;
    cellCount = count;
    if (sameForMs > STABLE_MS && count > 0)
    {
        sameForMs = 0;
        killAllButOne(f, count);
    }

    for (uint8_t i = 0; i < n; i++)
    {
        uint32_t level = (uint32_t)v[i] * 1138 >> 16; // v / 0.45, 0..255
        if (level > 255)
            level = 255;
        int32_t hue = (int32_t)f.hue + (int32_t)(level * 300 >> 8);
        if (hue >= HUE_STEPS)
            hue -= HUE_STEPS;
        out[i] = hsvToRgb((uint16_t)hue, (uint8_t)(255 - (level * 100 >> 8)), (uint8_t)(8 + (level * 230 >> 8)));
    }
}

// {name, min, max, default, decimals, flags, random min, random max}
extern const Mode CELL_DIVISION = {"cell division", renderCellDivision,
    {{"steps per second", 30, 1500, 300, 0, 0, 150, 800}}};
