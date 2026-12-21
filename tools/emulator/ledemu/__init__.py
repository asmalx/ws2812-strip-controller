"""Desktop emulator for the WS2812 strip effects.

It runs the firmware's own C++ effect engine (lib/effects) through ctypes,
so what you see is what the strip shows.
"""

from .engine import Engine, Settings, MODE_NAMES
from .modes import PROTOTYPES, Frame

__all__ = ["Engine", "Settings", "MODE_NAMES", "PROTOTYPES", "Frame"]
