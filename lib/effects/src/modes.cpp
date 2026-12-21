/*
The mode table. To add a mode:
  1. write a file in modes/ with a render function and its Mode (name, settings);
     see modes/fireworks.cpp for an effect with a state;
  2. add its Mode to MODES below.
The web page, the emulator and the settings find the new mode themselves.
*/
#include "modes.h"

extern const Mode CLOUDS, BICOLOR, FIREWORKS, FIRE, RAINDROPS, TWINKLE, THUNDERSTORM, METEORS,
    LAVA_LAMP, PENDULUM_WAVE, OCEAN_SHORE, CELL_DIVISION, BOUNCING, AURORA, HEARTBEAT, DRIP,
    SAND_PILE, AUTOMATON, DAY_AND_NIGHT;

// The order of the web page. A new mode goes at the end, so that the bits of
// Settings::modesMask keep their meaning.
const Mode *const MODES[] = {
    &CLOUDS, &BICOLOR, &FIREWORKS, &FIRE, &RAINDROPS, &TWINKLE, &THUNDERSTORM, &METEORS,
    &LAVA_LAMP, &PENDULUM_WAVE, &OCEAN_SHORE, &CELL_DIVISION, &BOUNCING, &AURORA, &HEARTBEAT,
    &DRIP, &SAND_PILE, &AUTOMATON, &DAY_AND_NIGHT,
};

const uint8_t MODE_COUNT = sizeof(MODES) / sizeof(MODES[0]);
static_assert(sizeof(MODES) / sizeof(MODES[0]) <= MAX_MODES, "too many modes: see MAX_MODES");
