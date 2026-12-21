"""Thunderstorm: dark clouds; sometimes lightning flickers through them."""

from __future__ import annotations

import math
from dataclasses import dataclass, field

from ..modes import Canvas, Effect, Frame, hsv, prototype

BOLT = (210, 215, 255)


@dataclass
class Strike:
    centre: float
    half_width: float
    flashes: list = field(default_factory=list)  # (start time, strength, lit LEDs)
    age: float = 0.0


@prototype("thunderstorm")
class Thunderstorm(Effect):
    FLASH = 0.05      # seconds one flash is fully on
    AFTERGLOW = 0.12  # seconds of fade after a flash
    STRIKE_GAP = 5.5  # average seconds between strikes
    PARAMS = {"STRIKE_GAP": (0.5, 20), "AFTERGLOW": (0.03, 0.5)}

    def start(self, n: int) -> None:
        self.strikes: list[Strike] = []
        self.next_strike = 1.5

    def new_strike(self, n: int) -> Strike:
        r = self.rng
        s = Strike(r.uniform(0, n), r.uniform(4, 18))
        t = 0.0
        for _ in range(r.randint(2, 5)):  # a strike is several quick flashes
            lit = {i for i in range(int(s.centre - s.half_width), int(s.centre + s.half_width) + 1)
                   if r.random() < 0.95 - 0.7 * abs(i - s.centre) / s.half_width}  # ragged branches
            s.flashes.append((t, r.uniform(0.4, 1.0), lit))
            t += r.uniform(0.04, 0.16)
        return s

    def draw(self, f: Frame, dt: float, c: Canvas) -> None:
        r, n = self.rng, f.led_count
        for i in range(n):  # clouds: dim blue-violet, shaped by the noise
            c.add(i, hsv(1150, 200, 3 + f.coarse[i] * 22 // 4095))

        self.next_strike -= dt
        if self.next_strike <= 0:
            self.strikes.append(self.new_strike(n))
            self.next_strike = self.STRIKE_GAP * r.uniform(0.4, 1.6)

        for s in list(self.strikes):
            s.age += dt
            if s.age > s.flashes[-1][0] + self.FLASH + self.AFTERGLOW:
                self.strikes.remove(s)
                continue
            for start, strength, lit in s.flashes:
                t = s.age - start
                if t < 0:
                    continue
                k = strength if t < self.FLASH else strength * math.exp(-(t - self.FLASH) / (self.AFTERGLOW / 3))
                if k < 0.01:
                    continue
                for i in lit:
                    c.add(i, BOLT, k * r.uniform(0.7, 1.0))
                for i in range(n):  # the clouds light up around the bolt
                    c.add(i, BOLT, 0.12 * k * math.exp(-abs(i - s.centre) / 20))
