"""Day and night: a full day in a loop. Night with faint stars, then a
red-orange sunrise at the "horizon" (LED 0), a bright warm day, a sunset,
and night again. With a long cycle it can be a gentle wake-up light.

Idea: "Sunrise" in WLED, the "dawn" alarm light of Gyver lamps.
"""

from __future__ import annotations

import math

from ..modes import Canvas, Effect, Frame, hsv, mix, prototype, smoothstep

NIGHT = (2, 3, 12)
DAWN = (180, 40, 10)
MORNING = (255, 140, 40)
DAY = (255, 210, 150)


def sky(sun: float) -> tuple[float, float, float]:
    """Sky colour for a sun height -1 (midnight) .. 1 (noon)."""
    if sun < -0.15:
        return NIGHT
    if sun < 0.05:
        return mix(NIGHT, DAWN, smoothstep(-0.15, 0.05, sun))
    if sun < 0.3:
        return mix(DAWN, MORNING, smoothstep(0.05, 0.3, sun))
    return mix(MORNING, DAY, smoothstep(0.3, 0.8, sun))


@prototype("day and night")
class DayAndNight(Effect):
    CYCLE = 60.0      # seconds for one full day
    STARS = 0.08      # part of the LEDs that are stars at night
    PARAMS = {"CYCLE": (10, 600), "STARS": (0.0, 0.3)}

    def start(self, n: int) -> None:
        self.t = self.CYCLE * 0.15  # start in the night, before the sunrise
        self.star = [self.rng.random() for _ in range(n)]
        self.twinkle = [self.rng.random() * 6.28 for _ in range(n)]

    def draw(self, f: Frame, dt: float, c: Canvas) -> None:
        n = f.led_count
        self.t = (self.t + dt) % self.CYCLE
        sun = -math.cos(2 * math.pi * self.t / self.CYCLE)  # -1 midnight, 1 noon
        base = sky(sun)
        sun_y = (n - 1) * max(0.0, sun)  # the sun goes up from LED 0
        for i in range(n):
            h = i / max(1, n - 1)  # height in the sky
            # near the horizon the sky is redder and brighter at dawn and dusk
            glow = math.exp(-h * 4) * smoothstep(-0.2, 0.0, sun) * (1 - smoothstep(0.2, 0.6, sun))
            color = mix(base, (255, 60, 0), 0.6 * glow)
            light = 0.35 + 0.65 * (1 - h) if sun < 0.4 else 1.0
            c.add(i, color, light)
            if sun > -0.1:  # the sun: a bright disc
                d = abs(i - sun_y)
                if d < 4:
                    c.add(i, mix((255, 80, 0), (255, 240, 200), smoothstep(0.0, 0.5, sun)), (1 - d / 4) ** 2)
            if sun < -0.1 and self.star[i] < self.STARS:  # stars
                tw = 0.5 + 0.5 * math.sin(self.twinkle[i] + self.t * 3)
                c.add(i, (200, 200, 255), 0.15 * tw * smoothstep(-0.1, -0.3, sun))
