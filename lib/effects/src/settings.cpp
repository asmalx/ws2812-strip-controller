#include "settings.h"

static long clampLong(long value, long lo, long hi)
{
    if (value < lo)
        return lo;
    if (value > hi)
        return hi;
    return value;
}

void Settings::setFrameRate(long hz)
{
    frameRateHz = (uint8_t)clampLong(hz, FRAME_RATE_MIN, FRAME_RATE_MAX);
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
    mask = clampLong(mask, 0, ALL_MODES);
    modesMask = mask ? (uint8_t)mask : 0x01;
}
