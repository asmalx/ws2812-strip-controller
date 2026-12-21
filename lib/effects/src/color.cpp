#include "color.h"

namespace
{
// x / 255 for 0 <= x <= 255 * 255, without a division (the ESP8266 has no
// hardware divider, and the compiler cannot replace "/ 255" by a multiply there).
inline uint32_t div255(uint32_t x)
{
    return (x + 1 + (x >> 8)) >> 8;
}
} // namespace

Rgb hsvToRgb(uint16_t hue, uint8_t sat, uint8_t val)
{
    if (sat == 0)
        return {val, val, val};

    const uint8_t sector = (uint8_t)(hue >> 8); // 0..5
    const uint8_t frac = (uint8_t)(hue & 0xFF); // position inside the sector

    // All results fit in 0..255.
    const uint8_t p = (uint8_t)div255(val * (255 - sat));                        // lowest channel
    const uint8_t q = (uint8_t)div255(val * (255 - div255(sat * frac)));         // falling channel
    const uint8_t t = (uint8_t)div255(val * (255 - div255(sat * (255 - frac)))); // rising channel

    switch (sector)
    {
    default:
    case 0: return {val, t, p}; // red -> yellow
    case 1: return {q, val, p}; // yellow -> green
    case 2: return {p, val, t}; // green -> cyan
    case 3: return {p, q, val}; // cyan -> blue
    case 4: return {t, p, val}; // blue -> magenta
    case 5: return {val, p, q}; // magenta -> red
    }
}

uint16_t wrapHue(int32_t hue)
{
    if (hue >= 0 && hue < HUE_STEPS)
        return (uint16_t)hue; // the common case: no division
    hue %= HUE_STEPS;
    if (hue < 0)
        hue += HUE_STEPS;
    return (uint16_t)hue;
}

int16_t hueDelta(uint16_t from, uint16_t to)
{
    int16_t d = (int16_t)to - (int16_t)from;
    if (d > (int16_t)(HUE_STEPS / 2))
        d -= HUE_STEPS;
    if (d < -(int16_t)(HUE_STEPS / 2))
        d += HUE_STEPS;
    return d;
}
