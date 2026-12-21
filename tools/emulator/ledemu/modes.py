"""Prototype modes: try new effects in Python before you port them to C++.

A prototype mode is a function that gets a Frame and returns one (r, g, b)
tuple per LED. Frame has the same fields as the C++ Frame in modes.h, so a
port to lib/effects/src/modes.cpp is a line-by-line translation.

To add a prototype:
  1. Write a function `def my_mode(f: Frame) -> list[tuple[int, int, int]]`.
  2. Add it to PROTOTYPES with the @prototype("name") decorator.
  3. Run the emulator and select it in the "Mode" list.
"""

from __future__ import annotations

from dataclasses import dataclass
from typing import Callable

from .engine import hsv_to_rgb

HUE_STEPS = 1536  # one full turn of the hue wheel
NOISE_MAX = 4095  # each noise row value is 0..4095


@dataclass
class Frame:
    """The same fields as the C++ Frame in lib/effects/src/modes.h."""

    led_count: int
    coarse: list[int]  # big, slow noise shapes, 0..4095 per LED
    fine: list[int]    # small noise details, 0..4095 per LED
    hue: int           # theme hue, 0..1535; it moves slowly to new colours
    time_ms: int       # simulated time


Mode = Callable[[Frame], list[tuple[int, int, int]]]
PROTOTYPES: dict[str, Mode] = {}


def prototype(name: str) -> Callable[[Mode], Mode]:
    def register(fn: Mode) -> Mode:
        PROTOTYPES[name] = fn
        return fn
    return register


@prototype("rainbow (example)")
def rainbow(f: Frame) -> list[tuple[int, int, int]]:
    """A full rainbow along the strip; the noise bends it a little."""
    out = []
    for i in range(f.led_count):
        hue = f.hue + i * HUE_STEPS // f.led_count + (f.coarse[i] - 2048) // 8
        out.append(hsv_to_rgb(hue, 255, 230))
    return out


@prototype("fire (example)")
def fire(f: Frame) -> list[tuple[int, int, int]]:
    """Red to yellow flames: the noise sets hue and brightness."""
    out = []
    for i in range(f.led_count):
        heat = (f.coarse[i] + f.fine[i]) / (2 * NOISE_MAX)  # 0..1
        hue = int(heat * 160)                               # red (0) to orange-yellow
        val = int(40 + heat * 215)
        out.append(hsv_to_rgb(hue, 255, val))
    return out
