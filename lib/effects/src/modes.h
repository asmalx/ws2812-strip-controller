#pragma once
#include <stdint.h>
#include "color.h"
#include "noise.h"

constexpr uint8_t MAX_MODES = 24; // Settings::modesMask has 32 bits; the web page uses up to 24
constexpr uint8_t MAX_PARAMS = 6; // settings of one mode

// A setting of one mode, shown as a slider on the web page.
// The value is an integer; 'decimals' only changes how it is shown
// (decimals = 1: value 25 shows as 2.5).
//
// randomMin..randomMax is the "good" part of min..max: every value in it looks
// good (the strip is not dark, not washed out, not too fast...). The random
// variation (Settings::variation) picks values in it when the cycle starts a mode.
// 0, 0 means min..max.
struct Param
{
    const char *name; // nullptr = no more settings
    int16_t min;
    int16_t max;
    int16_t standard; // default value
    uint8_t decimals;
    uint8_t flags;    // PARAM_LOG, PARAM_NOISE_SPEED
    int16_t randomMin;
    int16_t randomMax;
};

// Param::flags
constexpr uint8_t PARAM_LOG = 1;         // wide range: the slider is logarithmic
constexpr uint8_t PARAM_NOISE_SPEED = 2; // speed of the noise (Frame::coarse, fine), in 1/100 rows/s

// Noise speed of a mode without a PARAM_NOISE_SPEED setting: 5 rows/s.
constexpr int16_t DEFAULT_NOISE_SPEED = 500;

// Everything a mode gets to draw one frame.
struct Frame
{
    uint8_t ledCount;
    const uint16_t *coarse; // big, slow noise shapes, 0..4095 per LED
    const uint16_t *fine;   // small noise details, 0..4095 per LED
    uint16_t hue;           // theme hue, 0..1535; it moves slowly to new colours
    uint32_t timeMs;        // time of the last Animation::update()
    uint16_t dtMs;          // time since the previous frame of this mode (0..100)
    bool start;             // first frame since the mode started: reset the state
    const int16_t *params;  // values of the mode settings, in the order of Mode::params
    Lfsr32 *rng;            // random source for effects
};

// A mode writes frame.ledCount colours to 'out'. 'out' is black at the start.
// Each mode file in modes/ defines one Mode, for example:
//   extern const Mode FIREWORKS = {"fireworks", renderFireworks, {{"sparks", 3, 30, 12, 0, 0, 6, 24}}};
struct Mode
{
    const char *name; // short name, shown on the web page and in the emulator
    void (*render)(const Frame &frame, Rgb *out);
    Param params[MAX_PARAMS];
};

// All modes, in the order of the web page. To add a mode, see modes.cpp.
extern const Mode *const MODES[];
extern const uint8_t MODE_COUNT;
