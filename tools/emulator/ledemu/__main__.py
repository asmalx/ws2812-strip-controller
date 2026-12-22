"""Command line: python -m ledemu [view|export] ...  (run from tools/emulator)."""

from __future__ import annotations

import argparse

from .engine import PARAM_NOISE_SPEED, mode_names, mode_params
from .modes import PROTOTYPES
from .apng import strip_image, write_apng
from .simulation import FRAME_RATE_HZ, Simulation


def _parse(names: list[str]) -> argparse.Namespace:
    p = argparse.ArgumentParser(prog="ledemu", description="WS2812 effect emulator")
    p.add_argument("--leds", type=int, default=99, help="number of LEDs (1..255)")
    p.add_argument("--seed", type=int, default=21, help="random seed (the firmware uses 21)")
    p.add_argument("--speed", type=float, default=5, help="noise movement of the modes with a speed setting, rows per second (0.01..50)")
    p.add_argument("--color-period", type=int, default=300, help="colour change time, seconds")
    p.add_argument("--mode-period", type=int, default=6000, help="time per mode, seconds")
    p.add_argument("--modes", default=None,
                   help="firmware modes to cycle, comma separated (default: all): " + ",".join(names))
    p.add_argument("--prototype", choices=sorted(PROTOTYPES), help="use a Python prototype mode")
    p.add_argument("--web", type=int, nargs="?", const=8000, metavar="PORT",
                   help="also serve the device settings page on http://127.0.0.1:PORT (default 8000)")
    sub = p.add_subparsers(dest="command")
    sub.add_parser("view", help="open the live window (default)")
    e = sub.add_parser("export", help="save an animation of the strip (animated PNG)")
    e.add_argument("--seconds", type=float, default=10, help="length of the animation")
    e.add_argument("--out", default="effect.png", help="output file")
    e.add_argument("--led-px", type=int, default=8, help="LED size in pixels")
    e.add_argument("--fps", type=int, default=25, help=f"frames per second in the file (max {FRAME_RATE_HZ})")
    return p.parse_args()


def export(sim: Simulation, seconds: float, out: str, led_px: int, fps: int = 25) -> int:
    """Save the strip as an animated PNG that plays in real time. Returns the frame count."""
    every = max(1, round(FRAME_RATE_HZ / fps))  # keep every n-th simulated frame
    frames = sim.advance(seconds * 1000)[::every]
    write_apng(out, [strip_image(colors, led_px) for colors in frames],
               delay_ms=1000 * every // FRAME_RATE_HZ)
    return len(frames)


def main() -> None:
    names = mode_names()
    args = _parse(names)
    sim = Simulation(args.leds, args.seed)
    s = sim.settings
    for m in range(len(names)):  # --speed sets every noise speed setting
        for i, p in enumerate(mode_params(m)):
            if p.flags & PARAM_NOISE_SPEED:
                s.params[m][i] = round(args.speed * 100)
    s.color_period_sec = args.color_period
    s.mode_period_sec = args.mode_period
    if args.modes:  # otherwise all modes, like the firmware
        try:
            s.modes_mask = sum(1 << names.index(m.strip()) for m in args.modes.split(","))
        except ValueError:
            raise SystemExit(f"unknown mode in --modes; use: {', '.join(names)}")
    sim.prototype = args.prototype

    if args.command == "export":
        count = export(sim, args.seconds, args.out, args.led_px, args.fps)
        print(f"{count} frames -> {args.out}")
    else:
        from .viewer import run  # tkinter only when needed
        if args.web:
            from .web import serve
            serve(sim, args.web)
            print(f"Device settings page: http://127.0.0.1:{args.web}/")
        run(sim)


if __name__ == "__main__":
    main()
