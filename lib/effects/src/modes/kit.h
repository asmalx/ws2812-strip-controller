#pragma once
// Small integer tools for the effects in this folder.
//
// Conventions:
//   - positions on the strip are Q8: 256 = one LED, so x = 10.5 LEDs is 2688;
//   - speeds are Q8 LEDs per second; distance in one frame = speed * dtMs / 1000;
//   - brightness factors are 0..255 (255 = 100 %).
#include "modes.h"

// Random number lo..hi (both included). Needs hi - lo < 65536.
inline int32_t randomRange(Lfsr32 &rng, int32_t lo, int32_t hi)
{
    const uint32_t r = ((uint32_t)rng.nextByte() << 8) | rng.nextByte();
    return lo + (int32_t)((r * (uint32_t)(hi - lo + 1)) >> 16);
}

// True with a chance of perMille / 1000.
inline bool chance(Lfsr32 &rng, uint16_t perMille)
{
    return randomRange(rng, 0, 999) < perMille;
}

// True if an event happens in a frame of dtMs, for a rate in 1/100 events per second (150 = 1.5/s).
inline bool eventInFrame(Lfsr32 &rng, uint16_t ratePer100s, uint16_t dtMs)
{
    // Chance = rate * dt / 100000. Compare a 16-bit random number with
    // rate * dt * 65536 / 100000 (671 / 1024 = 0.6553). Fits in 32 bits for rate * dt < 6 400 000.
    const uint32_t r = ((uint32_t)rng.nextByte() << 8) | rng.nextByte();
    return r < ((uint32_t)ratePer100s * dtMs * 671 >> 10);
}

inline uint8_t add8(uint8_t a, uint16_t b)
{
    const uint16_t s = a + b;
    return s > 255 ? 255 : (uint8_t)s;
}

// c * k / 255.
inline Rgb scaleColor(Rgb c, uint8_t k)
{
    return {(uint8_t)(c.r * k / 255), (uint8_t)(c.g * k / 255), (uint8_t)(c.b * k / 255)};
}

// Colour between a (t = 0) and b (t = 255).
inline Rgb mixColor(Rgb a, Rgb b, uint8_t t)
{
    return {(uint8_t)(a.r + ((b.r - a.r) * t) / 255), (uint8_t)(a.g + ((b.g - a.g) * t) / 255),
            (uint8_t)(a.b + ((b.b - a.b) * t) / 255)};
}

// Add c * k / 255 to LED i. Light adds up and stops at 255. i outside the strip: no effect.
inline void addLight(Rgb *out, uint8_t n, int32_t i, Rgb c, uint8_t k = 255)
{
    if (i < 0 || i >= n || k == 0)
        return;
    Rgb &p = out[i];
    p.r = add8(p.r, (uint16_t)(c.r * k / 255));
    p.g = add8(p.g, (uint16_t)(c.g * k / 255));
    p.b = add8(p.b, (uint16_t)(c.b * k / 255));
}

// Add light at a position between LEDs (xQ8): split it on the 2 nearest LEDs.
inline void addLightAt(Rgb *out, uint8_t n, int32_t xQ8, Rgb c, uint8_t k = 255)
{
    const int32_t i = xQ8 >> 8; // floor, also for negative x
    const uint8_t frac = (uint8_t)(xQ8 & 0xFF);
    addLight(out, n, i, c, (uint8_t)(k * (256 - frac) >> 8));
    addLight(out, n, i + 1, c, (uint8_t)(k * frac >> 8));
}

// Black -> red -> orange -> yellow -> white, heat 0..255 (like a flame).
inline Rgb heatColor(uint8_t heat)
{
    const uint16_t t = heat * 3; // 0..765
    if (t < 256)
        return {(uint8_t)t, 0, 0};
    if (t < 512)
        return {255, (uint8_t)(t - 256), 0};
    return {255, 255, (uint8_t)(t - 512)};
}

// sin(2 pi * angle / 65536) * 32767. A polynomial approximation, error < 0.5 %.
inline int16_t sin16(uint16_t angle)
{
    // Fold into the first quarter, then use a polynomial on x = 0..1 (Q15).
    const bool negative = angle >= 32768;
    uint16_t a = angle & 0x7FFF;           // 0..pi
    if (a > 16384)
        a = (uint16_t)(32768 - a);         // 0..pi/2
    const int32_t x = (int32_t)a * 2;      // Q15: 0..32768 = 0..pi/2
    // sin(pi/2 * x) ~ x * (1.5707963 - x^2 * (0.6459640 - x^2 * 0.0796926))
    const int32_t x2 = (x * x) >> 15;
    int32_t y = 2611;                          // 0.0796926 in Q15
    y = 21167 - ((x2 * y) >> 15);              // 0.6459640
    y = 51472 - ((x2 * y) >> 15);              // 1.5707963
    y = (x * y) >> 15;
    if (y > 32767)
        y = 32767;
    return (int16_t)(negative ? -y : y);
}

inline int16_t cos16(uint16_t angle)
{
    return sin16((uint16_t)(angle + 16384));
}

// Fade factor (0..255) for 'decay' per second: returns 255 * (1 - decay)^(dtMs/1000),
// linearised for short frames. decayPerSecond is 0..255 (255 = all light gone in 1 s).
inline uint8_t fadeFactor(uint16_t decayPerSecond, uint16_t dtMs)
{
    const uint32_t loss = (uint32_t)decayPerSecond * dtMs / 1000;
    return loss >= 255 ? 0 : (uint8_t)(255 - loss);
}
