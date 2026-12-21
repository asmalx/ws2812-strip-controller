// Pendulum wave: each LED is a pendulum with a slightly different length.
// LED i swings (FIRST + i) times in one cycle. All start together, then they make
// travelling waves, standing waves, groups and what looks like chaos, and after
// one cycle they are all together again.
//
// Settings: 0 cycle (s), 1 first swings (swings of LED 0 in one cycle).
#include "kit.h"

namespace
{
uint32_t cycleMs; // position in the cycle: kept when the cycle setting changes, so it does not jump

// floor(t * 2^32 / cycle), for t < cycle: the cycle position as a 32-bit fraction of a turn.
// Long division one bit at a time: no 64-bit maths. cycle < 2^20, so r < 2^21.
uint32_t turnFraction(uint32_t t, uint32_t cycle)
{
    uint32_t r = t;
    uint32_t q = 0;
    for (uint8_t bit = 0; bit < 32; bit++)
    {
        r <<= 1;
        q <<= 1;
        if (r >= cycle)
        {
            r -= cycle;
            q |= 1;
        }
    }
    return q;
}
} // namespace

void renderPendulumWave(const Frame &f, Rgb *out)
{
    const uint32_t cycle = (uint32_t)f.params[0] * 1000;
    if (f.start)
        cycleMs = 0;
    cycleMs += f.dtMs;
    if (cycleMs >= cycle)
        cycleMs %= cycle;

    // The phase of LED i is (FIRST + i) * t / cycle turns. As a 32-bit fraction of a turn
    // it wraps by itself, so a step of 'base' per LED gives every phase without a division.
    const uint32_t base = turnFraction(cycleMs, cycle);
    uint32_t phase = (uint32_t)f.params[1] * base;
    for (uint8_t i = 0; i < f.ledCount; i++, phase += base)
    {
        const uint16_t angle = (uint16_t)(phase >> 16);
        const uint32_t up = (uint32_t)(cos16(angle) + 32767) >> 8; // (1 + cos) / 2: 0..255
        const uint32_t val = 20 + (up * up * 217 >> 16);           // squared: short bright flashes, 20..235
        int32_t hue = (int32_t)f.hue + ((int32_t)sin16(angle) * 260 >> 15); // +-260 hue steps
        if (hue < 0)
            hue += HUE_STEPS;
        else if (hue >= HUE_STEPS)
            hue -= HUE_STEPS;
        out[i] = hsvToRgb((uint16_t)hue, 255, (uint8_t)val);
    }
}

// {name, min, max, default, decimals, flags, random min, random max}
extern const Mode PENDULUM_WAVE = {"pendulum wave", renderPendulumWave,
    {{"cycle (s)", 20, 300, 90, 0, 0, 40, 200}, {"first swings", 1, 60, 15, 0, 0, 5, 40}}};
