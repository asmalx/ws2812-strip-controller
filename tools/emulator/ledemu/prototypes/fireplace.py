"""Fireplace: two flames grow from the middle of the strip to the ends."""

from __future__ import annotations

from ..modes import Canvas, Effect, Frame, heat_color, prototype

STEP = 1 / 60  # the heat simulation runs at a fixed 60 steps per second


@prototype("fireplace")
class Fireplace(Effect):
    COOLING = 0.55   # higher = shorter flames
    SPARKING = 0.5   # chance of a new spark at the base, per step
    PARAMS = {"COOLING": (0.1, 1.5), "SPARKING": (0.05, 1.0)}

    def start(self, n: int) -> None:
        half = (n + 1) // 2
        self.flames = [[0.0] * half, [0.0] * half]  # heat 0..1, index 0 = base (middle)
        self.pending = 0.0

    def step(self, heat: list[float]) -> None:
        r, n = self.rng, len(heat)
        for i in range(n):  # cool down
            heat[i] = max(0.0, heat[i] - r.uniform(0, self.COOLING * 10 / n + 0.01))
        for i in range(n - 1, 1, -1):  # heat rises and spreads out
            heat[i] = (heat[i - 1] + 2 * heat[i - 2]) / 3
        heat[0] = max(heat[0], r.uniform(0.35, 0.55))  # glowing embers at the base
        if r.random() < self.SPARKING:  # new spark near the base
            i = r.randrange(min(6, n))
            heat[i] = min(1.0, heat[i] + r.uniform(0.6, 1.0))

    def draw(self, f: Frame, dt: float, c: Canvas) -> None:
        self.pending += dt
        while self.pending >= STEP:
            self.pending -= STEP
            for heat in self.flames:
                self.step(heat)
        middle = f.led_count // 2
        for i, h in enumerate(self.flames[0]):
            c.add(middle + i, heat_color(h * 0.9))
        for i, h in enumerate(self.flames[1]):
            c.add(middle - 1 - i, heat_color(h * 0.9))
