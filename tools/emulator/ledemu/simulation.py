"""Simulated clock: runs the engine like the firmware loop() does."""

from __future__ import annotations

from .engine import Engine, Settings
from .modes import PROTOTYPES, Frame

Pixel = tuple[int, int, int]

FRAME_RATE_HZ = 50  # the same as FRAME_RATE_HZ in src/main.cpp
FRAME_US = 1_000_000 // FRAME_RATE_HZ


class Simulation:
    """Engine + simulated time + optional Python prototype mode."""

    def __init__(self, led_count: int = 99, seed: int = 21):
        self.engine = Engine(led_count, seed, 0)
        self.settings = Settings()
        self.prototype: str | None = None  # name in PROTOTYPES, or None for firmware modes
        self.time_us = 0  # integer microseconds, like micros() in the firmware
        self.frames = 0
        self._next_frame_us = 0
        self.show_request: int | None = None  # mode to start at the next frame ("show" button)
        self.next_request = False  # the board button: next mode at the next frame

    @property
    def time_ms(self) -> float:
        return self.time_us / 1000

    def advance(self, dt_ms: float) -> list[list[Pixel]]:
        """Move time forward by dt_ms. Returns the frames rendered meanwhile."""
        end = self.time_us + round(dt_ms * 1000)
        out = []
        while self._next_frame_us <= end:
            self.time_us = self._next_frame_us
            out.append(self.step())
            self._next_frame_us += FRAME_US
        self.time_us = end
        return out

    def step(self) -> list[Pixel]:
        """Render one frame at the current time."""
        now = self.time_us // 1000
        if self.next_request:  # like main.cpp: the button, then show, then update
            self.engine.next()
            self.next_request = False
        if self.show_request is not None:
            self.engine.show(self.show_request)
            self.show_request = None
        self.engine.update(now, self.settings)
        colors = self.engine.render()
        self.frames += 1
        if self.prototype is None:
            return colors
        coarse, fine = self.engine.rows()
        frame = Frame(self.engine.led_count, coarse, fine, self.engine.hue, now)
        colors = PROTOTYPES[self.prototype](frame)
        if len(colors) != self.engine.led_count:
            raise ValueError(f"prototype '{self.prototype}' returned {len(colors)} colours, "
                             f"expected {self.engine.led_count}")
        return colors
