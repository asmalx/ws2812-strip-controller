"""Raindrops: drops fall on water; each makes two rings that move out and fade."""

from __future__ import annotations

import math
from dataclasses import dataclass

from ..modes import Canvas, Effect, Frame, hsv, prototype


@dataclass
class Drop:
    x: float
    age: float
    size: float
    hue: int


@prototype("raindrops")
class Raindrops(Effect):
    RATE = 1.6        # drops per second
    RING_SPEED = 14.0  # LEDs per second
    LIFE = 3.0        # seconds
    PARAMS = {"RATE": (0.2, 8), "RING_SPEED": (3, 40), "LIFE": (0.5, 6)}

    def start(self, n: int) -> None:
        self.drops: list[Drop] = []

    def draw(self, f: Frame, dt: float, c: Canvas) -> None:
        r = self.rng
        if r.random() < self.RATE * dt:
            self.drops.append(Drop(r.uniform(0, f.led_count), 0.0, r.uniform(0.5, 1.0),
                                   f.hue + r.randint(-80, 80)))
        for i in range(f.led_count):  # dark water, moved a little by the noise
            c.add(i, hsv(f.hue, 255, 6 + f.coarse[i] * 18 // 4095))
        for d in list(self.drops):
            d.age += dt
            if d.age > self.LIFE:
                self.drops.remove(d)
                continue
            radius = self.RING_SPEED * d.age
            fade = d.size * math.exp(-1.6 * d.age)
            color = hsv(d.hue, 150)  # pale: water reflects the sky
            for i in range(int(d.x - radius - 3), int(d.x + radius + 4)):
                ring = math.exp(-((abs(i - d.x) - radius) / 1.3) ** 2)
                c.add(i, color, fade * ring)
            if d.age < 0.12:  # splash
                c.add_at(d.x, (255, 255, 255), d.size * (1 - d.age / 0.12))
