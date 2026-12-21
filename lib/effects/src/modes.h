#pragma once
#include <stdint.h>
#include "color.h"

// Everything a mode gets to draw one frame.
struct Frame
{
    uint8_t ledCount;
    const uint16_t *coarse; // big, slow noise shapes, 0..4095 per LED
    const uint16_t *fine;   // small noise details, 0..4095 per LED
    uint16_t hue;           // theme hue, 0..1535; it moves slowly to new colours
    uint32_t timeMs;        // time of the last Animation::update()
};

// A mode writes frame.ledCount colours to 'out'.
struct Mode
{
    const char *name; // short name, shown on the web page and in the emulator
    void (*render)(const Frame &frame, Rgb *out);
};

// All modes, in the order of the web page. To add a mode, edit modes.cpp only.
extern const Mode MODES[];
extern const uint8_t MODE_COUNT;
