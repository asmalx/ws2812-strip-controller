"""Drip: water drops grow at the top of the strip (the last LED), fall,
and splash at the bottom (LED 0). Small droplets jump up from the splash.

Idea: "Drip" in WLED.
"""

from __future__ import annotations

import math
from dataclasses import dataclass

from ..modes import Canvas, Effect, Frame, hsv, prototype


@dataclass
class Droplet:
    y: float
    v: float
    life: float


@prototype("drip")
class Drip(Effect):
    GROW = 1.5        # seconds for a drop to grow
    GRAVITY = 70.0    # LEDs per s²
    SPLASH = 4        # droplets per splash
    PARAMS = {"GROW": (0.3, 6.0), "GRAVITY": (15, 200), "SPLASH": (0, 10)}

    def start(self, n: int) -> None:
        self.size = 0.0       # 0..1, the drop that grows at the top
        self.falling: list[float] = []  # [y, v] of falling drops (max 4)
        self.speeds: list[float] = []
        self.droplets: list[Droplet] = []
        self.puddle = 0.0     # glow of the water at the bottom

    def draw(self, f: Frame, dt: float, c: Canvas) -> None:
        r, n = self.rng, f.led_count
        top = n - 1
        color = hsv(f.hue, 200)

        self.size += dt / self.GROW
        if self.size >= 1 and len(self.falling) < 4:
            self.size = 0.0
            self.falling.append(float(top))
            self.speeds.append(0.0)
        c.add(top, color, 0.15 + 0.85 * min(1.0, self.size) ** 2)  # the drop that grows

        for k in range(len(self.falling) - 1, -1, -1):
            self.speeds[k] -= self.GRAVITY * dt
            self.falling[k] += self.speeds[k] * dt
            if self.falling[k] <= 0:  # splash
                v = -self.speeds[k]
                for _ in range(self.SPLASH):
                    self.droplets.append(Droplet(0.0, v * r.uniform(0.15, 0.35), 1.0))
                self.puddle = 1.0
                del self.falling[k], self.speeds[k]
                continue
            y = self.falling[k]
            c.add_at(y, color)
            c.add_at(y + 1, color, 0.3)  # short tail

        for d in list(self.droplets):
            d.v -= self.GRAVITY * dt
            d.y += d.v * dt
            if d.y < 0:
                self.droplets.remove(d)
                continue
            c.add_at(d.y, color, 0.6)

        self.puddle = max(0.0, self.puddle - dt * 1.5)
        for i in range(min(n, 4)):  # the water at the bottom
            c.add(i, color, 0.08 + 0.5 * self.puddle * (1 - i / 4))
