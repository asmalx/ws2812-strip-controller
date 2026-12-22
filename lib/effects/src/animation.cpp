#include "animation.h"
#include <string.h> // memset

uint8_t nextEnabledMode(uint8_t current, uint32_t mask)
{
    for (uint8_t i = 1; i <= MODE_COUNT; i++)
    {
        const uint8_t m = (uint8_t)((current + i) % MODE_COUNT);
        if (mask & (1UL << m))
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
      noiseRng_(seed),
      hueRng_(~seed),
      coarse_(noiseRng_, ledCount, COARSE_CELL),
      fine_(noiseRng_, ledCount, FINE_CELL),
      modeRng_(seed ^ 0xA5A5A5A5u),
      variationRng_(seed ^ 0x5A5A5A5Au),
      lastRenderMs_(nowMs),
      modeStartMs_(nowMs),
      nowMs_(nowMs)
{
    hue_ = randomHue(hueRng_);
    hueFrom_ = hue_;
    hueTarget_ = randomHue(hueRng_);
    hueStartMs_ = nowMs;
    for (uint8_t i = 0; i < MAX_PARAMS; i++) // until the first update()
        params_[i] = MODES[mode_]->params[i].standard;
}

void Animation::update(uint32_t nowMs, const Settings &settings)
{
    const uint32_t elapsedMs = nowMs - nowMs_;
    nowMs_ = nowMs;
    updateHue(nowMs, (uint32_t)settings.colorPeriodSec * 1000UL);
    modesMask_ = settings.modesMask;
    updateMode(nowMs, (uint32_t)settings.modePeriodSec * 1000UL, settings.modesMask);
    loadParams(settings);
    moveNoise(elapsedMs, noiseSpeed(mode_, params_));
}

int16_t varyParam(const Param &p, int16_t value, uint8_t variation, Lfsr32 &rng)
{
    if (p.name == nullptr || variation == 0)
        return value;
    const bool whole = p.randomMin == 0 && p.randomMax == 0;
    const int32_t lo = whole ? p.min : p.randomMin;
    const int32_t hi = whole ? p.max : p.randomMax;
    const uint32_t r16 = ((uint32_t)rng.nextByte() << 8) | rng.nextByte();
    const int32_t target = lo + (int32_t)((r16 * (uint32_t)(hi - lo + 1)) >> 16); // lo..hi
    return (int16_t)(value + (target - value) * variation / 100);
}

void Animation::loadParams(const Settings &settings)
{
    const int16_t *user = settings.params[mode_];
    for (uint8_t i = 0; i < MAX_PARAMS; i++)
    {
        if (loadParams_)
            params_[i] = varyParams_ ? varyParam(MODES[mode_]->params[i], user[i], settings.variation, variationRng_)
                                     : user[i];
        else if (user[i] != userParams_[i])
            params_[i] = user[i]; // the user moved this slider: use the new value
        userParams_[i] = user[i];
    }
    loadParams_ = false;
}

void Animation::render(Rgb *out)
{
    coarse_.row(coarseRow_);
    fine_.row(fineRow_);

    uint32_t dtMs = modeStarted_ ? 0 : nowMs_ - lastRenderMs_;
    if (dtMs > 100) // after a stop, continue; do not jump
        dtMs = 100;
    lastRenderMs_ = nowMs_;

    const Frame frame{ledCount_, coarseRow_, fineRow_, hue_, nowMs_,
                      (uint16_t)dtMs, modeStarted_, params_, &modeRng_};
    modeStarted_ = false;
    memset(out, 0, sizeof(Rgb) * ledCount_);
    MODES[mode_]->render(frame, out);
}

void Animation::show(uint8_t m)
{
    if (m < MODE_COUNT)
        startMode(m, false); // the user selected it: use the user settings
}

void Animation::next()
{
    startMode(nextEnabledMode(mode_, modesMask_), true);
}

void Animation::startMode(uint8_t m, bool vary)
{
    if (m != mode_)
        modeStarted_ = true;
    mode_ = m;
    modeStartMs_ = nowMs_;
    loadParams_ = true;
    varyParams_ = vary;
}

int16_t noiseSpeed(uint8_t mode, const int16_t *params)
{
    for (uint8_t i = 0; i < MAX_PARAMS; i++)
        if (MODES[mode]->params[i].flags & PARAM_NOISE_SPEED)
            return params[i];
    return DEFAULT_NOISE_SPEED;
}

void Animation::moveNoise(uint32_t elapsedMs, uint16_t speed)
{
    if (elapsedMs > 1000) // after a long stop, continue; do not jump
        elapsedMs = 1000;

    // speed is in 1/100 rows per second; the noise moves in 1/256 rows.
    // So one step is 100 000 units of 'moveRemainder_' (max 5000*1000*256 + 99 999 < 2^32).
    constexpr uint32_t UNITS_PER_STEP = 100UL * 1000UL;
    moveRemainder_ += (uint32_t)speed * elapsedMs * 256UL;
    const uint32_t steps = moveRemainder_ / UNITS_PER_STEP;
    moveRemainder_ %= UNITS_PER_STEP;

    coarse_.advance(steps);
    fine_.advance(steps);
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
        hueTarget_ = randomHue(hueRng_);
        hueStartMs_ = nowMs;
        return;
    }

    const uint32_t progress = (uint32_t)(((uint64_t)elapsed << 16) / periodMs);
    const int64_t offset = ((int64_t)hueDelta(hueFrom_, hueTarget_) * easeInOutQ16(progress)) >> 16;
    hue_ = wrapHue((int32_t)hueFrom_ + (int32_t)offset);
}

void Animation::updateMode(uint32_t nowMs, uint32_t periodMs, uint32_t mask)
{
    if (periodMs < 1000UL)
        periodMs = 1000UL;

    // Leave a mode at once when it is disabled; otherwise after one period.
    const bool disabled = (mask & (1UL << mode_)) == 0;
    if (disabled || nowMs - modeStartMs_ >= periodMs)
        startMode(nextEnabledMode(mode_, mask), true);
}
