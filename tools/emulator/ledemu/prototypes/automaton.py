"""Cellular automaton: each LED is a cell, on or off. Each step, a cell
looks at itself and its 2 neighbours and follows a fixed rule (an
"elementary cellular automaton", for example rule 30, 90, 110 or 184).
Simple rules make chaos, triangles or traffic jams. Long-lived cells
change colour. If the pattern dies or stops, a new random row starts.

Idea: Wolfram's elementary cellular automata; "Game of Life" effects in WLED and Gyver lamps.
"""

from __future__ import annotations

from ..modes import Canvas, Effect, Frame, hsv, prototype

RULES = [30, 45, 73, 90, 105, 110, 150, 184]


@prototype("cellular automaton")
class Automaton(Effect):
    RULE = 5          # index in RULES (110)
    STEPS = 6.0       # steps per second
    PARAMS = {"RULE": (0, len(RULES) - 1), "STEPS": (1, 30)}

    def start(self, n: int) -> None:
        self.seed(n)
        self.clock = 0.0

    def seed(self, n: int) -> None:
        self.cells = [self.rng.random() < 0.4 for _ in range(n)]
        self.old = [False] * n
        self.age = [0] * n
        self.seen: dict[tuple, int] = {}

    def step(self) -> None:
        rule, c, n = RULES[self.RULE], self.cells, len(self.cells)
        new = [bool(rule >> (c[i - 1] << 2 | c[i] << 1 | c[(i + 1) % n]) & 1) for i in range(n)]
        self.old, self.cells = c, new
        self.age = [a + 1 if on else 0 for a, on in zip(self.age, new)]
        key = tuple(new)
        self.seen[key] = self.seen.get(key, 0) + 1
        # dead, or the same row 3 times (a loop): start again
        if not any(new) or self.seen[key] >= 3 or len(self.seen) > 4000:
            self.seed(n)

    def draw(self, f: Frame, dt: float, c: Canvas) -> None:
        if len(self.cells) != f.led_count:
            self.seed(f.led_count)
        self.clock += dt * self.STEPS
        while self.clock >= 1:
            self.clock -= 1
            self.step()
        t = self.clock  # cross-fade from the old row to the new one
        for i in range(f.led_count):
            light = self.old[i] * (1 - t) + self.cells[i] * t
            hue = f.hue + min(self.age[i], 12) * 40  # young cells: main colour; old cells move on
            c.add(i, hsv(hue, 230), light * 0.9)
