"""Twinkle lights: like a string of holiday lights. Each light fades in and
out slowly, with its own rhythm. Some lights stay dark for a while.

Idea: FastLED "TwinkleFOX" example; "Twinkle" effects in WLED.
"""

from __future__ import annotations

import math

from ..modes import Canvas, Effect, Frame, hsv, mix, prototype

WARM_WHITE = (255, 170, 80)


@prototype("twinkle lights")
class TwinkleLights(Effect):
    DENSITY = 0.6    # part of the lights that twinkle
    SPEED = 0.5      # twinkles per second (about)
    COLORS = 1       # 0 warm white, 1 near the main colour, 2 many colours
    PARAMS = {"DENSITY": (0.1, 1.0), "SPEED": (0.1, 3.0), "COLORS": (0, 2)}

    def start(self, n: int) -> None:
        r = self.rng
        self.phase = [r.random() for _ in range(n)]
        self.rate = [r.uniform(0.6, 1.4) for _ in range(n)]
        self.pick = [r.random() for _ in range(n)]  # fixed random number per light: colour, on or off
        self.hue = [r.randint(0, 1535) for _ in range(n)]

    def draw(self, f: Frame, dt: float, c: Canvas) -> None:
        for i in range(f.led_count):
            old = self.phase[i]
            self.phase[i] = (old + self.SPEED * self.rate[i] * dt) % 1.0
            if self.phase[i] < old:  # a new twinkle: new colour, maybe dark this time
                self.pick[i] = self.rng.random()
                self.hue[i] = self.rng.randint(0, 1535)
            if self.pick[i] > self.DENSITY:
                continue
            p = self.phase[i]
            # fast in, slow out (like an incandescent bulb), then rest
            light = p / 0.25 if p < 0.25 else max(0.0, 1 - (p - 0.25) / 0.55)
            light = light * light
            if self.COLORS == 0:
                color = WARM_WHITE
            elif self.COLORS == 1:
                color = hsv(f.hue + (self.hue[i] % 200) - 100, 220)
            else:
                color = hsv(self.hue[i], 240)
            # bright lights go a little to white, like real bulbs
            c.add(i, mix(color, (255, 255, 255), 0.25 * light), light)
