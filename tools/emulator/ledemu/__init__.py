"""Desktop emulator for the WS2812 strip effects.

It runs the firmware's own C++ effect engine (lib/effects) through ctypes,
so what you see is what the strip shows.
"""

from .engine import Engine, Settings, mode_names
from .modes import PROTOTYPES, Frame
from . import prototypes  # registers the prototype modes

__all__ = ["Engine", "Settings", "mode_names", "PROTOTYPES", "Frame"]
