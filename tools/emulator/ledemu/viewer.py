"""Live window: the strip, as it looks on the wall."""

from __future__ import annotations

import copy
import math
import time
import tkinter as tk
from tkinter import ttk

from .engine import mode_names, mode_params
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

        modes = ttk.LabelFrame(box, text="Modes in the cycle")
        modes.grid(row=len(sliders), column=0, columnspan=3, sticky="we", pady=4)
        self.mode_vars = []
        for i, name in enumerate(self.mode_names):
            var = tk.BooleanVar(value=bool(s.modes_mask & (1 << i)))
            ttk.Checkbutton(modes, text=f"{i + 1}: {name}", variable=var,
                            command=self.apply).grid(row=i // 5, column=i % 5, sticky="w", padx=2)
            self.mode_vars.append(var)

        row = ttk.Frame(box)
        row.grid(row=len(sliders) + 1, column=0, columnspan=3, sticky="w", pady=4)
        self.show_now = tk.StringVar()
        ttk.Label(row, text="Show now:").pack(side="left")
        show = ttk.Combobox(row, textvariable=self.show_now, state="readonly", width=16,
                            values=self.mode_names)
        show.pack(side="left")
        show.bind("<<ComboboxSelected>>", lambda _e: self.show_mode(self.mode_names.index(self.show_now.get())))
        self.source = tk.StringVar(value=FIRMWARE)
        ttk.Label(row, text="   Source:").pack(side="left")
        ttk.Combobox(row, textvariable=self.source, state="readonly", width=20,
                     values=[FIRMWARE, *PROTOTYPES]).pack(side="left")
        self.source.trace_add("write", lambda *_: (self.apply(), self.show_params()))
        ttk.Button(row, text="Pause / run (space)", command=self.toggle_pause).pack(side="left", padx=8)

        # Settings of the mode on the strip (or of the selected prototype).
        self.params_box = ttk.LabelFrame(self.root, text="Mode settings")
        self.params_box.pack(fill="x", padx=8, pady=4)
        self._params_for = None

    def show_mode(self, mode: int) -> None:
        """Like the "Show" button on the web page: start the mode now and check it."""
        self.mode_vars[mode].set(True)
        self.apply()
        self.sim.show_request = mode

    def show_params(self) -> None:
        """Make one slider for each setting of the current mode or prototype."""
        for widget in self.params_box.winfo_children():
            widget.destroy()
        proto = PROTOTYPES.get(self.source.get())
        if proto is None:
            self._params_for = self.sim.engine.mode
            self.show_mode_params(self._params_for)
            return
        self._params_for = self.source.get()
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

    def show_mode_params(self, mode: int) -> None:
        """Sliders for the settings of a firmware mode (Mode::params in modes.cpp)."""
        params = mode_params(mode)
        if not params:
            ttk.Label(self.params_box, text=f"{self.mode_names[mode]}: no settings").grid(row=0, column=0)
        for i, p in enumerate(params):
            var = tk.IntVar(value=self.sim.settings.params[mode][i])
            text = tk.StringVar()

            def changed(_value=None, i=i, p=p, var=var, text=text) -> None:
                value = round(float(var.get()))
                var.set(value)
                self.sim.settings.params[mode][i] = value
                self._shown = copy.deepcopy(self.sim.settings)
                text.set(f"{value / 10 ** p.decimals:.{p.decimals}f}")

            changed()
            ttk.Label(self.params_box, text=f"{self.mode_names[mode]}: {p.name}").grid(row=i, column=0, sticky="w")
            ttk.Scale(self.params_box, from_=p.min, to=p.max, variable=var, length=320,
                      command=changed).grid(row=i, column=1, sticky="we")
            ttk.Label(self.params_box, textvariable=text, width=6).grid(row=i, column=2)

    def show_settings(self) -> None:
        """Move the controls to the current settings (they can change from the web page)."""
        s = self.sim.settings
        self.vars["speed"].set(speed_to_slider(s.speed))
        self.vars["color_period_sec"].set(s.color_period_sec)
        self.vars["mode_period_sec"].set(s.mode_period_sec)
        for i, var in enumerate(self.mode_vars):
            var.set(bool(s.modes_mask & (1 << i)))
        self.speed_text.set(f"{s.speed / 100:.2f}")
        self._shown = copy.deepcopy(s)
        self.show_params()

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
        self._shown = copy.deepcopy(s)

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
        if self.sim.settings != self._shown:  # changed from the web page
            self.show_settings()
        elif self.sim.prototype is None and self.sim.engine.mode != self._params_for:
            self.show_params()  # the cycle moved to another mode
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
