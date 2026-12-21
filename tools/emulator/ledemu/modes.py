"""Prototype modes: try new effects in Python before you port them to C++.

A prototype mode gets a Frame and returns one (r, g, b) tuple per LED.
Frame has the same fields as the C++ Frame in modes.h.

There are two kinds:
  - a function `def my_mode(f: Frame) -> list[Pixel]`, for effects that use
    only the noise, the hue and the time (like the firmware modes);
  - a subclass of Effect, for effects with a state between frames
    (particles, heat, physics). See ledemu/prototypes/ for examples.

Register both with the @prototype("name") decorator, in a file in
ledemu/prototypes/. The emulator shows the name in its "Mode" list.
"""

from __future__ import annotations

import math
import random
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


Pixel = tuple[int, int, int]
Mode = Callable[[Frame], list[Pixel]]
PROTOTYPES: dict[str, Mode] = {}


def prototype(name: str):
    """Register a mode function, or an Effect class (one instance is made)."""
    def register(obj):
        PROTOTYPES[name] = obj() if isinstance(obj, type) else obj
        return obj
    return register


# ---- Tools for prototypes ---------------------------------------------------
Color = tuple[float, float, float]
WHITE: Color = (255, 255, 255)


def hsv(hue: float, sat: int = 255, val: int = 255) -> Color:
    """The firmware HSV conversion. hue: 0..1535 (wraps), sat and val: 0..255."""
    return hsv_to_rgb(int(hue) % HUE_STEPS, max(0, min(255, int(sat))), max(0, min(255, int(val))))


def mix(a: Color, b: Color, t: float) -> Color:
    """Colour between a (t = 0) and b (t = 1)."""
    return tuple(x + (y - x) * t for x, y in zip(a, b))


def scale(c: Color, k: float) -> Color:
    return tuple(x * k for x in c)


def heat_color(heat: float) -> Color:
    """Black -> red -> orange -> yellow -> white, for heat 0..1 (like a flame)."""
    heat = max(0.0, min(1.0, heat)) * 3
    if heat < 1:
        return (255 * heat, 0, 0)
    if heat < 2:
        return (255, 255 * (heat - 1), 0)
    return (255, 255, 255 * (heat - 2))


def smoothstep(edge0: float, edge1: float, x: float) -> float:
    t = max(0.0, min(1.0, (x - edge0) / (edge1 - edge0)))
    return t * t * (3 - 2 * t)


class Canvas:
    """Float RGB buffer. Light adds up; pixels() clamps to 0..255."""

    def __init__(self, n: int):
        self.n = n
        self.rgb = [[0.0, 0.0, 0.0] for _ in range(n)]

    def add(self, i: int, c: Color, k: float = 1.0) -> None:
        if 0 <= i < self.n:
            p = self.rgb[i]
            p[0] += c[0] * k
            p[1] += c[1] * k
            p[2] += c[2] * k

    def add_at(self, x: float, c: Color, k: float = 1.0) -> None:
        """Add at a position between LEDs: split the light on the 2 nearest LEDs."""
        i = math.floor(x)
        frac = x - i
        self.add(i, c, k * (1 - frac))
        self.add(i + 1, c, k * frac)

    def pixels(self) -> list[Pixel]:
        return [tuple(max(0, min(255, round(v))) for v in p) for p in self.rgb]


class Effect:
    """Base class for prototypes with a state.

    Override start() (make the state) and draw() (move the state by dt seconds
    and draw it). start() runs again when the LED count changes or the time
    goes back (a new simulation). self.rng is a seeded random source, so a
    run is the same each time.

    PARAMS lists the settings to tune in the emulator window:
    {"ATTRIBUTE": (min, max)}. Each is an upper-case attribute of the class.
    An int default gives an int slider.
    """

    PARAMS: dict[str, tuple[float, float]] = {}

    def __call__(self, f: Frame) -> list[Pixel]:
        if getattr(self, "_n", None) != f.led_count or f.time_ms < self._t:
            self._n, self._t = f.led_count, f.time_ms
            self.rng = random.Random(1)
            self.start(f.led_count)
        dt = (f.time_ms - self._t) / 1000
        self._t = f.time_ms
        canvas = Canvas(f.led_count)
        self.draw(f, dt, canvas)
        return canvas.pixels()

    def start(self, n: int) -> None:
        pass

    def draw(self, f: Frame, dt: float, c: Canvas) -> None:
        raise NotImplementedError
