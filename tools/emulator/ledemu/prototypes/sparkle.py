"""Sparkle: a small example of a prototype with a state and a setting.

Random LEDs light up in colours near the main colour and fade out.
Copy this file to start a new effect.
"""

from __future__ import annotations

from ..modes import Canvas, Effect, Frame, hsv, prototype


@prototype("sparkle (example)")
class Sparkle(Effect):
    RATE = 20.0  # new sparkles per second
    PARAMS = {"RATE": (1, 100)}  # a slider in the emulator window

    def start(self, n: int) -> None:
        self.light = [0.0] * n  # brightness of each LED, 0..1
        self.hues = [0] * n

    def draw(self, f: Frame, dt: float, c: Canvas) -> None:
        r = self.rng
        if r.random() < self.RATE * dt:
            i = r.randrange(f.led_count)
            self.light[i], self.hues[i] = 1.0, f.hue + r.randint(-100, 100)
        for i in range(f.led_count):
            self.light[i] *= 0.05 ** dt  # 95 % of the light goes in one second
            c.add(i, hsv(self.hues[i]), self.light[i])
