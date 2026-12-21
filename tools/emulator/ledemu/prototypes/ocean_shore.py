"""Ocean shore: waves roll from the sea (start of the strip) to the beach
(end of the strip), grow, break into white foam, and the foam flows back."""

from __future__ import annotations

import math
from dataclasses import dataclass

from ..modes import Canvas, Effect, Frame, hsv, mix, prototype

DEEP = hsv(1050, 255, 45)
SHALLOW = hsv(760, 220, 110)
SAND = (70, 50, 22)
FOAM = (235, 245, 255)


@dataclass
class Wave:
    x: float
    height: float
    speed: float
    broken: bool = False


@prototype("ocean shore")
class OceanShore(Effect):
    SET_GAP = 12.0     # average seconds between sets of waves
    WAVE_SPEED = 12.0  # LEDs per second in deep water
    PARAMS = {"SET_GAP": (3, 40), "WAVE_SPEED": (3, 40)}

    def start(self, n: int) -> None:
        self.waves: list[Wave] = []
        self.foam = [0.0] * n
        self.next_set = 0.5
        self.queue: list[float] = []  # start times of the waves in the current set
        self.t = 0.0

    def draw(self, f: Frame, dt: float, c: Canvas) -> None:
        r, n = self.rng, f.led_count
        beach = int(n * 0.88)  # LEDs after this are sand
        self.t += dt

        self.next_set -= dt
        if self.next_set <= 0:  # waves come in sets of 2..4
            self.queue += [self.t + k * r.uniform(2.0, 3.0) for k in range(r.randint(2, 4))]
            self.next_set = self.SET_GAP * r.uniform(0.75, 1.25)
        while self.queue and self.queue[0] <= self.t:
            self.queue.pop(0)
            self.waves.append(Wave(-6.0, r.uniform(0.5, 1.0), self.WAVE_SPEED * r.uniform(0.85, 1.15)))

        for w in list(self.waves):
            depth = max(0.15, 1 - w.x / beach)
            w.x += w.speed * depth ** 0.5 * dt  # waves slow down in shallow water
            if not w.broken and w.x > beach * r.uniform(0.7, 0.8) * (1.3 - 0.3 * w.height):
                w.broken = True
            if w.broken:
                w.height *= math.exp(-1.2 * dt)
                for i in range(int(w.x) - 2, int(w.x) + 1):  # the breaking crest makes foam
                    if 0 <= i < n:
                        self.foam[i] = min(1.0, self.foam[i] + 3 * w.height * dt)
            if w.x > beach + 3 or w.height < 0.05:
                self.waves.remove(w)

        # The foam fades and flows back to the sea.
        back = [0.0] * n
        for i, v in enumerate(self.foam):
            j = max(0, i - 1)
            moved = min(1.0, 2.5 * dt)
            back[i] += v * (1 - moved)
            back[j] += v * moved
        self.foam = [v * math.exp(-0.5 * dt) for v in back]

        for i in range(n):
            if i >= beach + 2:
                c.add(i, SAND)
                continue
            water = mix(DEEP, SHALLOW, min(1.0, i / beach))
            crest = 0.0
            for w in self.waves:  # steep front, long back
                d = i - w.x
                crest += w.height * math.exp(-(d / (1.5 if d > 0 else 6)) ** 2)
            c.add(i, mix(water, SHALLOW, min(1.0, crest * 0.6)), 1 + crest * 0.8)
            c.add(i, FOAM, self.foam[i] * r.uniform(0.75, 1.0))
