// Ocean shore: waves roll from the sea (start of the strip) to the beach (end of
// the strip), slow down and grow, break into white foam, and the foam flows back.
// Waves come in sets of 2..4.
//
// Settings: 0 set gap (s, average time between sets), 1 wave speed (LED/s in deep water).
#include "kit.h"

namespace
{
constexpr uint8_t MAX_WAVES = 24;   // more waves than this only with a long strip, slow waves and short gaps
constexpr uint8_t MAX_QUEUE = 16;   // waves of the coming sets, not started yet
constexpr int16_t EMPTY = INT16_MIN;
constexpr int32_t ONE = 65536;      // 1.0 in Q16
constexpr uint16_t FOAM_ONE = 32768; // foam 1.0 in Q15

const Rgb SAND = {70, 50, 22};
const Rgb FOAM = {235, 245, 255};
// exp(-z^2) * 255 for z = 0, 0.25, 0.5 ... 2.5: the shape of a wave crest.
const uint8_t GAUSS[] = {255, 240, 199, 145, 94, 53, 27, 12, 5, 2, 0};

struct Wave
{
    bool active;
    bool broken;
    uint16_t height; // Q16: 65535 = 1
    int16_t speed;   // Q8 LEDs per second in deep water
    int32_t x;       // Q16 position of the crest
};

Wave waves[MAX_WAVES];
int16_t queue[MAX_QUEUE]; // ms until each coming wave starts, EMPTY = free
int32_t nextSetMs;
uint16_t foam[255];  // Q15, 0..1
uint16_t crest[255]; // Q8 sum of the wave crests on each LED, made again each frame

// a + (b - a) * t / 256, t = 0..256.
Rgb blend(Rgb a, Rgb b, int32_t t)
{
    return {(uint8_t)(a.r + ((b.r - a.r) * t >> 8)), (uint8_t)(a.g + ((b.g - a.g) * t >> 8)),
            (uint8_t)(a.b + ((b.b - a.b) * t >> 8))};
}

// c * k / 256, stops at 255.
uint8_t boost(uint8_t c, uint32_t k)
{
    const uint32_t v = c * k >> 8;
    return v > 255 ? 255 : (uint8_t)v;
}

// Integer square root (floor).
uint32_t isqrt(uint32_t v)
{
    uint32_t root = 0;
    for (uint32_t bit = 1UL << 30; bit != 0; bit >>= 2)
    {
        if (v >= root + bit)
        {
            v -= root + bit;
            root = (root >> 1) + bit;
        }
        else
            root >>= 1;
    }
    return root;
}

void startSet(const Frame &f)
{
    Lfsr32 &rng = *f.rng;
    const int32_t count = randomRange(rng, 2, 4);
    for (int32_t k = 0; k < count; k++)
    {
        for (int16_t &q : queue)
        {
            if (q == EMPTY)
            {
                q = (int16_t)(k * randomRange(rng, 2000, 3000)); // 2..3 s between the waves of a set
                break;
            }
        }
    }
    nextSetMs = f.params[0] * randomRange(rng, 750, 1250); // 0.75..1.25 x the gap (s -> ms)
}

void startWave(const Frame &f)
{
    for (Wave &w : waves)
    {
        if (w.active)
            continue;
        w.active = true;
        w.broken = false;
        w.height = (uint16_t)randomRange(*f.rng, 32768, 65535); // 0.5..1
        w.speed = (int16_t)(f.params[1] * randomRange(*f.rng, 218, 294)); // 0.85..1.15 x the speed, Q8
        w.x = -6 * ONE;
        return;
    }
}

void moveWaves(const Frame &f, int32_t beach)
{
    for (Wave &w : waves)
    {
        if (!w.active)
            continue;
        // Waves slow down in shallow water: speed * sqrt(depth), depth >= 0.15.
        int32_t depth = ONE - w.x / beach;
        if (depth < ONE * 15 / 100)
            depth = ONE * 15 / 100;
        const int32_t v = w.speed * (int32_t)isqrt((uint32_t)depth); // Q16 LEDs per second
        w.x += v * f.dtMs / 1000;

        if (!w.broken)
        {
            // Break somewhere at 70..80 % of the beach; high waves break earlier.
            const int32_t at = beach * 256 * randomRange(*f.rng, 700, 800) / 1000;    // Q8
            const int32_t factor = 1331 - (307 * (int32_t)w.height >> 16);            // 1.3 - 0.3 h, Q10
            w.broken = w.x > (at * factor >> 10) << 8;
        }
        if (w.broken)
        {
            w.height -= (uint16_t)((uint32_t)w.height * f.dtMs * 12 / 10000); // -1.2 h per second
            const uint32_t add = (uint32_t)w.height * f.dtMs * 3 / 2000;       // foam + 3 h per second
            const int32_t c = w.x >> 16;
            for (int32_t i = c - 2; i <= c; i++) // the breaking crest makes foam
            {
                if (i >= 0 && i < f.ledCount)
                    foam[i] = (uint16_t)(foam[i] + add > FOAM_ONE ? FOAM_ONE : foam[i] + add);
            }
        }
        if (w.x > (beach + 3) * ONE || w.height < ONE / 20)
            w.active = false;
    }
}

// The foam flows back to the sea (2.5 LED per second) and fades (-0.5 per second).
void moveFoam(const Frame &f)
{
    const uint32_t moved = f.dtMs * 164; // Q16: 2.5 per second
    const uint32_t fade = ONE - f.dtMs * 33;
    const uint8_t n = f.ledCount;
    for (uint8_t i = 0; i < n; i++) // foam[i + 1] is still the old value here
    {
        const uint32_t stays = i == 0 ? ONE : ONE - moved; // LED 0 keeps its foam
        const uint32_t comes = i + 1 < n ? foam[i + 1] * moved : 0;
        const uint32_t v = (foam[i] * stays + comes) >> 16;
        foam[i] = (uint16_t)(v * fade >> 16);
    }
}

// Each wave: a steep front (width 1.5 LEDs) and a long back (6 LEDs).
void makeCrests(const Frame &f)
{
    for (uint8_t i = 0; i < f.ledCount; i++)
        crest[i] = 0;
    for (const Wave &w : waves)
    {
        if (!w.active)
            continue;
        const int32_t xQ8 = w.x >> 8;
        const int32_t c = xQ8 >> 8;
        for (int32_t i = c - 16; i <= c + 5; i++)
        {
            if (i < 0 || i >= f.ledCount)
                continue;
            const int32_t d = i * 256 - xQ8;
            const int32_t z = d > 0 ? d * 171 >> 8 : -d * 43 >> 8; // d / 1.5 or d / 6, Q8
            const int32_t k = z >> 6;                               // GAUSS step: 0.25
            if (k >= 10)
                continue;
            const int32_t g = GAUSS[k] + ((GAUSS[k + 1] - GAUSS[k]) * (z & 63) >> 6);
            crest[i] = (uint16_t)(crest[i] + ((w.height >> 8) * g >> 8));
        }
    }
}
} // namespace

void renderOceanShore(const Frame &f, Rgb *out)
{
    if (f.start)
    {
        for (Wave &w : waves)
            w.active = false;
        for (int16_t &q : queue)
            q = EMPTY;
        for (uint16_t &v : foam)
            v = 0;
        nextSetMs = 500;
    }
    const uint8_t n = f.ledCount;
    int32_t beach = n * 88 / 100; // LEDs after this are sand
    if (beach < 1)
        beach = 1;

    for (int16_t &q : queue)
    {
        if (q != EMPTY)
            q = (int16_t)(q - f.dtMs);
    }
    nextSetMs -= f.dtMs;
    if (nextSetMs <= 0)
        startSet(f);
    for (int16_t &q : queue)
    {
        if (q != EMPTY && q <= 0)
        {
            q = EMPTY;
            startWave(f);
        }
    }

    moveWaves(f, beach);
    moveFoam(f);
    makeCrests(f);

    const Rgb deep = hsvToRgb(1050, 255, 45);
    const Rgb shallow = hsvToRgb(760, 220, 110);
    const uint32_t perLed = (uint32_t)256 * 65536 / beach; // water colour step per LED, Q16
    for (uint8_t i = 0; i < n; i++)
    {
        if (i >= beach + 2)
        {
            out[i] = SAND;
            continue;
        }
        const Rgb water = blend(deep, shallow, i >= beach ? 256 : (int32_t)(i * perLed >> 16));
        const uint32_t c = crest[i];
        const uint32_t toShallow = c * 154 >> 8; // crest * 0.6
        const Rgb sea = blend(water, shallow, toShallow > 256 ? 256 : (int32_t)toShallow);
        const uint32_t light = 256 + (c * 205 >> 8); // 1 + crest * 0.8
        // Foam on top, with a small random sparkle: 0.75..1 x the foam.
        const uint32_t k = (uint32_t)foam[i] * (192 + (f.rng->nextByte() >> 2)) >> 15; // 0..255
        out[i] = {add8(boost(sea.r, light), FOAM.r * k >> 8), add8(boost(sea.g, light), FOAM.g * k >> 8),
                  add8(boost(sea.b, light), FOAM.b * k >> 8)};
    }
}

// {name, min, max, default, decimals, flags, random min, random max}
extern const Mode OCEAN_SHORE = {"ocean shore", renderOceanShore,
    {{"set gap (s)", 3, 40, 12, 0, 0, 6, 25}, {"wave speed (LED/s)", 3, 40, 12, 0, 0, 6, 25}}};
