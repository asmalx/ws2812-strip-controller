// Lava lamp: soft blobs of wax move slowly in a dark liquid, join together and split again.
// Each blob makes a field r^2 / (d^2 + 0.5) at distance d (metaballs). The fields add up;
// the wax is where the sum is above 1, and the edge of the wax glows a little.
//
// Settings: 0 speed (1/10: 10 = normal, 20 = two times faster).
#include "kit.h"

namespace
{
constexpr uint8_t MAX_BLOBS = 255 / 25;
constexpr uint32_t FIELD_MAX = 4 * 256; // the field above 4 looks the same as 4

// 2^15 / (1 + k / 32) for k = 0..32: reciprocals of the mantissa, for recip24().
const uint16_t RECIP[33] = {32768, 31775, 30840, 29959, 29127, 28340, 27594, 26887, 26214, 25575, 24966,
                            24385, 23831, 23302, 22795, 22310, 21845, 21400, 20972, 20560, 20165, 19784,
                            19418, 19065, 18725, 18396, 18079, 17772, 17476, 17190, 16913, 16644, 16384};

struct Blob
{
    int32_t home;      // Q8, middle of its movement
    int32_t reach;     // Q8, how far it moves from home
    uint16_t radius2;  // radius^2 in Q8, radius 3..6.5 LEDs
    uint32_t phase[2]; // two slow sine waves, mixed for an irregular path (full turn = 2^32)
    uint32_t step[2];  // phase step for 1 ms at speed 0.1
};

Blob blobs[MAX_BLOBS];
uint8_t blobCount;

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

// 2^24 / u for u = 128..2^25, without a division: u = mantissa * 2^top, and a small
// table (with linear interpolation) gives 1 / mantissa. Error < 0.5 %.
uint32_t recip24(uint32_t u)
{
    const int32_t top = 31 - __builtin_clz(u); // 7..24
    const uint32_t x = u << (31 - top);        // mantissa 1.0..2.0 in Q31
    const uint8_t k = (uint8_t)((x >> 26) & 31);
    const uint32_t frac = (x >> 18) & 0xFF;
    const uint32_t r = RECIP[k] - ((uint32_t)(RECIP[k] - RECIP[k + 1]) * frac >> 8);
    return top >= 9 ? r >> (top - 9) : r << (9 - top);
}

void start(const Frame &f)
{
    Lfsr32 &rng = *f.rng;
    const int32_t n = f.ledCount;
    blobCount = n / 25 < 2 ? 2 : (uint8_t)(n / 25);
    for (uint8_t b = 0; b < blobCount; b++)
    {
        Blob &blob = blobs[b];
        blob.home = randomRange(rng, 51, 204) * n;  // Q8: 0.2..0.8 of the strip
        blob.reach = randomRange(rng, 38, 102) * n; // Q8: 0.15..0.4 of the strip
        const int32_t radius = randomRange(rng, 768, 1664); // Q8: 3..6.5 LEDs
        blob.radius2 = (uint16_t)(radius * radius >> 8);
        // Periods 18..40 s and 7..15 s. Phase step = 2^32 / (period in ms * 10).
        blob.step[0] = 0xFFFFFFFFu / ((uint32_t)randomRange(rng, 18000, 40000) * 10);
        blob.step[1] = 0xFFFFFFFFu / ((uint32_t)randomRange(rng, 7000, 15000) * 10);
        blob.phase[0] = (uint32_t)randomRange(rng, 0, 65535) << 16;
        blob.phase[1] = (uint32_t)randomRange(rng, 0, 65535) << 16;
    }
}

// Blob position in Q8: home + reach * (sin a + 0.3 sin b).
int32_t moveBlob(Blob &blob, uint32_t scaledMs)
{
    blob.phase[0] += blob.step[0] * scaledMs;
    blob.phase[1] += blob.step[1] * scaledMs;
    const int32_t a = sin16((uint16_t)(blob.phase[0] >> 16));
    const int32_t b = sin16((uint16_t)(blob.phase[1] >> 16));
    return blob.home + (blob.reach * (a + (b * 77 >> 8)) >> 15);
}

// Sum of the fields of all blobs at LED i, Q8 (256 = 1.0), up to FIELD_MAX.
uint32_t fieldAt(int32_t i, const int32_t *positions)
{
    uint32_t field = 0;
    for (uint8_t b = 0; b < blobCount; b++)
    {
        int32_t d = i * 256 - positions[b];
        if (d < 0)
            d = -d;
        if (d > 0xFFFF) // more than 255 LEDs away: no effect
            continue;
        const uint32_t u = ((uint32_t)d * (uint32_t)d >> 8) + 128; // d^2 + 0.5, Q8
        field += blobs[b].radius2 * recip24(u) >> 16;              // r^2 / u, Q8
        if (field >= FIELD_MAX)
            return FIELD_MAX;
    }
    return field;
}
} // namespace

void renderLavaLamp(const Frame &f, Rgb *out)
{
    if (f.start)
        start(f);

    const uint32_t scaledMs = (uint32_t)f.dtMs * f.params[0]; // time moves 'speed' times faster
    int32_t positions[MAX_BLOBS];
    for (uint8_t b = 0; b < blobCount; b++)
        positions[b] = moveBlob(blobs[b], scaledMs);

    const Rgb liquid = hsvToRgb(wrapHue(f.hue - 220), 255, 40); // dark liquid, a colour near the blobs
    const Rgb wax = hsvToRgb(f.hue, 255, 235);
    const Rgb rim = hsvToRgb(wrapHue(f.hue + 90), 200, 255);
    for (uint8_t i = 0; i < f.ledCount; i++)
    {
        const int32_t field = (int32_t)fieldAt(i, positions);

        // Wax: smoothstep from field 0.7 (liquid) to 1.3 (wax). t and inside are Q8.
        int32_t t = (field - 179) * 425 >> 8; // (field - 0.7) / 0.6
        t = t < 0 ? 0 : (t > 256 ? 256 : t);
        const int32_t inside = t * t * (768 - 2 * t) >> 16; // t^2 (3 - 2t)
        Rgb &p = out[i];
        p.r = (uint8_t)(liquid.r + ((wax.r - liquid.r) * inside >> 8));
        p.g = (uint8_t)(liquid.g + ((wax.g - liquid.g) * inside >> 8));
        p.b = (uint8_t)(liquid.b + ((wax.b - liquid.b) * inside >> 8));

        // Glow at the edge: 0.35 * e^(-((field - 1) / 0.25)^2).
        const int32_t z = (field - 256) * 4;
        const uint16_t glow = (uint16_t)(90 * expNeg((uint32_t)(z * z) >> 8) >> 8);
        if (glow > 0)
        {
            p.r = add8(p.r, (uint16_t)(rim.r * glow >> 8));
            p.g = add8(p.g, (uint16_t)(rim.g * glow >> 8));
            p.b = add8(p.b, (uint16_t)(rim.b * glow >> 8));
        }
    }
}

// {name, min, max, default, decimals, flags, random min, random max}
extern const Mode LAVA_LAMP = {"lava lamp", renderLavaLamp,
    {{"speed", 1, 50, 10, 1, 0, 4, 25}}};
