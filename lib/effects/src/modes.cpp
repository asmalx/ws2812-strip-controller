/*
The mode table, and the 3 noise modes. To add a mode:
  1. write a render function: here for a short one, or in a new file in modes/
     (see modes/fireworks.cpp for an effect with a state);
  2. add a line to MODES at the end of this file, with its settings.
The web page, the emulator and the settings find the new mode themselves.
*/
#include "modes.h"

namespace
{
constexpr uint8_t SATURATION = 255;
constexpr uint8_t BRIGHTNESS = 230;

// Sum of the coarse and fine noise of LED i, centred on 0: about -4095..4095.
int16_t centeredNoise(const Frame &f, uint8_t i)
{
    return (int16_t)((int32_t)f.coarse[i] + f.fine[i] - 4095);
}

// Colours wander around the theme hue, up to +-params[1] degrees.
void renderCloud(const Frame &f, Rgb *out)
{
    const int32_t spread = (int32_t)f.params[1] * HUE_STEPS / 360; // degrees -> hue steps
    for (uint8_t i = 0; i < f.ledCount; i++)
    {
        const int32_t offset = (centeredNoise(f, i) * spread) >> 12;
        out[i] = hsvToRgb(wrapHue((int32_t)f.hue + offset), SATURATION, BRIGHTNESS);
    }
}

// The theme hue and its complement. The sign of the noise selects the colour;
// the brightness grows with the distance from 0, so sign changes become dark gaps.
// params[1] makes the gaps wider: below it, the LED is almost off.
void renderBicolor(const Frame &f, Rgb *out)
{
    const uint16_t complement = wrapHue((int32_t)f.hue + HUE_STEPS / 2);
    const uint16_t gap = (uint16_t)f.params[1];
    for (uint8_t i = 0; i < f.ledCount; i++)
    {
        const int16_t s = centeredNoise(f, i);
        const uint16_t distance = (uint16_t)(s < 0 ? -s : s); // 0..4095
        const uint8_t val = distance > gap ? (uint8_t)(distance >> 4) : 1;
        out[i] = hsvToRgb(s < 0 ? f.hue : complement, SATURATION, val);
    }
}

// The theme hue only; the noise sets the saturation (noise sum / 16 at 100 %, max 255).
// params[1] (%) gives more colour (above 100) or more pale areas (below 100).
void renderSaturation(const Frame &f, Rgb *out)
{
    const uint32_t color = (uint32_t)f.params[1] * 4096 / 100; // 100 % = 4096
    for (uint8_t i = 0; i < f.ledCount; i++)
    {
        const uint32_t sat = ((uint32_t)(f.coarse[i] + f.fine[i]) * color) >> 16;
        out[i] = hsvToRgb(f.hue, (uint8_t)(sat > 255 ? 255 : sat), BRIGHTNESS);
    }
}
} // namespace

// The effects in modes/.
void renderFireworks(const Frame &f, Rgb *out);
void renderFireplace(const Frame &f, Rgb *out);
void renderRaindrops(const Frame &f, Rgb *out);
void renderFireflies(const Frame &f, Rgb *out);
void renderThunderstorm(const Frame &f, Rgb *out);
void renderMeteors(const Frame &f, Rgb *out);
void renderLavaLamp(const Frame &f, Rgb *out);
void renderPendulumWave(const Frame &f, Rgb *out);
void renderOceanShore(const Frame &f, Rgb *out);
void renderCellDivision(const Frame &f, Rgb *out);

// Noise speed in 1/100 rows per second: 0.01..50 rows/s, default 5.
#define NOISE_SPEED {"speed (rows/s)", 1, 5000, DEFAULT_NOISE_SPEED, 2, PARAM_LOG | PARAM_NOISE_SPEED}

// Settings: {name, min, max, default, decimals, flags}. Decimals only change the display.
const Mode MODES[] = {
    {"cloud", renderCloud, {NOISE_SPEED, {"color spread (deg)", 5, 180, 47, 0}}},
    {"bicolor", renderBicolor, {NOISE_SPEED, {"dark gaps", 0, 2000, 100, 0}}},
    {"saturation", renderSaturation, {NOISE_SPEED, {"color (%)", 25, 400, 100, 0}}},
    {"fireworks", renderFireworks,
     {{"launch gap (s)", 3, 80, 22, 1}, {"sparks", 3, 30, 12, 0},
      {"spark speed (LED/s)", 10, 80, 38, 0}, {"spark drag", 5, 60, 22, 1}}},
    {"fireplace", renderFireplace, {{"cooling", 10, 150, 55, 2}, {"sparking", 5, 100, 50, 2}}},
    {"raindrops", renderRaindrops,
     {{"drops per second", 2, 80, 16, 1}, {"ring speed (LED/s)", 3, 40, 14, 0}, {"ring life (s)", 5, 60, 30, 1}}},
    {"fireflies", renderFireflies,
     {{"coupling", 0, 40, 12, 2}, {"reach (LEDs)", 3, 100, 30, 0}, {"round (s)", 20, 300, 90, 0}}},
    {"thunderstorm", renderThunderstorm,
     {{"strike gap (s)", 5, 200, 55, 1}, {"afterglow (s)", 3, 50, 12, 2},
      {"cloud speed (rows/s)", 1, 5000, DEFAULT_NOISE_SPEED, 2, PARAM_LOG | PARAM_NOISE_SPEED}}},
    {"meteors", renderMeteors, {{"meteors per second", 1, 60, 10, 1}, {"max speed (LED/s)", 10, 150, 70, 0}}},
    {"lava lamp", renderLavaLamp, {{"speed", 1, 50, 10, 1}}},
    {"pendulum wave", renderPendulumWave, {{"cycle (s)", 20, 300, 90, 0}, {"first swings", 1, 60, 15, 0}}},
    {"ocean shore", renderOceanShore, {{"set gap (s)", 3, 40, 12, 0}, {"wave speed (LED/s)", 3, 40, 12, 0}}},
    {"cell division", renderCellDivision, {{"steps per second", 30, 1500, 300, 0}}},
};

const uint8_t MODE_COUNT = sizeof(MODES) / sizeof(MODES[0]);
#undef NOISE_SPEED
static_assert(sizeof(MODES) / sizeof(MODES[0]) <= MAX_MODES, "Settings::modesMask has 16 bits: max 16 modes");
