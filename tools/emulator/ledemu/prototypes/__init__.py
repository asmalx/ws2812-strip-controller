"""Prototype effects. Each module registers itself with @prototype.

To add one: copy sparkle.py (an Effect class for effects with a state; a
function is enough for simple effects), change the name, and import it here.
When an effect is good, port it to C++ in lib/effects/src/modes/ and remove
the prototype.
"""

from . import (aurora, automaton, bouncing_balls, candles, day_and_night, drip, heartbeat,
               popcorn, sand_pile, sparkle, twinkle_lights)

__all__ = ["aurora", "automaton", "bouncing_balls", "candles", "day_and_night", "drip",
           "heartbeat", "popcorn", "sand_pile", "sparkle", "twinkle_lights"]
