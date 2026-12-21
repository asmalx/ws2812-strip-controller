"""Bouncing balls: balls fall to the floor at LED 0 and bounce.

Each bounce loses some energy. When a ball is almost still, it gets a new
kick. Idea: "Bouncing Balls" in WLED and in many FastLED sketches.
"""

from __future__ import annotations

import math
from dataclasses import dataclass

from ..modes import Canvas, Effect, Frame, hsv, prototype


@dataclass
class Ball:
    y: float  # height in LEDs
    v: float  # LEDs per second, up is positive
    hue: int


@prototype("bouncing balls")
class BouncingBalls(Effect):
    BALLS = 3
    GRAVITY = 60.0   # LEDs per s²
    BOUNCE = 0.80    # speed kept after a bounce
    PARAMS = {"BALLS": (1, 8), "GRAVITY": (10, 200), "BOUNCE": (0.5, 0.95)}

    def start(self, n: int) -> None:
        self.balls: list[Ball] = []

    def kick(self, n: int) -> float:
        """Start speed to reach 60..100 % of the strip."""
        height = (n - 1) * self.rng.uniform(0.6, 1.0)
        return math.sqrt(2 * self.GRAVITY * height)

    def draw(self, f: Frame, dt: float, c: Canvas) -> None:
        n = f.led_count
        while len(self.balls) < self.BALLS:
            k = len(self.balls)
            self.balls.append(Ball(self.rng.uniform(0, n - 1), 0.0, k * 1536 // max(1, self.BALLS)))
        del self.balls[self.BALLS:]

        for b in self.balls:
            b.v -= self.GRAVITY * dt
            b.y += b.v * dt
            if b.y < 0:  # floor
                b.y = -b.y * self.BOUNCE
                b.v = -b.v * self.BOUNCE
                if b.v < math.sqrt(2 * self.GRAVITY * 1.0):  # bounces lower than 1 LED: kick again
                    b.v = self.kick(n)
            if b.y > n - 1:  # ceiling (only at low gravity)
                b.y, b.v = n - 1, -abs(b.v)
            color = hsv(f.hue + b.hue)
            c.add_at(b.y, color)
            # a short trail, so that the movement is easy to see
            c.add_at(b.y - 0.6 * math.copysign(1, b.v), color, 0.25)
