// Bouncing: balls or popcorn. Things pop up from the floor (LED 0), fall back
// and bounce. Each bounce keeps only part of the speed; a thing that would bounce
// lower than 1 LED is gone, and a new one pops up.
//   Bouncing balls: few balls, high bounce, pop at once, coloured.
//   Popcorn: many kernels, low bounce (one bounce, then gone), a few pops per
//   second, white puffs with a coloured edge, a glowing pan.
//
// Settings: 0 balls (most at the same time), 1 gravity (LED/s^2),
//           2 bounce (% of the speed kept), 3 pops (1/10 per second),
//           4 pan (glow of the pan at LED 0), 5 white (%: coloured ball .. white puff).
#include "kit.h"

namespace
{
constexpr uint8_t MAX_BALLS = 24;
const Rgb PUFF = {255, 240, 200};

struct Ball
{
    bool active;
    int32_t y; // height, Q8 LEDs
    int32_t v; // Q8 LEDs per second, up is positive
};

Ball balls[MAX_BALLS];

// Integer square root (floor).
uint32_t isqrt(uint32_t x)
{
    uint32_t root = 0;
    uint32_t bit = 1UL << 30;
    while (bit > x)
        bit >>= 2;
    while (bit != 0)
    {
        if (x >= root + bit)
        {
            x -= root + bit;
            root = (root >> 1) + bit;
        }
        else
        {
            root >>= 1;
        }
        bit >>= 2;
    }
    return root;
}

void render(const Frame &f, Rgb *out)
{
    const uint8_t n = f.ledCount;
    uint8_t count = (uint8_t)f.params[0];
    if (count > n / 4 + 1) // at least about 4 LEDs per ball
        count = (uint8_t)(n / 4 + 1);
    const int32_t gravity = f.params[1];
    const int32_t bounce = f.params[2];
    const uint8_t pan = (uint8_t)f.params[4];
    const uint8_t white = (uint8_t)(f.params[5] * 255 / 100);
    Lfsr32 &rng = *f.rng;
    if (f.start)
    {
        for (Ball &b : balls)
            b.active = false;
    }

    // A new pop, if there is room.
    uint8_t alive = 0;
    for (uint8_t k = 0; k < count; k++)
        alive += balls[k].active ? 1 : 0;
    if (alive < count && eventInFrame(rng, (uint16_t)(f.params[3] * 10), f.dtMs))
    {
        for (uint8_t k = 0; k < count; k++)
        {
            Ball &b = balls[k];
            if (b.active)
                continue;
            // Start speed to reach 40..100 % of the strip: v = sqrt(2 g h).
            const uint32_t height = (uint32_t)(n - 1) * 256 * randomRange(rng, 40, 100) / 100; // Q8
            b = {true, 0, (int32_t)isqrt(2 * gravity * height) * 16};
            break;
        }
    }
    // Balls beyond the setting (it was turned down) are gone.
    for (uint8_t k = count; k < MAX_BALLS; k++)
        balls[k].active = false;

    if (pan > 0) // the hot pan
    {
        for (uint8_t i = 0; i < 3; i++)
            addLight(out, n, i, hsvToRgb(40, 255, (uint8_t)(pan * (10 - 3 * i) / 10)));
    }

    const int32_t top = (n - 1) * 256;
    const int32_t minBounce = (int32_t)isqrt(2 * gravity * 65536); // speed to bounce 1 LED high, Q8
    for (uint8_t k = 0; k < count; k++)
    {
        Ball &b = balls[k];
        if (!b.active)
            continue;
        b.v -= gravity * 256 * f.dtMs / 1000;
        b.y += b.v * f.dtMs / 1000;
        if (b.y < 0) // the floor
        {
            b.y = -b.y * bounce / 100;
            b.v = -b.v * bounce / 100;
            if (b.v < minBounce)
            {
                b.active = false;
                continue;
            }
        }
        if (b.y > top) // the ceiling (only at low gravity)
        {
            b.y = top;
            b.v = b.v > 0 ? -b.v : b.v;
        }

        // Balls get colours around the colour wheel; puffs stay near the main colour.
        const uint16_t hue = wrapHue((int32_t)f.hue + ((k * HUE_STEPS / count) * (256 - white) >> 8));
        const Rgb color = hsvToRgb(hue, 255, 255);
        addLightAt(out, n, b.y, mixColor(color, PUFF, white));
        // A short trail behind a ball, so that the movement is easy to see.
        addLightAt(out, n, b.y - (b.v >= 0 ? 154 : -154), color, (uint8_t)((255 - white) >> 2));
        // A coloured edge on top of a puff.
        addLightAt(out, n, b.y + 256, hsvToRgb(hue, 200, 255), (uint8_t)(white >> 1));
    }
}
} // namespace

// {name, min, max, default, decimals, flags, random min, random max}
extern const Mode BOUNCING = {"bouncing", render,
    {{"balls", 1, 24, 3, 0, 0, 2, 8}, {"gravity (LED/s2)", 10, 200, 60, 0, 0, 30, 100},
     {"bounce (%)", 10, 95, 80, 0, 0, 30, 85}, {"pops (/s)", 5, 200, 200, 1, PARAM_LOG, 20, 200},
     {"pan", 0, 80, 0, 0, 0, 0, 50}, {"white (%)", 0, 100, 0, 0, 0, 0, 100}}};
