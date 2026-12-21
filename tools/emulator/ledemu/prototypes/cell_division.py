"""Cell division: a reaction-diffusion model (Gray-Scott).

Two chemicals, u and v, react and spread along the strip. With these
parameters a spot of v grows and splits into two, again and again, like
dividing cells. When the cells stop dividing (the strip is full), all
cells but one die, and the one left divides again.
"""

from __future__ import annotations

from ..modes import Canvas, Effect, Frame, hsv, prototype

F, K = 0.04, 0.06      # feed and kill rates: the "dividing spots" region
DU, DV = 0.2, 0.1      # diffusion (per LED^2 per step)


@prototype("cell division")
class CellDivision(Effect):
    STEPS_PER_SECOND = 300  # simulation speed
    PARAMS = {"STEPS_PER_SECOND": (30, 1500)}

    def start(self, n: int) -> None:
        self.u = [1.0] * n
        self.v = [0.0] * n
        self.pending = 0.0
        self.count, self.same_for = 0, 0.0
        self.seed(self.rng.uniform(0.3, 0.7) * n)

    def seed(self, x: float) -> None:
        for i in range(int(x) - 4, int(x) + 5):
            if 0 <= i < len(self.u):
                self.u[i], self.v[i] = 0.5, 0.25 + 0.05 * self.rng.random()

    def cells(self) -> list[int]:
        v = self.v
        return [i for i in range(1, len(v) - 1) if v[i] > 0.2 and v[i] >= v[i - 1] and v[i] >= v[i + 1]]

    def step(self) -> None:
        u, v, n = self.u, self.v, len(self.u)
        lu = [u[max(0, i - 1)] + u[min(n - 1, i + 1)] - 2 * u[i] for i in range(n)]
        lv = [v[max(0, i - 1)] + v[min(n - 1, i + 1)] - 2 * v[i] for i in range(n)]
        for i in range(n):
            uvv = u[i] * v[i] * v[i]
            u[i] += DU * lu[i] - uvv + F * (1 - u[i])
            v[i] += DV * lv[i] + uvv - (F + K) * v[i]

    def draw(self, f: Frame, dt: float, c: Canvas) -> None:
        self.pending += dt * self.STEPS_PER_SECOND
        while self.pending >= 1:
            self.pending -= 1
            self.step()

        cells = self.cells()
        if not cells:
            self.seed(self.rng.uniform(0.2, 0.8) * f.led_count)
        self.same_for = self.same_for + dt if len(cells) == self.count else 0.0
        self.count = len(cells)
        if self.same_for > 6 and cells:  # no more divisions: all cells but one die
            self.same_for = 0.0
            for x in self.rng.sample(cells, len(cells) - 1):
                for i in range(x - 6, x + 7):
                    if 0 <= i < len(self.v):
                        self.v[i] *= 0.1
        for i in range(f.led_count):
            v = min(1.0, self.v[i] / 0.45)
            c.add(i, hsv(f.hue + 300 * v, 255 - 100 * v, 8 + 230 * v))
