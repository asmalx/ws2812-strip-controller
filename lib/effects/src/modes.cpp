/*
The effects (modes). To add a mode:
  1. write a render function like the ones below;
  2. add it to MODES at the end of this file.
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

// Colours wander around the theme hue: up to about +-200 hue steps (+-47 degrees).
void renderCloud(const Frame &f, Rgb *out)
{
    for (uint8_t i = 0; i < f.ledCount; i++)
    {
        const int32_t offset = ((int32_t)centeredNoise(f, i) * 50) >> 10;
        out[i] = hsvToRgb(wrapHue((int32_t)f.hue + offset), SATURATION, BRIGHTNESS);
    }
}

// The theme hue and its complement. The sign of the noise selects the colour;
// the brightness grows with the distance from 0, so sign changes become dark gaps.
void renderBicolor(const Frame &f, Rgb *out)
{
    const uint16_t complement = wrapHue((int32_t)f.hue + HUE_STEPS / 2);
    for (uint8_t i = 0; i < f.ledCount; i++)
    {
        const int16_t s = centeredNoise(f, i);
        const uint16_t distance = (uint16_t)(s < 0 ? -s : s); // 0..4095
        const uint8_t val = distance > 100 ? (uint8_t)(distance >> 4) : 1;
        out[i] = hsvToRgb(s < 0 ? f.hue : complement, SATURATION, val);
    }
}

// The theme hue only; the noise sets the saturation (noise sum / 16, max 255).
void renderSaturation(const Frame &f, Rgb *out)
{
    for (uint8_t i = 0; i < f.ledCount; i++)
    {
        const uint16_t sat = (uint16_t)(f.coarse[i] + f.fine[i]) >> 4;
        out[i] = hsvToRgb(f.hue, (uint8_t)(sat > 255 ? 255 : sat), BRIGHTNESS);
    }
}
} // namespace

const Mode MODES[] = {
    {"cloud", renderCloud},
    {"bicolor", renderBicolor},
    {"saturation", renderSaturation},
};

const uint8_t MODE_COUNT = sizeof(MODES) / sizeof(MODES[0]);
static_assert(sizeof(MODES) / sizeof(MODES[0]) <= 8, "Settings::modesMask has 8 bits: max 8 modes");
