"""Fireflies: they blink at random, then slowly learn to blink together.

Each firefly has an inner clock (phase 0..1). When the clock reaches 1, it
blinks and starts again. A blink pushes the clocks of near fireflies a
little forward (pulse coupling, like real fireflies). After about a minute
they blink in sync. Then they fly to new places and start again.
"""

from __future__ import annotations

import math
from dataclasses import dataclass

from ..modes import Canvas, Effect, Frame, hsv, prototype

COLOR = hsv(360, 220)  # yellow-green


@dataclass
class Firefly:
    x: float
    phase: float
    period: float     # seconds between blinks
    since_blink: float = 99.0


@prototype("fireflies")
class Fireflies(Effect):
    COUPLING = 0.12   # phase push from a blink at distance 0
    REACH = 30.0      # LEDs; the push gets weaker with distance
    ROUND = 90.0      # seconds, then the fireflies move and lose sync
    PARAMS = {"COUPLING": (0.0, 0.4), "REACH": (3, 100), "ROUND": (20, 300)}

    def start(self, n: int) -> None:
        self.flies: list[Firefly] = []
        self.clock = 0.0
        self.scatter(n)

    def scatter(self, n: int) -> None:
        r = self.rng
        count = max(4, n // 8)
        self.flies = [Firefly(r.uniform(0, n - 1), r.random(), r.uniform(1.8, 2.2)) for _ in range(count)]

    def draw(self, f: Frame, dt: float, c: Canvas) -> None:
        r, n = self.rng, f.led_count
        self.clock += dt
        if self.clock > self.ROUND:
            self.clock = 0.0
            self.scatter(n)

        blinking = []
        for fly in self.flies:
            fly.since_blink += dt
            fly.phase += dt / fly.period
            fly.x = min(n - 1.0, max(0.0, fly.x + r.gauss(0, 0.4) * dt))  # slow random walk
            if fly.phase >= 1:
                blinking.append(fly)
        while blinking:  # a blink can make others blink at once (absorption)
            fly = blinking.pop()
            fly.phase, fly.since_blink = 0.0, 0.0
            for other in self.flies:
                if other.phase == 0.0:
                    continue
                other.phase += self.COUPLING * math.exp(-abs(other.x - fly.x) / self.REACH)
                if other.phase >= 1 and other not in blinking:
                    blinking.append(other)

        for fly in self.flies:
            t = fly.since_blink
            glow = t / 0.08 if t < 0.08 else math.exp(-(t - 0.08) / 0.35)  # fast on, slow off
            c.add_at(fly.x, COLOR, glow)
            c.add_at(fly.x - 1, COLOR, glow * 0.15)
            c.add_at(fly.x + 1, COLOR, glow * 0.15)
