// Bicolor: the main colour and its opposite colour. The sign of the noise selects
// the colour; the brightness grows with the distance from 0, so sign changes
// become dark gaps. Settings: 0 speed, 1 dark gaps (wider when higher).
#include "kit.h"

namespace
{
void renderBicolor(const Frame &f, Rgb *out)
{
    const uint16_t complement = wrapHue((int32_t)f.hue + HUE_STEPS / 2);
    const uint16_t gap = (uint16_t)f.params[1];
    for (uint8_t i = 0; i < f.ledCount; i++)
    {
        const int16_t s = (int16_t)((int32_t)f.coarse[i] + f.fine[i] - 4095);
        const uint16_t distance = (uint16_t)(s < 0 ? -s : s); // 0..4095
        const uint8_t val = distance > gap ? (uint8_t)(distance >> 4) : 1;
        out[i] = hsvToRgb(s < 0 ? f.hue : complement, 255, val);
    }
}
} // namespace

// {name, min, max, default, decimals, flags, random min, random max}
extern const Mode BICOLOR = {"bicolor", renderBicolor,
    {{"speed (rows/s)", 1, 5000, DEFAULT_NOISE_SPEED, 2, PARAM_LOG | PARAM_NOISE_SPEED, 30, 1500},
     {"dark gaps", 0, 2000, 100, 0, 0, 0, 600}}};
