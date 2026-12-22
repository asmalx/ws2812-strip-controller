"""Build and load the C++ effect engine as a shared library."""

from __future__ import annotations

import ctypes
import math
import subprocess
import sys
from dataclasses import dataclass, field
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]  # repository root
EFFECTS_SRC = ROOT / "lib" / "effects" / "src"
CAPI = Path(__file__).resolve().parents[1] / "capi.cpp"
BUILD_DIR = ROOT / "build" / "emulator"

PARAM_LOG = 1          # Param::flags in modes.h
PARAM_NOISE_SPEED = 2


@dataclass
class Param:
    """A setting of one mode (Param in modes.h)."""

    name: str
    min: int
    max: int
    standard: int  # default value
    decimals: int  # only for display: value 25 with 1 decimal shows as 2.5
    flags: int = 0  # PARAM_LOG, PARAM_NOISE_SPEED
    random_min: int = 0  # values for random variation (0, 0 = min..max)
    random_max: int = 0

    @property
    def log(self) -> bool:
        """Wide range: use a logarithmic slider."""
        return bool(self.flags & PARAM_LOG)

    def show(self, value: int) -> str:
        return f"{value / 10 ** self.decimals:.{self.decimals}f}"

    # Slider position 0..SLIDER for the value; the same scale as the device page.
    SLIDER = 1000

    def to_slider(self, value: int) -> int:
        if not self.log:
            return value
        lo = max(1, self.min)
        return round(self.SLIDER * math.log(max(lo, value) / lo) / math.log(self.max / lo))

    def from_slider(self, pos: float) -> int:
        if not self.log:
            return round(pos)
        lo = max(1, self.min)
        return round(lo * (self.max / lo) ** (pos / self.SLIDER))

    def slider_range(self) -> tuple[int, int]:
        return (0, self.SLIDER) if self.log else (self.min, self.max)


def default_params() -> list[list[int]]:
    """Default values of all mode settings: [mode][index], MAX_MODES x MAX_PARAMS."""
    out = [[0] * dll().max_params() for _ in range(dll().max_modes())]
    for m in range(dll().mode_count()):
        for i, p in enumerate(mode_params(m)):
            out[m][i] = p.standard
    return out


@dataclass
class Settings:
    """The same settings as the web page. Values are clamped by the engine."""

    color_period_sec: int = 300
    mode_period_sec: int = 6000
    variation: int = 0  # %: random mode settings when the cycle starts a mode
    modes_mask: int = field(default_factory=lambda: (1 << dll().mode_count()) - 1)  # all modes
    params: list[list[int]] = field(default_factory=lambda: default_params())  # [mode][index]


def _library_path() -> Path:
    suffix = {"darwin": ".dylib", "win32": ".dll"}.get(sys.platform, ".so")
    return BUILD_DIR / f"libeffects{suffix}"


def _sources() -> list[Path]:
    return sorted(EFFECTS_SRC.rglob("*.cpp")) + [CAPI]


def build_library(force: bool = False) -> Path:
    """Compile the engine if a source file is newer than the library."""
    lib = _library_path()
    headers = list(EFFECTS_SRC.rglob("*.h"))
    newest = max(p.stat().st_mtime for p in _sources() + headers)
    if not force and lib.exists() and lib.stat().st_mtime >= newest:
        return lib

    BUILD_DIR.mkdir(parents=True, exist_ok=True)
    cmd = ["g++", "-std=gnu++17", "-O2", "-shared", "-fPIC",
           f"-I{EFFECTS_SRC}", *map(str, _sources()), "-o", str(lib)]
    try:
        subprocess.run(cmd, check=True, capture_output=True, text=True)
    except FileNotFoundError:
        raise RuntimeError("g++ is not installed. Install a C++ compiler to use the emulator.")
    except subprocess.CalledProcessError as e:
        raise RuntimeError(f"Engine build failed:\n{e.stderr}") from e
    return lib


def _load() -> ctypes.CDLL:
    dll = ctypes.CDLL(str(build_library()))
    p, u8, u16, u32 = ctypes.c_void_p, ctypes.c_uint8, ctypes.c_uint16, ctypes.c_uint32
    i32 = ctypes.c_int32
    u8p, u16p, i32p = ctypes.POINTER(u8), ctypes.POINTER(u16), ctypes.POINTER(i32)
    signatures = {
        "anim_new": ([u8, u32, u32], p),
        "anim_free": ([p], None),
        "anim_update": ([p, u32, i32, i32, i32, i32, i32p], None),
        "anim_params": ([p, i32p], None),
        "anim_show": ([p, u8], None),
        "anim_next": ([p], None),
        "max_modes": ([], u8),
        "max_params": ([], u8),
        "mode_param": ([u8, u8, i32p], ctypes.c_char_p),
        "anim_render": ([p, u8p], None),
        "settings_clamp": ([i32, i32, i32, i32, i32p, i32p], None),
        "mode_count": ([], u8),
        "mode_name": ([u8], ctypes.c_char_p),
        "anim_mode": ([p], u8),
        "anim_hue": ([p], u16),
        "anim_rows": ([p, u16p, u16p], None),
        "hsv_to_rgb": ([u16, u8, u8, u8p], None),
    }
    for name, (args, res) in signatures.items():
        fn = getattr(dll, name)
        fn.argtypes, fn.restype = args, res
    return dll


_dll: ctypes.CDLL | None = None


def dll() -> ctypes.CDLL:
    global _dll
    if _dll is None:
        _dll = _load()
    return _dll


def _i32(v: int) -> int:
    return max(-2**31, min(2**31 - 1, int(v)))


def _params_array(params: list[list[int]]):
    flat = [_i32(v) for row in params for v in row]
    return (ctypes.c_int32 * len(flat))(*flat)


def clamp_settings(s: Settings) -> Settings:
    """Settings limited with the firmware rules, as GET /set does on the device."""
    rows, cols = dll().max_modes(), dll().max_params()
    out = (ctypes.c_int32 * (4 + rows * cols))()
    dll().settings_clamp(_i32(s.color_period_sec), _i32(s.mode_period_sec), _i32(s.variation),
                         _i32(s.modes_mask), _params_array(s.params), out)
    params = [list(out[4 + m * cols:4 + (m + 1) * cols]) for m in range(rows)]
    return Settings(out[0], out[1], out[2], out[3], params)


def mode_params(m: int) -> list[Param]:
    """The settings of mode m (Mode::params in modes.cpp)."""
    out = []
    values = (ctypes.c_int32 * 7)()
    for i in range(dll().max_params()):
        name = dll().mode_param(m, i, values)
        if name is None:
            break
        out.append(Param(name.decode(), *values))
    return out


def mode_names() -> list[str]:
    """Names of the firmware modes (MODES in modes.cpp), in mask bit order."""
    return [dll().mode_name(i).decode() for i in range(dll().mode_count())]


def hsv_to_rgb(hue: int, sat: int, val: int) -> tuple[int, int, int]:
    """The firmware's HSV conversion. hue: 0..1535, sat and val: 0..255."""
    out = (ctypes.c_uint8 * 3)()
    dll().hsv_to_rgb(hue % 1536, sat, val, out)
    return out[0], out[1], out[2]


class Engine:
    """One firmware Animation instance."""

    _handle = None  # so that __del__ works also when __init__ fails

    def __init__(self, led_count: int = 99, seed: int = 21, now_ms: int = 0):
        if not 1 <= led_count <= 255:
            raise ValueError("led_count must be 1..255")
        self.led_count = led_count
        self._dll = dll()
        self._handle = self._dll.anim_new(led_count, seed, now_ms)
        self._rgb = (ctypes.c_uint8 * (led_count * 3))()
        self._coarse = (ctypes.c_uint16 * led_count)()
        self._fine = (ctypes.c_uint16 * led_count)()

    def close(self) -> None:
        if self._handle:
            self._dll.anim_free(self._handle)
            self._handle = None

    def __del__(self):
        self.close()

    def update(self, now_ms: int, s: Settings) -> None:
        self._dll.anim_update(self._handle, now_ms & 0xFFFFFFFF, _i32(s.color_period_sec),
                              _i32(s.mode_period_sec), _i32(s.variation), _i32(s.modes_mask),
                              _params_array(s.params))

    def params(self) -> list[int]:
        """The settings that the current mode uses now (random near the user ones after a
        cycle switch when variation > 0)."""
        out = (ctypes.c_int32 * self._dll.max_params())()
        self._dll.anim_params(self._handle, out)
        return list(out)

    def next(self) -> None:
        """Start the next checked mode with random settings, like the board button."""
        self._dll.anim_next(self._handle)

    def show(self, mode: int) -> None:
        """Start a mode now, like the "show" button on the web page."""
        self._dll.anim_show(self._handle, mode)

    def render(self) -> list[tuple[int, int, int]]:
        """Advance the noise one row and return the colour of every LED."""
        self._dll.anim_render(self._handle, self._rgb)
        b = self._rgb
        return [(b[i], b[i + 1], b[i + 2]) for i in range(0, len(b), 3)]

    def rows(self) -> tuple[list[int], list[int]]:
        """Coarse and fine noise rows of the last render (0..4095)."""
        self._dll.anim_rows(self._handle, self._coarse, self._fine)
        return list(self._coarse), list(self._fine)

    @property
    def mode(self) -> int:
        return self._dll.anim_mode(self._handle)

    @property
    def hue(self) -> int:
        return self._dll.anim_hue(self._handle)
