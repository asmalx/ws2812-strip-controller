#pragma once
#include <stdint.h>
#include "modes.h"

// User settings. The set*() methods clamp every value into its valid range.
struct Settings
{
    static constexpr uint16_t COLOR_PERIOD_MAX = 1800;
    static constexpr uint16_t MODE_PERIOD_MAX = 7200;

    uint16_t colorPeriodSec = 300;        // time for the theme hue to reach a new colour
    uint16_t modePeriodSec = 6000;        // time each mode stays on
    uint32_t modesMask;                   // bit N set = mode N is enabled; never 0. Default: all
    uint8_t variation = 0;                // %: random mode settings when the cycle starts a mode
    int16_t params[MAX_MODES][MAX_PARAMS]; // mode settings, see Mode::params

    Settings(); // all modes enabled; mode settings get their default values

    void setColorPeriod(long seconds);
    void setModePeriod(long seconds);
    void setVariation(long percent);
    void setModesMask(long mask); // unknown modes are removed; no modes becomes mode 0 only
    void setParam(uint8_t mode, uint8_t index, long value); // unknown mode or setting: no change
};
