"""Aurora: soft green and violet curtains move slowly and shimmer.

Each curtain has a place, a width and a colour. It moves, grows bright and
fades away; then a new one comes. Thin rays flicker inside the light.
Idea: "Aurora" in WLED.
"""

from __future__ import annotations

import math
from dataclasses import dataclass

from ..modes import Canvas, Effect, Frame, hsv, prototype

GREEN, TEAL, VIOLET = 540, 700, 1250


@dataclass
class Curtain:
    x: float
    width: float
    v: float      # LEDs per second
    hue: int
    age: float
    life: float


@prototype("aurora")
class Aurora(Effect):
    CURTAINS = 4
    DRIFT = 2.0      # LEDs per second
    SHIMMER = 0.5    # strength of the rays
    PARAMS = {"CURTAINS": (1, 8), "DRIFT": (0.2, 10), "SHIMMER": (0.0, 1.0)}

    def start(self, n: int) -> None:
        self.curtains: list[Curtain] = []
        self.t = 0.0

    def new_curtain(self, n: int) -> Curtain:
        r = self.rng
        hue = r.choice([GREEN, GREEN, GREEN, TEAL, VIOLET])
        return Curtain(r.uniform(0, n), r.uniform(6, 20), r.uniform(-1, 1) * self.DRIFT,
                       hue + r.randint(-40, 40), 0.0, r.uniform(6, 14))

    def draw(self, f: Frame, dt: float, c: Canvas) -> None:
        n = f.led_count
        self.t += dt
        while len(self.curtains) < self.CURTAINS:
            cur = self.new_curtain(n)
            cur.age = self.rng.uniform(0, cur.life)  # start at different ages
            self.curtains.append(cur)
        del self.curtains[self.CURTAINS:]

        for k, cur in enumerate(self.curtains):
            cur.age += dt
            cur.x += cur.v * dt
            if cur.age > cur.life:
                self.curtains[k] = cur = self.new_curtain(n)
            light = math.sin(math.pi * cur.age / cur.life) ** 2  # fade in and out
            color = hsv(cur.hue, 230)
            lo, hi = int(cur.x - cur.width), int(cur.x + cur.width) + 1
            for i in range(max(0, lo), min(n, hi + 1)):
                d = (i - cur.x) / cur.width
                shape = math.exp(-3 * d * d)
                # rays: two slow waves with different lengths, moving apart
                ray = 0.5 + 0.25 * math.sin(i * 0.9 + self.t * 2.3) + 0.25 * math.sin(i * 0.37 - self.t * 1.1)
                c.add(i, color, 0.8 * light * shape * (1 - self.SHIMMER + self.SHIMMER * ray))
