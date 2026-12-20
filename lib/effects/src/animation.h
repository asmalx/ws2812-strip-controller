#pragma once
#include <stdint.h>
#include "color.h"
#include "noise.h"
#include "settings.h"

enum Mode : uint8_t
{
    MODE_CLOUD = 0,      // colours wander around the theme hue
    MODE_BICOLOR = 1,    // theme hue and its complement, split by dark gaps
    MODE_SATURATION = 2, // theme hue only, clouds of different saturation
    MODE_COUNT = 3,
};

// Next mode after 'current' that is enabled in 'mask'. Returns 'current'
// if it is the only enabled mode, and 0 if the mask is empty.
uint8_t nextEnabledMode(uint8_t current, uint8_t mask);

// Smoothstep (3p^2 - 2p^3) in Q16 fixed point: 0..65536 -> 0..65536.
uint32_t easeInOutQ16(uint32_t p);

// Random hue in 0..1535.
uint16_t randomHue(Lfsr32 &rng);

/*
The whole effect engine. The firmware and the emulator both use it:
  update() - call often: moves the theme hue and switches modes (time based);
  render() - call once per frame: moves the noise one row and fills the colours.
*/
class Animation
{
public:
    static constexpr uint8_t MAX_LEDS = 255;
    static constexpr uint8_t COARSE_CELL = 42; // big, slow shapes (in LEDs)
    static constexpr uint8_t FINE_CELL = 11;   // small details (in LEDs)

    Animation(uint8_t ledCount, uint32_t seed, uint32_t nowMs);

    void update(uint32_t nowMs, const Settings &settings);
    void render(Rgb *out);

    uint8_t mode() const { return mode_; }
    uint16_t hue() const { return hue_; }
    uint8_t ledCount() const { return ledCount_; }

    // Noise rows of the last render(), 0..4095 each. For prototyping new modes.
    const uint16_t *coarseRow() const { return coarseRow_; }
    const uint16_t *fineRow() const { return fineRow_; }

private:
    void updateHue(uint32_t nowMs, uint32_t periodMs);
    void updateMode(uint32_t nowMs, uint32_t periodMs, uint8_t mask);

    uint8_t ledCount_;
    Lfsr32 rng_; // must come before the noise generators that use it
    PerlinNoise coarse_;
    PerlinNoise fine_;
    uint16_t coarseRow_[MAX_LEDS] = {};
    uint16_t fineRow_[MAX_LEDS] = {};

    // Theme hue: moves from hueFrom_ to hueTarget_ in one colour period.
    uint16_t hue_;
    uint16_t hueFrom_;
    uint16_t hueTarget_;
    uint32_t hueStartMs_;

    uint8_t mode_ = MODE_CLOUD;
    uint32_t modeStartMs_;
};
