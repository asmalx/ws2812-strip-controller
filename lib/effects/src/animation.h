#pragma once
#include <stdint.h>
#include "color.h"
#include "modes.h"
#include "noise.h"
#include "settings.h"

// Noise speed of a mode (1/100 rows/s): its PARAM_NOISE_SPEED setting, or the default.
int16_t noiseSpeed(uint8_t mode, const int16_t *params);

// Next mode (index in MODES) after 'current' that is enabled in 'mask'. Returns 'current'
// if it is the only enabled mode, and 0 if the mask is empty.
uint8_t nextEnabledMode(uint8_t current, uint32_t mask);

// A setting value moved from 'value' to a random value in p.randomMin..randomMax:
// 'variation' 0 = no change, 100 = fully random.
int16_t varyParam(const Param &p, int16_t value, uint8_t variation, Lfsr32 &rng);

// Smoothstep (3p^2 - 2p^3) in Q16 fixed point: 0..65536 -> 0..65536.
uint32_t easeInOutQ16(uint32_t p);

// Random hue in 0..1535.
uint16_t randomHue(Lfsr32 &rng);

/*
The whole effect engine. The firmware and the emulator both use it:
  update() - call often: moves the noise and the theme hue, switches modes.
             Everything depends on the time only, not on how often you call it.
  render() - call once per frame: lets the current mode (see modes.cpp)
             fill the colours.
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

    // Start mode m now (the "show" button). The normal mode cycle continues from it.
    void show(uint8_t m);
    // Start the next checked mode now, as the cycle does: with random variation
    // of its settings (the board button). The mode time starts again.
    void next();

    uint8_t mode() const { return mode_; } // index in MODES
    // Settings that the current mode uses now: the user settings, or random
    // values near them after the cycle started the mode (Settings::variation).
    const int16_t *params() const { return params_; }
    uint16_t hue() const { return hue_; }
    uint8_t ledCount() const { return ledCount_; }

    // Noise rows of the last render(), 0..4095 each. For the emulator.
    const uint16_t *coarseRow() const { return coarseRow_; }
    const uint16_t *fineRow() const { return fineRow_; }

private:
    void moveNoise(uint32_t elapsedMs, uint16_t speed);
    void updateHue(uint32_t nowMs, uint32_t periodMs);
    void updateMode(uint32_t nowMs, uint32_t periodMs, uint32_t mask);
    void startMode(uint8_t m, bool vary);
    void loadParams(const Settings &settings);

    uint8_t ledCount_;
    Lfsr32 noiseRng_; // must come before the noise generators that use it
    Lfsr32 hueRng_;   // separate, so the noise depends on the time only
    PerlinNoise coarse_;
    PerlinNoise fine_;
    uint16_t coarseRow_[MAX_LEDS] = {};
    uint16_t fineRow_[MAX_LEDS] = {};

    // Theme hue: moves from hueFrom_ to hueTarget_ in one colour period.
    uint16_t hue_;
    uint16_t hueFrom_;
    uint16_t hueTarget_;
    uint32_t hueStartMs_;

    Lfsr32 modeRng_; // random source for the effects (Frame::rng)
    uint8_t mode_ = 0;
    bool modeStarted_ = true; // the next render() is the first one of this mode
    int16_t params_[MAX_PARAMS] = {};     // settings of the current mode, as used now
    int16_t userParams_[MAX_PARAMS] = {}; // user settings of the current mode at the last update
    bool loadParams_ = true;              // the mode changed: load its settings at the next update
    bool varyParams_ = false;             // ... with random variation (the cycle started the mode)
    Lfsr32 variationRng_;
    uint32_t lastRenderMs_;
    uint32_t modeStartMs_;
    uint32_t nowMs_;
    uint32_t moveRemainder_ = 0;
    uint32_t modesMask_ = 1; // Settings::modesMask of the last update() // part of a noise step not done yet, see moveNoise()
};
