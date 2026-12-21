"""Live window: the strip at the bottom, its history (one row per frame) above."""

from __future__ import annotations

import time
import tkinter as tk
from tkinter import ttk

from .engine import mode_names
from .modes import PROTOTYPES
from .simulation import Simulation

LED_PX = 8          # width of one LED on screen
HISTORY_ROWS = 300  # frames kept in the history view
TICK_MS = 16        # screen refresh (about 60 Hz)
FIRMWARE = "firmware modes"


def _hex(c: tuple[int, int, int]) -> str:
    return "#%02x%02x%02x" % c


class Viewer:
    def __init__(self, root: tk.Tk, sim: Simulation):
        self.root, self.sim = root, sim
        self.mode_names = mode_names()
        self.width = sim.engine.led_count * LED_PX
        self.paused = False
        self._last_tick = time.monotonic()
        root.title("WS2812 effect emulator")

        self.history = tk.PhotoImage(width=self.width, height=HISTORY_ROWS)
        self.history.put("#000000", to=(0, 0, self.width, HISTORY_ROWS))
        canvas = tk.Canvas(root, width=self.width, height=HISTORY_ROWS + 30,
                           bg="black", highlightthickness=0)
        canvas.create_image(0, 0, image=self.history, anchor="nw")
        self.leds = [canvas.create_rectangle(i * LED_PX, HISTORY_ROWS + 6, (i + 1) * LED_PX - 1,
                                             HISTORY_ROWS + 26, fill="black", width=0)
                     for i in range(sim.engine.led_count)]
        canvas.pack(padx=8, pady=8)
        self.canvas = canvas

        self._build_controls()
        self.status = ttk.Label(root, font=("TkFixedFont", 10))
        self.status.pack(anchor="w", padx=8, pady=(0, 8))
        root.bind("<space>", lambda _e: self.toggle_pause())
        root.after(TICK_MS, self.tick)

    # ---- controls -------------------------------------------------------
    def _build_controls(self) -> None:
        s = self.sim.settings
        box = ttk.Frame(self.root)
        box.pack(fill="x", padx=8)
        self.vars = {
            "frame_rate_hz": tk.IntVar(value=s.frame_rate_hz),
            "color_period_sec": tk.IntVar(value=s.color_period_sec),
            "mode_period_sec": tk.IntVar(value=s.mode_period_sec),
            "time_scale": tk.DoubleVar(value=1.0),
        }
        sliders = [
            ("Speed (frames/s)", "frame_rate_hz", 5, 255),
            ("Color change time (s)", "color_period_sec", 1, 1800),
            ("Mode time (s)", "mode_period_sec", 1, 3600),
            ("Time scale (x)", "time_scale", 0.1, 50),
        ]
        for row, (label, key, lo, hi) in enumerate(sliders):
            ttk.Label(box, text=label).grid(row=row, column=0, sticky="w")
            ttk.Scale(box, from_=lo, to=hi, variable=self.vars[key], length=320,
                      command=lambda _v: self.apply()).grid(row=row, column=1, sticky="we")
            ttk.Label(box, textvariable=self.vars[key], width=6).grid(row=row, column=2)

        modes = ttk.Frame(box)
        modes.grid(row=len(sliders), column=0, columnspan=3, sticky="w", pady=4)
        self.mode_vars = []
        for i, name in enumerate(self.mode_names):
            var = tk.BooleanVar(value=bool(s.modes_mask & (1 << i)))
            ttk.Checkbutton(modes, text=f"{i + 1}: {name}", variable=var,
                            command=self.apply).pack(side="left")
            self.mode_vars.append(var)

        self.source = tk.StringVar(value=FIRMWARE)
        ttk.Label(modes, text="   Mode:").pack(side="left")
        ttk.Combobox(modes, textvariable=self.source, state="readonly", width=20,
                     values=[FIRMWARE, *PROTOTYPES]).pack(side="left")
        self.source.trace_add("write", lambda *_: self.apply())
        ttk.Button(modes, text="Pause / run (space)", command=self.toggle_pause).pack(side="left", padx=8)

    def apply(self) -> None:
        s = self.sim.settings
        s.frame_rate_hz = int(float(self.vars["frame_rate_hz"].get()))
        s.color_period_sec = int(float(self.vars["color_period_sec"].get()))
        s.mode_period_sec = int(float(self.vars["mode_period_sec"].get()))
        mask = sum(1 << i for i, v in enumerate(self.mode_vars) if v.get())
        s.modes_mask = mask or 1
        source = self.source.get()
        self.sim.prototype = None if source == FIRMWARE else source

    def toggle_pause(self) -> None:
        self.paused = not self.paused

    # ---- animation ------------------------------------------------------
    def tick(self) -> None:
        now = time.monotonic()
        dt_ms = (now - self._last_tick) * 1000.0
        self._last_tick = now
        if not self.paused:
            scale = float(self.vars["time_scale"].get())
            frames = self.sim.advance(dt_ms * scale)
            for colors in frames[-HISTORY_ROWS:]:
                self.push_history(colors)
            if frames:
                for item, c in zip(self.leds, frames[-1]):
                    self.canvas.itemconfigure(item, fill=_hex(c))
        self.update_status()
        self.root.after(TICK_MS, self.tick)

    def push_history(self, colors: list[tuple[int, int, int]]) -> None:
        # Move the history up one row, then draw the new frame at the bottom.
        self.history.tk.call(self.history, "copy", self.history,
                             "-from", 0, 1, self.width, HISTORY_ROWS, "-to", 0, 0)
        row = "{" + " ".join(_hex(c) for c in colors for _ in range(LED_PX)) + "}"
        self.history.put(row, to=(0, HISTORY_ROWS - 1))

    def update_status(self) -> None:
        sim = self.sim
        mode = sim.prototype or self.mode_names[sim.engine.mode]
        state = "paused" if self.paused else "running"
        self.status.configure(text=f"t={sim.time_ms / 1000:8.1f}s  frame={sim.frames:7d}  "
                                   f"mode={mode:<18} hue={sim.engine.hue:4d}  {state}")


def run(sim: Simulation) -> None:
    root = tk.Tk()
    Viewer(root, sim)
    root.mainloop()
