#include "settings.h"
#include "modes.h"

static long clampLong(long value, long lo, long hi)
{
    if (value < lo)
        return lo;
    if (value > hi)
        return hi;
    return value;
}

Settings::Settings()
    : modesMask((1UL << MODE_COUNT) - 1)
{
    for (uint8_t m = 0; m < MAX_MODES; m++)
        for (uint8_t i = 0; i < MAX_PARAMS; i++)
            params[m][i] = m < MODE_COUNT ? MODES[m]->params[i].standard : 0;
}

void Settings::setColorPeriod(long seconds)
{
    colorPeriodSec = (uint16_t)clampLong(seconds, 1, COLOR_PERIOD_MAX);
}

void Settings::setModePeriod(long seconds)
{
    modePeriodSec = (uint16_t)clampLong(seconds, 1, MODE_PERIOD_MAX);
}

void Settings::setModesMask(long mask)
{
    const long allModes = (1L << MODE_COUNT) - 1;
    mask = mask > 0 ? (mask & allModes) : 0;
    modesMask = mask ? (uint32_t)mask : 0x01;
}

void Settings::setVariation(long percent)
{
    variation = (uint8_t)clampLong(percent, 0, 100);
}

void Settings::setParam(uint8_t mode, uint8_t index, long value)
{
    if (mode >= MODE_COUNT || index >= MAX_PARAMS)
        return;
    const Param &p = MODES[mode]->params[index];
    if (p.name == nullptr)
        return;
    params[mode][index] = (int16_t)clampLong(value, p.min, p.max);
}
