"""Lava lamp: soft blobs move slowly, join together and split again."""

from __future__ import annotations

import math
from dataclasses import dataclass

from ..modes import Canvas, Effect, Frame, hsv, mix, prototype, smoothstep


@dataclass
class Blob:
    home: float       # middle of its movement
    reach: float      # how far it moves from home
    periods: tuple    # two slow periods (seconds), mixed for an irregular path
    phases: tuple
    radius: float

    def position(self, t: float) -> float:
        a = math.sin(2 * math.pi * t / self.periods[0] + self.phases[0])
        b = math.sin(2 * math.pi * t / self.periods[1] + self.phases[1])
        return self.home + self.reach * (a + 0.3 * b)


@prototype("lava lamp")
class LavaLamp(Effect):
    SPEED = 1.0        # 2 = blobs move two times faster
    PARAMS = {"SPEED": (0.1, 5)}

    def start(self, n: int) -> None:
        r = self.rng
        self.t = 0.0
        self.blobs = [Blob(r.uniform(0.2, 0.8) * n, r.uniform(0.15, 0.4) * n,
                           (r.uniform(18, 40), r.uniform(7, 15)),
                           (r.uniform(0, 6.3), r.uniform(0, 6.3)), r.uniform(3, 6.5))
                      for _ in range(max(2, n // 25))]

    def draw(self, f: Frame, dt: float, c: Canvas) -> None:
        self.t += dt * self.SPEED
        positions = [(b.position(self.t), b.radius) for b in self.blobs]
        liquid = hsv(f.hue - 220, 255, 40)  # dark liquid, a colour near the blobs
        wax = hsv(f.hue, 255, 235)
        rim = hsv(f.hue + 90, 200, 255)
        for i in range(f.led_count):
            # Metaballs: the fields of all blobs add up; the wax is where the sum > 1.
            field = sum(rad * rad / ((i - p) ** 2 + 0.5) for p, rad in positions)
            inside = smoothstep(0.7, 1.3, field)
            c.add(i, mix(liquid, wax, inside))
            c.add(i, rim, 0.35 * math.exp(-((field - 1) / 0.25) ** 2))  # glow at the edge
