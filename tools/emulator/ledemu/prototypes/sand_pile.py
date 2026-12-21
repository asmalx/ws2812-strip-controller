"""Sand pile: grains of sand fall from the top and stack at the bottom.
The colour changes slowly, so the pile shows layers. When the strip is
full, the floor opens and the sand runs out. Then it starts again.

Idea: falling and stacking effects ("Tetrix", "Drip") in WLED; sand clocks.
"""

from __future__ import annotations

from ..modes import Canvas, Effect, Frame, hsv, prototype


@prototype("sand pile")
class SandPile(Effect):
    RATE = 6.0        # grains per second
    GRAVITY = 80.0    # LEDs per s²
    LAYER = 6         # grains in one colour layer
    PARAMS = {"RATE": (1, 40), "GRAVITY": (10, 250), "LAYER": (1, 20)}

    def start(self, n: int) -> None:
        self.pile: list[int] = []         # hue of each grain in the pile, from the floor up
        self.grains: list[list[float]] = []  # falling: [y, v, hue]
        self.wait = 0.0
        self.count = 0
        self.drain = -1.0                 # >= 0: the sand runs out; the value is the floor offset

    def draw(self, f: Frame, dt: float, c: Canvas) -> None:
        r, n = self.rng, f.led_count
        if self.drain >= 0:  # empty the strip: the pile falls down through the floor
            self.drain += dt * 30
            if self.drain >= len(self.pile):
                self.pile, self.grains, self.drain, self.count = [], [], -1.0, 0
        else:
            self.wait -= dt
            if self.wait <= 0 and len(self.pile) + len(self.grains) < n:
                self.wait = 1 / self.RATE
                layer = self.count // self.LAYER
                hue = f.hue + (layer * 97) % 400 - 200 + r.randint(-20, 20)
                self.grains.append([float(n - 1), 0.0, hue])
                self.count += 1
            for g in list(self.grains):
                g[1] -= self.GRAVITY * dt
                g[0] += g[1] * dt
                if g[0] <= len(self.pile):  # lands on the pile
                    self.pile.append(int(g[2]))
                    self.grains.remove(g)
            if len(self.pile) >= n:
                self.drain = 0.0

        shift = max(0.0, self.drain)
        for k, hue in enumerate(self.pile):
            c.add_at(k - shift, hsv(hue, 210, 200))
        for y, _, hue in self.grains:
            c.add_at(y, hsv(hue, 150))
