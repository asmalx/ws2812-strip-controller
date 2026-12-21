// Heartbeat: "lub-dub". Each beat sends a pulse from the middle of the strip
// to the ends, and the strip glows for a moment.
//
// Settings: 0 beats per minute, 1 pulse speed (LED/s), 2 pulse width (1/10 LED),
//           3 glow (%: weak light between the beats), 4 colour (0 red, 1 the main colour).
#include "kit.h"

namespace
{
constexpr uint8_t MAX_PULSES = 12;     // 1.5 s life, up to 2 per beat at 180 BPM: 9
constexpr uint16_t PULSE_LIFE_MS = 1500;
constexpr uint16_t DUB_DELAY_MS = 220; // from "lub" to "dub"
const Rgb RED = {255, 0, 0};

struct Pulse
{
    bool active;
    uint8_t strength; // 0..255
    uint16_t age;     // ms
};

Pulse pulses[MAX_PULSES];
uint32_t phaseMs; // time since the last "lub"

// e^-x for x in Q8 (256 = 1), result 0..256.
uint16_t expNeg(uint32_t xQ8)
{
    const uint32_t y = xQ8 * 369 >> 8; // x * log2(e), Q8
    const uint32_t whole = y >> 8;
    if (whole >= 9)
        return 0;
    const uint32_t f = y & 0xFF;
    // 2^-f ~ 1 - 0.6565 f + 0.1565 f^2, Q16
    const uint32_t p = 65536 - (f * 43025 >> 8) + (f * f * 10257 >> 16);
    return (uint16_t)((p >> whole) >> 8);
}

void addPulse(uint8_t strength)
{
    for (Pulse &p : pulses)
    {
        if (!p.active)
        {
            p = {true, strength, 0};
            return;
        }
    }
}

// What one pulse adds, ready for the per-LED loop.
struct Wave
{
    int32_t front;   // Q8 distance from the middle
    uint16_t moving; // 0..256: strength of the pulse that moves out
    uint16_t glow;   // 0..256: the strip flashes a little
};

void render(const Frame &f, Rgb *out)
{
    const uint32_t period = 60000UL / (uint16_t)f.params[0];
    if (f.start)
    {
        for (Pulse &p : pulses)
            p.active = false;
        phaseMs = 0;
        addPulse(255); // start with a beat
    }

    const uint32_t old = phaseMs;
    phaseMs += f.dtMs;
    bool wrapped = false;
    if (phaseMs >= period)
    {
        phaseMs %= period;
        wrapped = true;
        addPulse(255); // lub
    }
    if ((old < DUB_DELAY_MS && phaseMs >= DUB_DELAY_MS) || (wrapped && (old < DUB_DELAY_MS || phaseMs >= DUB_DELAY_MS)))
        addPulse(153); // dub, 0.6

    Wave waves[MAX_PULSES];
    uint8_t count = 0;
    for (Pulse &p : pulses)
    {
        if (!p.active)
            continue;
        p.age += f.dtMs;
        if (p.age >= PULSE_LIFE_MS)
        {
            p.active = false;
            continue;
        }
        Wave &w = waves[count++];
        w.front = (int32_t)p.age * f.params[1] * 256 / 1000;
        w.moving = (uint16_t)(p.strength * expNeg((uint32_t)p.age * 384 / 1000) >> 8); // e^(-1.5 age)
        w.glow = (uint16_t)(p.strength * expNeg((uint32_t)p.age * 2048 / 1000) >> 9);  // 0.5 e^(-8 age)
    }

    const Rgb color = f.params[4] == 0 ? RED : hsvToRgb(f.hue, 255, 255);
    const int32_t centre = (f.ledCount - 1) * 128;                // Q8
    const uint32_t invWidth = (10UL << 16) / (uint16_t)f.params[2]; // d / width = d * invWidth >> 16 (Q8)
    const int32_t reach = 3 * f.params[2] * 256 / 10;              // the moving pulse: 3 widths
    const uint32_t invHalf = (2UL << 16) / f.ledCount;              // e^(-d / (n/2)): d * invHalf >> 16
    const uint16_t base = (uint16_t)(f.params[3] * 256 / 100);
    for (uint8_t i = 0; i < f.ledCount; i++)
    {
        int32_t d = i * 256 - centre;
        if (d < 0)
            d = -d;
        const uint32_t near = expNeg((uint32_t)d * invHalf >> 16); // 0..256
        uint32_t light = base;
        for (uint8_t k = 0; k < count; k++)
        {
            const Wave &w = waves[k];
            light += w.glow * near >> 8;
            int32_t x = d - w.front;
            if (x < 0)
                x = -x;
            if (x < reach)
            {
                const uint32_t xw = (uint32_t)x * invWidth >> 16; // Q8, 0..768
                light += w.moving * expNeg(xw * xw >> 8) >> 8;
            }
        }
        out[i] = scaleColor(color, (uint8_t)(light > 255 ? 255 : light));
    }
}
} // namespace

// {name, min, max, default, decimals, flags, random min, random max}
extern const Mode HEARTBEAT = {"heartbeat", render,
    {{"beats per minute", 30, 180, 70, 0, 0, 50, 100},
     {"pulse speed (LED/s)", 10, 200, 60, 0, 0, 40, 120},
     {"pulse width (LEDs)", 5, 100, 30, 1, 0, 20, 60},
     {"glow (%)", 0, 30, 5, 0, 0, 5, 12},
     {"color", 0, 1, 0, 0, 0, 0, 1}}};
