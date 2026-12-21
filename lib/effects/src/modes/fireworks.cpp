// Fireworks: a rocket flies up, slows down and explodes into sparks.
// The sparks fly apart, flash white, change to a colour, crackle and go out.
//
// Settings: 0 launch gap (1/10 s), 1 sparks per burst, 2 spark speed (LED/s),
//           3 spark drag (1/10 per s).
#include "kit.h"

namespace
{
constexpr uint8_t MAX_ROCKETS = 2;
constexpr uint8_t MAX_SPARKS = 64;
constexpr uint8_t MAX_FLASHES = 2;
constexpr uint16_t FLASH_MS = 300;
constexpr uint16_t WHITE_MS = 150; // a new spark is white, then it changes to its colour

const Rgb WHITE = {255, 255, 255};
const Rgb HEAD = {255, 255, 230};
// Rocket tail, from the head back: yellow -> orange -> red -> dark.
const Rgb TAIL[] = {{255, 200, 60}, {255, 130, 20}, {230, 70, 0}, {160, 30, 0}, {90, 10, 0}, {45, 3, 0}};
constexpr uint8_t TAIL_COLORS = sizeof(TAIL) / sizeof(TAIL[0]);
// Burst colours: red, orange, gold, green, blue, violet, magenta.
const uint16_t BURST_HUES[] = {0, 120, 230, 512, 900, 1100, 1300};

struct Rocket
{
    bool active;
    int8_t direction; // +1 or -1
    uint8_t tail;     // 3..7 LEDs, head included
    int32_t x;        // Q8
    int32_t speed;    // Q8 LEDs per second
    int32_t decel;    // Q8 LEDs per second^2: the rocket stops at its target
};

struct Spark
{
    bool active;
    Rgb color;
    int32_t x;     // Q8
    int32_t v;     // Q8 LEDs per second, + or -
    uint16_t age;  // ms
    uint16_t life; // ms
};

struct Flash
{
    bool active;
    int32_t x; // Q8
    uint16_t age;
};

Rocket rockets[MAX_ROCKETS];
Spark sparks[MAX_SPARKS];
Flash flashes[MAX_FLASHES];
int32_t nextLaunchMs;

void launch(const Frame &f)
{
    for (Rocket &r : rockets)
    {
        if (r.active)
            continue;
        Lfsr32 &rng = *f.rng;
        const bool fromStart = chance(rng, 500);
        const int32_t distance = randomRange(rng, 35, 90) * f.ledCount * 256 / 100; // Q8
        r.active = true;
        r.direction = fromStart ? 1 : -1;
        r.tail = (uint8_t)randomRange(rng, 3, 7);
        r.x = fromStart ? 0 : (f.ledCount - 1) * 256;
        r.speed = randomRange(rng, 45, 75) * 256;
        r.decel = r.speed * r.speed / (2 * distance); // v^2 = 2 a d
        return;
    }
}

void addSpark(int32_t x, int32_t v, uint16_t life, Rgb color)
{
    for (Spark &s : sparks)
    {
        if (!s.active)
        {
            s = {true, color, x, v, 0, life};
            return;
        }
    }
}

void explode(const Frame &f, const Rocket &rocket)
{
    Lfsr32 &rng = *f.rng;
    for (Flash &fl : flashes)
    {
        if (!fl.active)
        {
            fl = {true, rocket.x, 0};
            break;
        }
    }

    const uint16_t hue = chance(rng, 300) ? f.hue : BURST_HUES[randomRange(rng, 0, 6)];
    const Rgb first = hsvToRgb(hue, 230, 255);
    const Rgb second = chance(rng, 350) ? hsvToRgb(wrapHue(hue + HUE_STEPS / 2), 230, 255) : first;
    const int32_t count = f.params[1] * randomRange(rng, 6, 14) / 10;
    for (int32_t i = 0; i < count; i++)
    {
        const int32_t speed = f.params[2] * randomRange(rng, 38, 256); // Q8: 15..100 % of max
        addSpark(rocket.x, chance(rng, 500) ? speed : -speed, (uint16_t)randomRange(rng, 900, 2200),
                 chance(rng, 500) ? first : second);
    }
}

void moveRockets(const Frame &f, Rgb *out)
{
    for (Rocket &r : rockets)
    {
        if (!r.active)
            continue;
        r.speed -= r.decel * f.dtMs / 1000;
        r.x += r.direction * r.speed * f.dtMs / 1000;
        if (r.speed <= 5 * 256)
        {
            r.active = false;
            explode(f, r);
            continue;
        }
        addLightAt(out, f.ledCount, r.x, HEAD);
        for (uint8_t k = 1; k < r.tail; k++)
        {
            const Rgb color = TAIL[(k - 1) * TAIL_COLORS / (r.tail - 1)];
            addLightAt(out, f.ledCount, r.x - r.direction * k * 256, color, (uint8_t)randomRange(*f.rng, 128, 255));
        }
    }
}

void drawFlashes(const Frame &f, Rgb *out)
{
    for (Flash &fl : flashes)
    {
        if (!fl.active)
            continue;
        fl.age += f.dtMs;
        if (fl.age >= FLASH_MS)
        {
            fl.active = false;
            continue;
        }
        const uint32_t left = FLASH_MS - fl.age;
        const uint8_t k = (uint8_t)(255 * left * left / (FLASH_MS * FLASH_MS)); // fades fast
        const int32_t centre = fl.x >> 8;
        for (int32_t i = centre - 4; i <= centre + 5; i++)
        {
            const int32_t distance = i * 256 - fl.x;
            const int32_t near = 1152 - (distance < 0 ? -distance : distance); // 4.5 LEDs, Q8
            if (near > 0)
                addLight(out, f.ledCount, i, WHITE, (uint8_t)(k * near / 1152));
        }
    }
}

void moveSparks(const Frame &f, Rgb *out)
{
    for (Spark &s : sparks)
    {
        if (!s.active)
            continue;
        s.age += f.dtMs;
        if (s.age >= s.life)
        {
            s.active = false;
            continue;
        }
        s.v -= s.v * f.params[3] * f.dtMs / 10000; // drag (1/10 per second)
        s.x += s.v * f.dtMs / 1000;

        const uint8_t t = (uint8_t)((uint32_t)s.age * 255 / s.life); // 0..255 of the life
        const uint8_t left = 255 - t;
        uint8_t k = (uint8_t)((left + left * left / 255) / 2); // about (1 - t)^1.5
        Rgb color = mixColor(WHITE, s.color, (uint8_t)(s.age >= WHITE_MS ? 255 : s.age * 255 / WHITE_MS));
        if (t > 115) // crackle: random flicker and white glitter at the end
        {
            const int32_t roll = randomRange(*f.rng, 0, 99);
            if (roll < 35)
                k /= 10;
            else if (roll < 42)
                color = WHITE;
        }
        addLightAt(out, f.ledCount, s.x, color, k);
        addLightAt(out, f.ledCount, s.x - (s.v > 0 ? 256 : -256), scaleColor(color, 77), k); // short trail
    }
}
} // namespace

void renderFireworks(const Frame &f, Rgb *out)
{
    if (f.start)
    {
        for (Rocket &r : rockets)
            r.active = false;
        for (Spark &s : sparks)
            s.active = false;
        for (Flash &fl : flashes)
            fl.active = false;
        nextLaunchMs = 300;
    }

    nextLaunchMs -= f.dtMs;
    if (nextLaunchMs <= 0)
    {
        launch(f);
        nextLaunchMs = f.params[0] * randomRange(*f.rng, 40, 160); // 0.4..1.6 x the gap (1/10 s -> ms)
    }
    moveRockets(f, out);
    drawFlashes(f, out);
    moveSparks(f, out);
}

// {name, min, max, default, decimals, flags, random min, random max}
extern const Mode FIREWORKS = {"fireworks", renderFireworks,
    {{"launch gap (s)", 3, 80, 22, 1, 0, 8, 40}, {"sparks", 3, 30, 12, 0, 0, 6, 24},
      {"spark speed (LED/s)", 10, 80, 38, 0, 0, 20, 60}, {"spark drag", 5, 60, 22, 1, 0, 10, 40}}};
