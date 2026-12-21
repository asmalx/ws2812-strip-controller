"""Candles: a row of candles. Each flame flickers on its own; sometimes a
draft makes all of them flicker strongly for a moment.

Idea: "Candle" and "Candle Multi" in WLED, candle effects of Gyver lamps.
"""

from __future__ import annotations

import math

from ..modes import Canvas, Effect, Frame, heat_color, prototype


@prototype("candles")
class Candles(Effect):
    CANDLES = 5
    FLICKER = 0.35   # how much a flame changes
    DRAFTS = 0.08    # drafts per second
    PARAMS = {"CANDLES": (1, 12), "FLICKER": (0.0, 1.0), "DRAFTS": (0.0, 0.5)}

    def start(self, n: int) -> None:
        self.level = [1.0] * 12    # flame brightness, 0..1
        self.target = [1.0] * 12
        self.sway = [0.0] * 12     # flame moves a little left and right
        self.draft = 0.0           # 0..1, goes down by itself

    def draw(self, f: Frame, dt: float, c: Canvas) -> None:
        r, n = self.rng, f.led_count
        if r.random() < self.DRAFTS * dt:
            self.draft = 1.0
        self.draft = max(0.0, self.draft - dt / 1.5)
        flicker = min(1.0, self.FLICKER + self.draft * 0.6)

        size = n / self.CANDLES
        for k in range(self.CANDLES):
            # a new random target about 12 times per second; the flame follows it smoothly
            if r.random() < 12 * dt:
                self.target[k] = 1 - flicker * r.random() ** 2
                self.sway[k] = r.uniform(-0.3, 0.3) * flicker
            self.level[k] += (self.target[k] - self.level[k]) * min(1.0, dt * 18)
            centre = (k + 0.5) * size + self.sway[k] * size * 0.2
            half = max(1.0, size * 0.35)
            for i in range(int(centre - half - 1), int(centre + half + 2)):
                d = abs(i - centre) / half
                if d < 1:
                    glow = (1 - d) ** 1.5 * self.level[k]
                    c.add(i, heat_color(0.35 + 0.45 * glow), glow)  # white-yellow core, red edge
