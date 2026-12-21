"""Popcorn: kernels in a hot pan (LED 0) pop up, fall back and bounce once.

Idea: "Popcorn" in WLED.
"""

from __future__ import annotations

import math
from dataclasses import dataclass

from ..modes import Canvas, Effect, Frame, hsv, prototype

MAX_KERNELS = 24


@dataclass
class Kernel:
    y: float
    v: float
    bounced: bool
    tint: int


@prototype("popcorn")
class Popcorn(Effect):
    RATE = 4.0       # pops per second
    GRAVITY = 50.0   # LEDs per s²
    HEIGHT = 0.8     # highest pop, part of the strip
    PARAMS = {"RATE": (0.5, 20), "GRAVITY": (10, 150), "HEIGHT": (0.2, 1.0)}

    def start(self, n: int) -> None:
        self.kernels: list[Kernel] = []

    def draw(self, f: Frame, dt: float, c: Canvas) -> None:
        r, n = self.rng, f.led_count
        if len(self.kernels) < MAX_KERNELS and r.random() < self.RATE * dt:
            height = (n - 1) * self.HEIGHT * r.uniform(0.3, 1.0)
            self.kernels.append(Kernel(0.0, math.sqrt(2 * self.GRAVITY * height), False, r.randint(-60, 60)))

        for i in range(min(n, 3)):  # the hot pan
            c.add(i, hsv(40, 255, 40 - 12 * i))
        for k in list(self.kernels):
            k.v -= self.GRAVITY * dt
            k.y += k.v * dt
            if k.y < 0:
                if k.bounced:
                    self.kernels.remove(k)
                    continue
                k.y, k.v, k.bounced = 0.0, -k.v * 0.3, True
            # a white puff with a coloured edge (the theme colour)
            c.add_at(k.y, (255, 240, 200))
            c.add_at(k.y + 1, hsv(f.hue + k.tint, 200), 0.5)
