"""Command line: python -m ledemu [view|export] ...  (run from tools/emulator)."""

from __future__ import annotations

import argparse

from .engine import mode_names
from .modes import PROTOTYPES
from .apng import MAX_FPS, strip_image, write_apng
from .simulation import Simulation


def _parse(names: list[str]) -> argparse.Namespace:
    p = argparse.ArgumentParser(prog="ledemu", description="WS2812 effect emulator")
    p.add_argument("--leds", type=int, default=99, help="number of LEDs (1..255)")
    p.add_argument("--seed", type=int, default=21, help="random seed (the firmware uses 21)")
    p.add_argument("--fps", type=int, default=30, help="frame rate, 5..255")
    p.add_argument("--color-period", type=int, default=6, help="colour change time, seconds")
    p.add_argument("--mode-period", type=int, default=10, help="time per mode, seconds")
    p.add_argument("--modes", default="cloud",
                   help="firmware modes to cycle, comma separated: " + ",".join(names))
    p.add_argument("--prototype", choices=sorted(PROTOTYPES), help="use a Python prototype mode")
    sub = p.add_subparsers(dest="command")
    sub.add_parser("view", help="open the live window (default)")
    e = sub.add_parser("export", help="save an animation of the strip (animated PNG)")
    e.add_argument("--seconds", type=float, default=10, help="length of the animation")
    e.add_argument("--out", default="effect.png", help="output file")
    e.add_argument("--led-px", type=int, default=8, help="LED size in pixels")
    return p.parse_args()


def export(sim: Simulation, seconds: float, out: str, led_px: int) -> int:
    """Save the strip as an animated PNG that plays in real time. Returns the frame count."""
    fps = sim.settings.frame_rate_hz
    every = -(-fps // MAX_FPS)  # keep every n-th frame, so that the file plays at <= MAX_FPS
    frames = sim.advance(seconds * 1000)[::every]
    write_apng(out, [strip_image(colors, led_px) for colors in frames],
               delay_ms=round(1000 * every / fps))
    return len(frames)


def main() -> None:
    names = mode_names()
    args = _parse(names)
    sim = Simulation(args.leds, args.seed)
    s = sim.settings
    s.frame_rate_hz = args.fps
    s.color_period_sec = args.color_period
    s.mode_period_sec = args.mode_period
    try:
        s.modes_mask = sum(1 << names.index(m.strip()) for m in args.modes.split(","))
    except ValueError:
        raise SystemExit(f"unknown mode in --modes; use: {', '.join(names)}")
    sim.prototype = args.prototype

    if args.command == "export":
        count = export(sim, args.seconds, args.out, args.led_px)
        print(f"{count} frames -> {args.out}")
    else:
        from .viewer import run  # tkinter only when needed
        run(sim)


if __name__ == "__main__":
    main()
