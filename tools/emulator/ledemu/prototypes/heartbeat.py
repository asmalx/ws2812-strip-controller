"""Heartbeat: "lub-dub". Each beat sends a red pulse from the middle of the
strip to the ends, and the strip glows for a moment.

Idea: "Heartbeat" in WLED.
"""

from __future__ import annotations

import math

from ..modes import Canvas, Effect, Frame, hsv, prototype

RED = hsv(0)
DUB_DELAY = 0.22  # seconds from "lub" to "dub"


@prototype("heartbeat")
class Heartbeat(Effect):
    BPM = 70.0
    SPREAD = 60.0     # pulse speed, LEDs per second
    COLOR = 0         # 0 red, 1 the main colour
    PARAMS = {"BPM": (30, 180), "SPREAD": (10, 200), "COLOR": (0, 1)}

    def start(self, n: int) -> None:
        self.t = 0.0
        self.pulses: list[list[float]] = []  # [age, strength]

    def draw(self, f: Frame, dt: float, c: Canvas) -> None:
        n = f.led_count
        period = 60.0 / self.BPM
        old = self.t
        self.t = (self.t + dt) % period
        for at, strength in ((0.0, 1.0), (DUB_DELAY, 0.6)):
            if old < at <= self.t or (self.t < old and (at > old or at <= self.t)):
                self.pulses.append([0.0, strength])

        color = RED if self.COLOR == 0 else hsv(f.hue)
        centre = (n - 1) / 2
        for p in self.pulses:
            p[0] += dt
        self.pulses = [p for p in self.pulses if p[0] < 1.5]
        for i in range(n):
            d = abs(i - centre)
            light = 0.05  # a weak glow all the time
            for age, strength in self.pulses:
                front = age * self.SPREAD
                wave = math.exp(-((d - front) / 3.0) ** 2)    # the pulse that moves out
                glow = math.exp(-age * 8) * 0.5               # the strip flashes a little
                light += strength * (wave * math.exp(-age * 1.5) + glow * math.exp(-d / (n / 2)))
            c.add(i, color, min(1.0, light))
