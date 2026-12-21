"""Meteor shower: bright heads with tails that break up into sparkles."""

from __future__ import annotations

from dataclasses import dataclass

from ..modes import Canvas, Effect, Frame, hsv, mix, prototype


@dataclass
class Meteor:
    x: float
    v: float          # LEDs per second, + or -
    life: float       # seconds until it burns out
    color: tuple


@prototype("meteor shower")
class MeteorShower(Effect):
    RATE = 1.0         # new meteors per second
    MAX_SPEED = 70     # LEDs per second
    PARAMS = {"RATE": (0.1, 6), "MAX_SPEED": (10, 150)}

    def start(self, n: int) -> None:
        self.meteors: list[Meteor] = []
        self.trail = [[0.0, 0.0, 0.0] for _ in range(n)]

    def draw(self, f: Frame, dt: float, c: Canvas) -> None:
        r, n = self.rng, f.led_count
        if r.random() < self.RATE * dt:
            forward = r.random() < 0.5
            speed = r.uniform(0.35, 1.0) * self.MAX_SPEED
            self.meteors.append(Meteor(-1.0 if forward else float(n), speed if forward else -speed,
                                       r.uniform(0.8, 3.0), hsv(f.hue + r.randint(-150, 150), 120)))

        # The trail fades by a random amount at each LED: it breaks up into sparkles.
        for p in self.trail:
            k = r.uniform(0.80, 0.97) ** (dt * 60)
            p[0] *= k
            p[1] *= k
            p[2] *= k

        for m in list(self.meteors):
            m.x += m.v * dt
            m.life -= dt
            if m.life <= 0 or not -2 <= m.x <= n + 1:
                self.meteors.remove(m)
                continue
            i = int(m.x)
            for j in (i, i + 1):  # leave the trail behind
                if 0 <= j < n:
                    weight = 1 - abs(m.x - j)
                    self.trail[j] = [max(a, b * weight) for a, b in zip(self.trail[j], m.color)]
            c.add_at(m.x, mix(m.color, (255, 255, 255), 0.6))  # bright head

        for i, p in enumerate(self.trail):
            c.add(i, p)
