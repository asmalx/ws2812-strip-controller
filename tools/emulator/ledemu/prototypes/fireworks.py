"""Fireworks: a rocket flies up, slows down and explodes into sparks."""

from __future__ import annotations

from dataclasses import dataclass

from ..modes import WHITE, Canvas, Effect, Frame, hsv, mix, prototype, scale

# Rocket tail, from the head back: yellow -> orange -> red -> dark.
TAIL = [(255, 200, 60), (255, 130, 20), (230, 70, 0), (160, 30, 0), (90, 10, 0), (45, 3, 0)]
BURST_HUES = [0, 120, 230, 512, 900, 1100, 1300]  # red, orange, gold, green, blue, violet, magenta


@dataclass
class Rocket:
    x: float
    direction: int   # +1 or -1
    speed: float     # LEDs per second
    decel: float     # LEDs per second^2: the rocket stops at its target
    tail: int        # 3..7 LEDs, head included


@dataclass
class Spark:
    x: float
    v: float
    age: float
    life: float
    color: tuple


@dataclass
class Flash:
    x: float
    age: float


@prototype("fireworks")
class Fireworks(Effect):
    LAUNCH_GAP = 2.2   # average seconds between rockets
    SPARKS = 12        # average sparks per burst
    SPARK_SPEED = 38   # LEDs per second, fastest spark
    DRAG = 2.2         # sparks slow down: v *= exp(-DRAG * dt)
    PARAMS = {"LAUNCH_GAP": (0.3, 8), "SPARKS": (3, 30), "SPARK_SPEED": (10, 80), "DRAG": (0.5, 6)}

    def start(self, n: int) -> None:
        self.rockets: list[Rocket] = []
        self.sparks: list[Spark] = []
        self.flashes: list[Flash] = []
        self.next_launch = 0.3

    def launch(self, n: int, theme_hue: int) -> None:
        r = self.rng
        from_start = r.random() < 0.5
        distance = r.uniform(0.35, 0.9) * n
        speed = r.uniform(45, 75)
        self.rockets.append(Rocket(x=0.0 if from_start else n - 1.0, direction=1 if from_start else -1,
                                   speed=speed, decel=speed * speed / (2 * distance),
                                   tail=r.randint(3, 7)))

    def explode(self, rocket: Rocket, theme_hue: int) -> None:
        r = self.rng
        self.flashes.append(Flash(rocket.x, 0.0))
        hue = theme_hue if r.random() < 0.3 else r.choice(BURST_HUES)
        colors = [hsv(hue, 230)]
        if r.random() < 0.35:  # two-colour burst
            colors.append(hsv(hue + 768, 230))
        for _ in range(max(1, round(self.SPARKS * r.uniform(0.6, 1.4)))):
            v = r.uniform(0.15, 1.0) * self.SPARK_SPEED * r.choice((-1, 1))
            self.sparks.append(Spark(rocket.x, v, 0.0, r.uniform(0.9, 2.2), r.choice(colors)))

    def draw(self, f: Frame, dt: float, c: Canvas) -> None:
        r = self.rng
        self.next_launch -= dt
        if self.next_launch <= 0 and len(self.rockets) < 2:
            self.launch(f.led_count, f.hue)
            self.next_launch = self.LAUNCH_GAP * r.uniform(0.4, 1.6)

        for rocket in list(self.rockets):
            rocket.speed -= rocket.decel * dt
            rocket.x += rocket.direction * rocket.speed * dt
            if rocket.speed <= 5:
                self.rockets.remove(rocket)
                self.explode(rocket, f.hue)
                continue
            c.add_at(rocket.x, (255, 255, 230))  # white head
            for k in range(1, rocket.tail):
                color = TAIL[min(len(TAIL) - 1, (k - 1) * len(TAIL) // (rocket.tail - 1))]
                c.add_at(rocket.x - rocket.direction * k, color, r.uniform(0.5, 1.0))

        for flash in list(self.flashes):
            flash.age += dt
            if flash.age > 0.3:
                self.flashes.remove(flash)
                continue
            k = (1 - flash.age / 0.3) ** 2
            for i in range(int(flash.x) - 4, int(flash.x) + 6):
                c.add(i, WHITE, k * max(0.0, 1 - abs(i - flash.x) / 4.5))

        for s in list(self.sparks):
            s.age += dt
            if s.age > s.life:
                self.sparks.remove(s)
                continue
            s.v *= 2.718 ** (-self.DRAG * dt)
            s.x += s.v * dt
            t = s.age / s.life
            color = mix(WHITE, s.color, min(1.0, s.age / 0.15))  # white flash, then colour
            k = (1 - t) ** 1.5
            if t > 0.45:  # crackle: random flicker and white glitter at the end
                roll = r.random()
                if roll < 0.35:
                    k *= 0.1
                elif roll < 0.42:
                    color = WHITE
            c.add_at(s.x, color, k)
            c.add_at(s.x - (1 if s.v > 0 else -1), scale(color, 0.3), k)  # short trail
