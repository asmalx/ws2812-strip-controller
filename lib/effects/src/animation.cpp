#include "animation.h"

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
      modeStartMs_(nowMs),
      nowMs_(nowMs)
{
    hue_ = randomHue(rng_);
    hueFrom_ = hue_;
    hueTarget_ = randomHue(rng_);
    hueStartMs_ = nowMs;
}

void Animation::update(uint32_t nowMs, const Settings &settings)
{
    nowMs_ = nowMs;
    updateHue(nowMs, (uint32_t)settings.colorPeriodSec * 1000UL);
    updateMode(nowMs, (uint32_t)settings.modePeriodSec * 1000UL, settings.modesMask);
}

void Animation::render(Rgb *out)
{
    coarse_.nextRow(coarseRow_);
    fine_.nextRow(fineRow_);

    const Frame frame{ledCount_, coarseRow_, fineRow_, hue_, nowMs_};
    MODES[mode_].render(frame, out);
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
