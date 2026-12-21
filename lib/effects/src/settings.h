#pragma once
#include <stdint.h>

// User settings. The set*() methods clamp every value into its valid range.
struct Settings
{
    static constexpr uint8_t FRAME_RATE_MIN = 5;
    static constexpr uint8_t FRAME_RATE_MAX = 255;
    static constexpr uint16_t COLOR_PERIOD_MAX = 1800;
    static constexpr uint16_t MODE_PERIOD_MAX = 3600;
    static constexpr uint8_t ALL_MODES = 0x07;

    uint8_t frameRateHz = FRAME_RATE_MIN; // animation speed: noise rows per second
    uint16_t colorPeriodSec = 6;          // time for the theme hue to reach a new colour
    uint16_t modePeriodSec = 10;          // time each mode stays on
    uint8_t modesMask = 0x01;             // bit N set = mode N is enabled; never 0

    void setFrameRate(long hz);
    void setColorPeriod(long seconds);
    void setModePeriod(long seconds);
    void setModesMask(long mask); // 0 (no modes) becomes mode 0 only
};
