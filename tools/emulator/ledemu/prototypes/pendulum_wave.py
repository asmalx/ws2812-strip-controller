"""Pendulum wave: each LED is a pendulum with a slightly different length.

LED i swings (FIRST + i) times in one CYCLE. All start together. Then they
make travelling waves, standing waves, groups of 2, 3, 4 ..., what looks
like chaos, and after one CYCLE they are all together again.
"""

from __future__ import annotations

import math

from ..modes import Canvas, Effect, Frame, hsv, prototype


@prototype("pendulum wave")
class PendulumWave(Effect):
    CYCLE = 90.0  # seconds until all pendulums are in step again
    FIRST = 15    # swings of the slowest pendulum in one CYCLE
    PARAMS = {"CYCLE": (20, 300), "FIRST": (1, 60)}

    def start(self, n: int) -> None:
        self.t = 0.0  # cycle position in seconds, so that a new CYCLE does not jump

    def draw(self, f: Frame, dt: float, c: Canvas) -> None:
        self.t = (self.t + dt) % self.CYCLE
        for i in range(f.led_count):
            angle = 2 * math.pi * (round(self.FIRST) + i) * self.t / self.CYCLE
            brightness = ((1 + math.cos(angle)) / 2) ** 2
            c.add(i, hsv(f.hue + 260 * math.sin(angle), 255, 20 + 215 * brightness))
