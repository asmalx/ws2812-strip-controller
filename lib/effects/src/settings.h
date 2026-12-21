#pragma once
#include <stdint.h>
#include "modes.h"

// User settings. The set*() methods clamp every value into its valid range.
struct Settings
{
    static constexpr uint16_t SPEED_MIN = 1;    // 0.01 rows per second
    static constexpr uint16_t SPEED_MAX = 5000; // 50 rows per second
    static constexpr uint16_t COLOR_PERIOD_MAX = 1800;
    static constexpr uint16_t MODE_PERIOD_MAX = 3600;

    uint16_t speed = 500;                 // noise movement, in 1/100 rows per second
    uint16_t colorPeriodSec = 6;          // time for the theme hue to reach a new colour
    uint16_t modePeriodSec = 10;          // time each mode stays on
    uint16_t modesMask = 0x01;            // bit N set = mode N is enabled; never 0
    int16_t params[MAX_MODES][MAX_PARAMS]; // mode settings, see Mode::params

    Settings(); // mode settings get their default values

    void setSpeed(long speed);
    void setColorPeriod(long seconds);
    void setModePeriod(long seconds);
    void setModesMask(long mask); // unknown modes are removed; no modes becomes mode 0 only
    void setParam(uint8_t mode, uint8_t index, long value); // unknown mode or setting: no change
};
