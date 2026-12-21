#include "animation.h"

namespace
{
constexpr uint8_t SATURATION = 255;
constexpr uint8_t BRIGHTNESS = 230;
constexpr int32_t NOISE_CENTER = 4095; // middle of the sum of two 0..4095 rows

// Sum of the two rows, centred on 0: about -4095..4095.
inline int16_t centeredSum(uint16_t coarse, uint16_t fine)
{
    return (int16_t)((int32_t)coarse + fine - NOISE_CENTER);
}

// Cloud: hue = theme hue + offset. The offset is s * 50 / 1024, so about
// -200..200 hue steps (about +-47 degrees).
void renderCloud(const uint16_t *coarse, const uint16_t *fine, uint8_t n, uint16_t hue, Rgb *out)
{
    for (uint8_t i = 0; i < n; i++)
    {
        const int32_t offset = ((int32_t)centeredSum(coarse[i], fine[i]) * 50) >> 10;
        out[i] = hsvToRgb(wrapHue((int32_t)hue + offset), SATURATION, BRIGHTNESS);
    }
}

// Bicolour: the sign of the noise selects the theme hue or its complement.
// Brightness grows with the distance from 0, so sign changes become dark gaps.
void renderBicolor(const uint16_t *coarse, const uint16_t *fine, uint8_t n, uint16_t hue, Rgb *out)
{
    const uint16_t complement = wrapHue((int32_t)hue + HUE_STEPS / 2);
    for (uint8_t i = 0; i < n; i++)
    {
        const int16_t s = centeredSum(coarse[i], fine[i]);
        const uint16_t distance = (uint16_t)(s < 0 ? -s : s); // 0..4095
        const uint8_t val = distance > 100 ? (uint8_t)(distance >> 4) : 1;
        out[i] = hsvToRgb(s < 0 ? hue : complement, SATURATION, val);
    }
}

// Saturation: one hue; the noise sets the saturation (sum / 16, max 255).
void renderSaturation(const uint16_t *coarse, const uint16_t *fine, uint8_t n, uint16_t hue, Rgb *out)
{
    for (uint8_t i = 0; i < n; i++)
    {
        const uint16_t sat = (uint16_t)(coarse[i] + fine[i]) >> 4;
        out[i] = hsvToRgb(hue, (uint8_t)(sat > 255 ? 255 : sat), BRIGHTNESS);
    }
}
} // namespace

uint8_t nextEnabledMode(uint8_t current, uint8_t mask)
{
    for (uint8_t i = 1; i <= MODE_COUNT; i++)
    {
        const uint8_t m = (uint8_t)((current + i) % MODE_COUNT);
        if (mask & (1u << m))
            return m;
    }
    return 0;
}

uint32_t easeInOutQ16(uint32_t p)
{
    const uint64_t p2 = ((uint64_t)p * p) >> 16;
    const uint64_t p3 = (p2 * p) >> 16;
    return (uint32_t)(3 * p2 - 2 * p3);
}

uint16_t randomHue(Lfsr32 &rng)
{
    const uint32_t hi = rng.nextByte();
    const uint32_t lo = rng.nextByte();
    return (uint16_t)(((hi << 8) | lo) * (HUE_STEPS - 1) / 65535UL);
}

Animation::Animation(uint8_t ledCount, uint32_t seed, uint32_t nowMs)
    : ledCount_(ledCount),
      rng_(seed),
      coarse_(rng_, ledCount, COARSE_CELL),
      fine_(rng_, ledCount, FINE_CELL),
      modeStartMs_(nowMs)
{
    hue_ = randomHue(rng_);
    hueFrom_ = hue_;
    hueTarget_ = randomHue(rng_);
    hueStartMs_ = nowMs;
}

void Animation::update(uint32_t nowMs, const Settings &settings)
{
    updateHue(nowMs, (uint32_t)settings.colorPeriodSec * 1000UL);
    updateMode(nowMs, (uint32_t)settings.modePeriodSec * 1000UL, settings.modesMask);
}

void Animation::render(Rgb *out)
{
    coarse_.nextRow(coarseRow_);
    fine_.nextRow(fineRow_);

    switch (mode_)
    {
    default:
    case MODE_CLOUD:
        renderCloud(coarseRow_, fineRow_, ledCount_, hue_, out);
        break;
    case MODE_BICOLOR:
        renderBicolor(coarseRow_, fineRow_, ledCount_, hue_, out);
        break;
    case MODE_SATURATION:
        renderSaturation(coarseRow_, fineRow_, ledCount_, hue_, out);
        break;
    }
}

void Animation::updateHue(uint32_t nowMs, uint32_t periodMs)
{
    if (periodMs < 1000UL)
        periodMs = 1000UL;

    const uint32_t elapsed = nowMs - hueStartMs_;
    if (elapsed >= periodMs)
    {
        // Target reached: start the next transition from here.
        hue_ = hueTarget_;
        hueFrom_ = hue_;
        hueTarget_ = randomHue(rng_);
        hueStartMs_ = nowMs;
        return;
    }

    const uint32_t progress = (uint32_t)(((uint64_t)elapsed << 16) / periodMs);
    const int64_t offset = ((int64_t)hueDelta(hueFrom_, hueTarget_) * easeInOutQ16(progress)) >> 16;
    hue_ = wrapHue((int32_t)hueFrom_ + (int32_t)offset);
}

void Animation::updateMode(uint32_t nowMs, uint32_t periodMs, uint8_t mask)
{
    if (periodMs < 1000UL)
        periodMs = 1000UL;

    // Leave a mode at once when it is disabled; otherwise after one period.
    const bool disabled = (mask & (1u << mode_)) == 0;
    if (disabled || nowMs - modeStartMs_ >= periodMs)
    {
        mode_ = nextEnabledMode(mode_, mask);
        modeStartMs_ = nowMs;
    }
}
