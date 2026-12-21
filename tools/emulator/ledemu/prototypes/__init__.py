"""Prototype effects. Each module registers itself with @prototype.

To add one: copy a module (a function for simple effects, an Effect class
for effects with a state), change the name, and import it here.
"""

from . import (cell_division, fireflies, fireplace, fireworks, lava_lamp, meteors, ocean_shore, sparkle,
               pendulum_wave, raindrops, thunderstorm)

__all__ = ["cell_division", "fireflies", "fireplace", "fireworks", "lava_lamp", "meteors",
           "ocean_shore", "pendulum_wave", "raindrops", "thunderstorm"]
