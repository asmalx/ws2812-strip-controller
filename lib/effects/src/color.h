#pragma once
#include <stdint.h>

// Hue uses 6 sectors of 256 steps: 0..1535 is one full turn of the colour wheel.
constexpr uint16_t HUE_STEPS = 1536;

struct Rgb
{
    uint8_t r;
    uint8_t g;
    uint8_t b;
};

// Integer HSV to RGB. hue: 0..1535, sat and val: 0..255.
Rgb hsvToRgb(uint16_t hue, uint8_t sat, uint8_t val);

// Bring any hue value into 0..1535.
uint16_t wrapHue(int32_t hue);

// Shortest signed distance from 'from' to 'to' on the hue wheel (-768..768).
int16_t hueDelta(uint16_t from, uint16_t to);
