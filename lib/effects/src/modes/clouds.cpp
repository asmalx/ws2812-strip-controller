// Clouds: colours near the main colour move along the strip with the noise.
// Settings: 0 speed, 1 color spread (+-degrees around the main colour),
//           2 pale areas (%: 0 = full colour, 100 = the noise makes pale, almost white areas).
#include "kit.h"

namespace
{
constexpr uint8_t BRIGHTNESS = 230;

void renderClouds(const Frame &f, Rgb *out)
{
    const int32_t spread = (int32_t)f.params[1] * HUE_STEPS / 360; // degrees -> hue steps
    const uint32_t pale = (uint32_t)f.params[2] * 65536 / 100;     // 100 % = 65536
    for (uint8_t i = 0; i < f.ledCount; i++)
    {
        const int32_t sum = (int32_t)f.coarse[i] + f.fine[i]; // 0..8190
        const int32_t offset = ((sum - 4095) * spread) >> 12;
        const uint32_t noiseSat = sum >> 4 > 255 ? 255 : sum >> 4;
        const uint8_t sat = (uint8_t)(255 - (((255 - noiseSat) * pale) >> 16));
        out[i] = hsvToRgb(wrapHue((int32_t)f.hue + offset), sat, BRIGHTNESS);
    }
}
} // namespace

// {name, min, max, default, decimals, flags, random min, random max}
extern const Mode CLOUDS = {"clouds", renderClouds,
    {{"speed (rows/s)", 1, 5000, DEFAULT_NOISE_SPEED, 2, PARAM_LOG | PARAM_NOISE_SPEED, 30, 1500},
     {"color spread (deg)", 0, 180, 47, 0, 0, 5, 90},
     {"pale areas (%)", 0, 100, 0, 0, 0, 0, 80}}};
