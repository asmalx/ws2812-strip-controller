// Drip: water drops grow at the top of the strip (the last LED), fall,
// and splash at the bottom (LED 0). Small droplets jump up from the splash.
//
// Settings: 0 grow time (1/10 s), 1 gravity (LED/s^2), 2 droplets per splash.
#include "kit.h"

namespace
{
constexpr uint8_t MAX_FALLING = 4;
constexpr uint8_t MAX_DROPLETS = 40; // 4 splashes of 10 droplets

struct Drop
{
    bool active;
    int32_t y; // Q8
    int32_t v; // Q8 LEDs per second, + is up
};

Drop falling[MAX_FALLING];
Drop droplets[MAX_DROPLETS];
uint32_t sizeQ16; // the drop that grows at the top: 65536 = full
uint16_t puddle;  // glow of the water at the bottom: 65535 = full

// Gravity and motion for one frame. Returns true if the drop is below LED 0.
bool fall(Drop &d, int32_t dv, uint16_t dtMs)
{
    d.v -= dv;
    d.y += d.v * dtMs / 1000;
    return d.y < 0;
}

void addDroplet(int32_t v)
{
    for (Drop &d : droplets)
    {
        if (!d.active)
        {
            d = {true, 0, v};
            return;
        }
    }
}

void render(const Frame &f, Rgb *out)
{
    const uint8_t n = f.ledCount;
    Lfsr32 &rng = *f.rng;
    if (f.start)
    {
        for (Drop &d : falling)
            d.active = false;
        for (Drop &d : droplets)
            d.active = false;
        sizeQ16 = 0;
        puddle = 0;
    }

    const Rgb color = hsvToRgb(f.hue, 200, 255);
    const int32_t top = (n - 1) * 256;
    const int32_t dv = f.params[1] * 256 * f.dtMs / 1000; // speed change in this frame, Q8

    // The drop that grows at the top. When it is full and there is room, it falls.
    sizeQ16 += (uint32_t)f.dtMs * 65536 / ((uint32_t)f.params[0] * 100);
    if (sizeQ16 >= 65536)
    {
        for (Drop &d : falling)
        {
            if (!d.active)
            {
                d = {true, top, 0};
                sizeQ16 = 0;
                break;
            }
        }
    }
    const uint32_t s = sizeQ16 >= 65536 ? 255 : sizeQ16 >> 8;
    addLight(out, n, n - 1, color, (uint8_t)(38 + 217 * s * s / 65025)); // 0.15 + 0.85 size^2

    const Rgb tail = scaleColor(color, 77);
    for (Drop &d : falling)
    {
        if (!d.active)
            continue;
        if (fall(d, dv, f.dtMs)) // splash
        {
            d.active = false;
            for (int16_t k = 0; k < f.params[2]; k++)
                addDroplet(d.v * randomRange(rng, 38, 90) / -256); // 15..35 % of the speed, up
            puddle = 65535;
            continue;
        }
        addLightAt(out, n, d.y, color);
        addLightAt(out, n, d.y + 256, tail); // short tail
    }

    for (Drop &d : droplets)
    {
        if (!d.active)
            continue;
        if (fall(d, dv, f.dtMs))
        {
            d.active = false;
            continue;
        }
        addLightAt(out, n, d.y, color, 153);
    }

    // The water at the bottom: a dim glow, bright for a moment after a splash.
    const uint32_t loss = (uint32_t)f.dtMs * 98; // 1.5 per second
    puddle = puddle > loss ? (uint16_t)(puddle - loss) : 0;
    for (uint8_t i = 0; i < 4 && i < n; i++)
        addLight(out, n, i, color, (uint8_t)(20 + ((puddle >> 8) * (4 - i) * 128 >> 10)));
}
} // namespace

// {name, min, max, default, decimals, flags, random min, random max}
extern const Mode DRIP = {"drip", render,
    {{"grow time (s)", 3, 60, 15, 1, 0, 8, 35}, {"gravity (LED/s2)", 15, 200, 70, 0, 0, 30, 150},
      {"splash droplets", 0, 10, 4, 0, 0, 2, 8}}};
