// Cellular automaton: each LED is a cell, on or off. Each step, a cell
// looks at itself and its 2 neighbours and follows a fixed rule (an
// "elementary cellular automaton", for example rule 30, 90, 110 or 184).
// Simple rules make chaos, triangles or traffic jams. Long-lived cells
// change colour. If the pattern dies or loops, a new random row starts.
//
// Settings: 0 rule (index in RULES), 1 steps per second (1/10), 2 cells on in a new row (%).
#include "kit.h"

namespace
{
// Ordered by look: blinking bars and dense noise first, then the rules with
// structure (gliders, traffic, triangles), which the random variation uses.
const uint8_t RULES[] = {73, 57, 45, 105, 150, 90, 30, 110, 54, 184, 62, 18, 126, 22};
constexpr uint8_t RULE_COUNT = sizeof(RULES) / sizeof(RULES[0]);

constexpr uint8_t NOW = 1;  // the cell is on
constexpr uint8_t OLD = 2;  // the cell was on before the last step
constexpr uint8_t NEXT = 4; // the cell is on after this step (only inside step())
constexpr uint16_t MAX_STEPS = 4000; // then a new row starts, loop or not

uint8_t cells[255]; // NOW | OLD
uint8_t age[255];   // steps since the cell was born (stops at 255)
uint8_t hue[255];   // hue / 6 at the birth of the cell
uint8_t size;       // number of cells
uint32_t clockQ16;  // part of the next step, 65536 = one step
uint16_t steps;     // since the last new row

// Loop detection. Rows are compared by a 32-bit hash.
// Short loops: the last RECENT rows. Long loops (Brent): compare the row with
// a saved one; save a new one after 1, 2, 4, 8... steps.
constexpr uint8_t RECENT = 8; // a power of 2
uint32_t recent[RECENT];
uint8_t recentPos;
uint32_t savedHash;
uint16_t power;
uint16_t distance; // steps since the row was saved
uint16_t restartIn; // > 0: a loop was found; steps until a new row

void seed(const Frame &f)
{
    const uint8_t h = (uint8_t)(f.hue * 683 >> 12); // / 6
    const uint16_t perMille = (uint16_t)(f.params[2] * 10);
    size = f.ledCount;
    for (uint8_t i = 0; i < size; i++)
    {
        cells[i] = chance(*f.rng, perMille) ? NOW : 0; // fades in from black
        age[i] = 0;
        hue[i] = h;
    }
    steps = 0;
    for (uint32_t &r : recent)
        r = 0;
    recentPos = 0;
    savedHash = 0;
    power = 1;
    distance = 0;
    restartIn = 0;
}

void step(const Frame &f)
{
    const uint8_t rule = RULES[f.params[0]];
    const uint8_t h = (uint8_t)(f.hue * 683 >> 12);
    uint8_t left = cells[size - 1] & NOW;
    for (uint8_t i = 0; i < size; i++)
    {
        const uint8_t self = cells[i] & NOW;
        const uint8_t right = cells[i + 1 < size ? i + 1 : 0] & NOW;
        if (rule >> (left << 2 | self << 1 | right) & 1)
            cells[i] |= NEXT;
        left = self;
    }

    uint32_t hash = 2166136261u; // FNV-1a over the new row
    bool alive = false;
    for (uint8_t i = 0; i < size; i++)
    {
        const uint8_t c = cells[i];
        const bool on = c & NEXT;
        if (on && !(c & NOW))
        {
            age[i] = 0; // born: it takes the main colour of this moment
            hue[i] = h;
        }
        else if (on && age[i] < 255)
            age[i]++;
        cells[i] = (uint8_t)((on ? NOW : 0) | (c & NOW ? OLD : 0));
        hash = (hash ^ on) * 16777619u;
        alive |= on;
    }

    steps++;
    if (!alive || steps >= MAX_STEPS || (restartIn > 0 && --restartIn == 0))
    {
        seed(f);
        return;
    }
    for (uint8_t j = 1; j <= RECENT && restartIn == 0; j++)
    {
        if (recent[(recentPos - j) & (RECENT - 1)] == hash)
            restartIn = (uint16_t)(2 * j); // a short loop: show it twice more, then start again
    }
    recent[recentPos++ & (RECENT - 1)] = hash;

    distance++;
    if (hash == savedHash)
    {
        if (restartIn == 0)
            restartIn = distance; // a long loop: show it once more, then start again
    }
    else if (distance >= power)
    {
        savedHash = hash;
        power = (uint16_t)(power * 2);
        distance = 0;
    }
}

void render(const Frame &f, Rgb *out)
{
    if (f.start || size != f.ledCount)
    {
        seed(f);
        clockQ16 = 0;
    }

    clockQ16 += (uint32_t)f.dtMs * f.params[1] * 6711 >> 10; // 1/10 steps per s -> Q16 per ms
    while (clockQ16 >= 65536)
    {
        clockQ16 -= 65536;
        step(f);
    }

    // Cross-fade from the old row to the new one.
    const uint16_t t = (uint16_t)(clockQ16 >> 8); // 0..255
    const uint32_t fadeIn = t * 230 >> 8;         // 90 % at most
    const uint32_t fadeOut = (255 - t) * 230 >> 8;
    for (uint8_t i = 0; i < size; i++)
    {
        const uint8_t c = cells[i];
        const uint32_t light = (c & NOW ? fadeIn : 0) + (c & OLD ? fadeOut : 0);
        if (light == 0)
            continue;
        const uint8_t a = age[i] < 12 ? age[i] : 12; // young cells: main colour; old cells move on
        out[i] = hsvToRgb(wrapHue(hue[i] * 6 + a * 40), 230, (uint8_t)light);
    }
}
} // namespace

// {name, min, max, default, decimals, flags, random min, random max}
extern const Mode AUTOMATON = {"automaton", render,
    {{"rule", 0, RULE_COUNT - 1, 7, 0, 0, 5, RULE_COUNT - 1}, {"steps per second", 5, 300, 60, 1, 0, 30, 120},
      {"cells on (%)", 5, 95, 40, 0, 0, 30, 60}}};
