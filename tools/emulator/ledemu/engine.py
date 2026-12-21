"""Build and load the C++ effect engine as a shared library."""

from __future__ import annotations

import ctypes
import subprocess
import sys
from dataclasses import dataclass
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]  # repository root
EFFECTS_SRC = ROOT / "lib" / "effects" / "src"
CAPI = Path(__file__).resolve().parents[1] / "capi.cpp"
BUILD_DIR = ROOT / "build" / "emulator"

@dataclass
class Settings:
    """The same settings as the web page. Values are clamped by the engine."""

    speed: int = 500  # noise movement in 1/100 rows per second (1..5000)
    color_period_sec: int = 6
    mode_period_sec: int = 10
    modes_mask: int = 0b001


def _library_path() -> Path:
    suffix = {"darwin": ".dylib", "win32": ".dll"}.get(sys.platform, ".so")
    return BUILD_DIR / f"libeffects{suffix}"


def _sources() -> list[Path]:
    return sorted(EFFECTS_SRC.glob("*.cpp")) + [CAPI]


def build_library(force: bool = False) -> Path:
    """Compile the engine if a source file is newer than the library."""
    lib = _library_path()
    headers = list(EFFECTS_SRC.glob("*.h"))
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
    u8p, u16p = ctypes.POINTER(u8), ctypes.POINTER(u16)
    signatures = {
        "anim_new": ([u8, u32, u32], p),
        "anim_free": ([p], None),
        "anim_update": ([p, u32, u16, u16, u16, u8], None),
        "anim_render": ([p, u8p], None),
        "settings_clamp": ([ctypes.c_int32] * 4 + [u16p], None),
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


def clamp_settings(speed: int, color_period_sec: int, mode_period_sec: int,
                   modes_mask: int) -> Settings:
    """Settings limited with the firmware rules, as GET /set does on the device."""
    def i32(v: int) -> int:
        return max(-2**31, min(2**31 - 1, v))

    out = (ctypes.c_uint16 * 4)()
    dll().settings_clamp(i32(speed), i32(color_period_sec), i32(mode_period_sec),
                         i32(modes_mask), out)
    return Settings(*out)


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
        self._dll.anim_update(self._handle, now_ms & 0xFFFFFFFF, s.speed,
                              s.color_period_sec, s.mode_period_sec, s.modes_mask)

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
