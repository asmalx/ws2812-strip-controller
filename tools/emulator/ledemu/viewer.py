"""Live window: the strip, as it looks on the wall."""

from __future__ import annotations

import dataclasses
import math
import time
import tkinter as tk
from tkinter import ttk

from .engine import mode_names
from .modes import PROTOTYPES
from .simulation import Simulation

LED_PX = 10   # size of one LED on screen
GAP_PX = 2    # space between two LEDs
TICK_MS = 16  # screen refresh (about 60 Hz)
FIRMWARE = "firmware modes"
SPEED_MAX = 5000  # the same log scale as the slider on the device page


def slider_to_speed(pos: float) -> int:
    return round(SPEED_MAX ** (pos / 1000))


def speed_to_slider(speed: int) -> int:
    return round(1000 * math.log(speed) / math.log(SPEED_MAX))


def _hex(c: tuple[int, int, int]) -> str:
    return "#%02x%02x%02x" % c


class Viewer:
    def __init__(self, root: tk.Tk, sim: Simulation):
        self.root, self.sim = root, sim
        self.mode_names = mode_names()
        self.paused = False
        self._last_tick = time.monotonic()
        root.title("WS2812 effect emulator")

        cell = LED_PX + GAP_PX
        self.canvas = tk.Canvas(root, width=sim.engine.led_count * cell + GAP_PX,
                                height=cell + GAP_PX, bg="#101010", highlightthickness=0)
        self.leds = [self.canvas.create_oval(GAP_PX + i * cell, GAP_PX,
                                             GAP_PX + i * cell + LED_PX, GAP_PX + LED_PX,
                                             fill="black", width=0)
                     for i in range(sim.engine.led_count)]
        self.canvas.pack(padx=8, pady=8)

        self._build_controls()
        self.status = ttk.Label(root, font=("TkFixedFont", 10))
        self.status.pack(anchor="w", padx=8, pady=(0, 8))
        root.bind("<space>", lambda _e: self.toggle_pause())
        self.show_settings()
        root.after(TICK_MS, self.tick)

    # ---- controls -------------------------------------------------------
    def _build_controls(self) -> None:
        s = self.sim.settings
        box = ttk.Frame(self.root)
        box.pack(fill="x", padx=8)
        self.vars = {
            "speed": tk.IntVar(value=speed_to_slider(s.speed)),
            "color_period_sec": tk.IntVar(value=s.color_period_sec),
            "mode_period_sec": tk.IntVar(value=s.mode_period_sec),
            "time_scale": tk.DoubleVar(value=1.0),
        }
        sliders = [
            ("Speed (rows/s)", "speed", 0, 1000),
            ("Color change time (s)", "color_period_sec", 1, 1800),
            ("Mode time (s)", "mode_period_sec", 1, 3600),
            ("Time scale (x)", "time_scale", 0.1, 50),
        ]
        self.speed_text = tk.StringVar()
        for row, (label, key, lo, hi) in enumerate(sliders):
            ttk.Label(box, text=label).grid(row=row, column=0, sticky="w")
            ttk.Scale(box, from_=lo, to=hi, variable=self.vars[key], length=320,
                      command=lambda _v: self.apply()).grid(row=row, column=1, sticky="we")
            value = self.speed_text if key == "speed" else self.vars[key]
            ttk.Label(box, textvariable=value, width=6).grid(row=row, column=2)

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
        self.source.trace_add("write", lambda *_: (self.apply(), self.show_params()))
        ttk.Button(modes, text="Pause / run (space)", command=self.toggle_pause).pack(side="left", padx=8)

        self.params_box = ttk.Frame(self.root)  # sliders of the selected prototype (PARAMS)
        self.params_box.pack(fill="x", padx=8)

    def show_params(self) -> None:
        """Make one slider for each entry in PARAMS of the selected prototype."""
        for widget in self.params_box.winfo_children():
            widget.destroy()
        proto = PROTOTYPES.get(self.source.get())
        for row, (name, (lo, hi)) in enumerate(getattr(proto, "PARAMS", {}).items()):
            is_int = isinstance(getattr(proto, name), int)
            var = (tk.IntVar if is_int else tk.DoubleVar)(value=getattr(proto, name))

            def changed(_value, name=name, var=var, is_int=is_int) -> None:
                value = float(var.get())
                setattr(proto, name, round(value) if is_int else round(value, 3))
                var.set(getattr(proto, name))

            ttk.Label(self.params_box, text=name.lower().replace("_", " ")).grid(row=row, column=0, sticky="w")
            ttk.Scale(self.params_box, from_=lo, to=hi, variable=var, length=320,
                      command=changed).grid(row=row, column=1, sticky="we")
            ttk.Label(self.params_box, textvariable=var, width=6).grid(row=row, column=2)

    def show_settings(self) -> None:
        """Move the controls to the current settings (they can change from the web page)."""
        s = self.sim.settings
        self.vars["speed"].set(speed_to_slider(s.speed))
        self.vars["color_period_sec"].set(s.color_period_sec)
        self.vars["mode_period_sec"].set(s.mode_period_sec)
        for i, var in enumerate(self.mode_vars):
            var.set(bool(s.modes_mask & (1 << i)))
        self.speed_text.set(f"{s.speed / 100:.2f}")
        self._shown = dataclasses.replace(s)

    def apply(self) -> None:
        s = self.sim.settings
        pos = round(float(self.vars["speed"].get()))
        if pos != speed_to_slider(s.speed):  # keep the exact value if the slider did not move
            s.speed = slider_to_speed(pos)
        self.speed_text.set(f"{s.speed / 100:.2f}")
        s.color_period_sec = int(float(self.vars["color_period_sec"].get()))
        s.mode_period_sec = int(float(self.vars["mode_period_sec"].get()))
        mask = sum(1 << i for i, v in enumerate(self.mode_vars) if v.get())
        s.modes_mask = mask or 1
        source = self.source.get()
        self.sim.prototype = None if source == FIRMWARE else source
        self._shown = dataclasses.replace(s)

    def toggle_pause(self) -> None:
        self.paused = not self.paused

    # ---- animation ------------------------------------------------------
    def tick(self) -> None:
        now = time.monotonic()
        dt_ms = (now - self._last_tick) * 1000.0
        self._last_tick = now
        if not self.paused:
            frames = self.sim.advance(dt_ms * float(self.vars["time_scale"].get()))
            if frames:  # show only the newest frame; older ones were too fast for the screen
                for item, c in zip(self.leds, frames[-1]):
                    self.canvas.itemconfigure(item, fill=_hex(c))
        if self.sim.settings != self._shown:
            self.show_settings()
        self.update_status()
        self.root.after(TICK_MS, self.tick)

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
