"""Emulator tests. Run from tools/emulator: python -m unittest -v"""

import struct
import tempfile
import unittest
import zlib
from pathlib import Path

from ledemu import PROTOTYPES, Engine, Frame, Settings, mode_names
from ledemu.engine import hsv_to_rgb
from ledemu.png import write_png
from ledemu.simulation import Simulation

# The same checksums as test_render_regression in test/test_animation.
FIRMWARE_HASHES = [0x2E2C30DE, 0x08CF832A, 0xEC0A5660]


def render_hash(mode: int) -> int:
    engine = Engine(99, 21, 0)
    settings = Settings(modes_mask=1 << mode, mode_period_sec=3600)
    h = 2166136261
    for frame in range(500):
        engine.update(frame * 200, settings)
        for pixel in engine.render():
            for byte in pixel:
                h = ((h ^ byte) * 16777619) & 0xFFFFFFFF
    return h


class EngineTest(unittest.TestCase):
    def test_matches_firmware_checksums(self):
        for mode, expected in enumerate(FIRMWARE_HASHES):
            with self.subTest(mode=mode_names()[mode]):
                self.assertEqual(hex(expected), hex(render_hash(mode)))

    def test_rows_and_state(self):
        engine = Engine(50, 3, 0)
        engine.update(0, Settings())
        colors = engine.render()
        coarse, fine = engine.rows()
        self.assertEqual(50, len(colors))
        self.assertEqual(50, len(coarse))
        self.assertTrue(all(0 <= v <= 4095 for v in coarse + fine))
        self.assertIn(engine.mode, range(len(mode_names())))
        self.assertIn(engine.hue, range(1536))

    def test_mode_names_come_from_the_firmware(self):
        self.assertEqual(["cloud", "bicolor", "saturation"], mode_names()[:3])

    def test_led_count_is_checked(self):
        with self.assertRaises(ValueError):
            Engine(0)
        with self.assertRaises(ValueError):
            Engine(256)

    def test_hsv_to_rgb(self):
        self.assertEqual((255, 0, 0), hsv_to_rgb(0, 255, 255))
        self.assertEqual((0, 0, 255), hsv_to_rgb(1024, 255, 255))
        self.assertEqual((255, 0, 0), hsv_to_rgb(1536, 255, 255))  # wraps
        self.assertEqual((9, 9, 9), hsv_to_rgb(700, 0, 9))


class SimulationTest(unittest.TestCase):
    def test_frame_rate(self):
        sim = Simulation(10)
        sim.settings.frame_rate_hz = 30
        frames = sim.advance(1000)  # frames at t = 0, 33.3, ..., 1000
        self.assertEqual(31, len(frames))
        self.assertEqual(20, len(sim.advance(666.7)))

    def test_every_prototype_returns_valid_colors(self):
        for name in PROTOTYPES:
            with self.subTest(prototype=name):
                sim = Simulation(40)
                sim.prototype = name
                for colors in sim.advance(2000):
                    self.assertEqual(40, len(colors))
                    for pixel in colors:
                        self.assertTrue(all(0 <= c <= 255 for c in pixel))

    def test_wrong_prototype_length_is_reported(self):
        PROTOTYPES["_broken"] = lambda f: [(0, 0, 0)]
        try:
            sim = Simulation(5)
            sim.prototype = "_broken"
            with self.assertRaises(ValueError):
                sim.step()
        finally:
            del PROTOTYPES["_broken"]

    def test_prototype_gets_firmware_inputs(self):
        seen: list[Frame] = []
        PROTOTYPES["_spy"] = lambda f: seen.append(f) or [(0, 0, 0)] * f.led_count
        try:
            sim = Simulation(12)
            sim.prototype = "_spy"
            sim.step()
            f = seen[0]
            self.assertEqual(12, len(f.coarse))
            self.assertEqual(sim.engine.hue, f.hue)
        finally:
            del PROTOTYPES["_spy"]


class PngTest(unittest.TestCase):
    def test_png_is_valid(self):
        rows = [[(255, 0, 0), (0, 255, 0)], [(0, 0, 255), (1, 2, 3)]]
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / "x.png"
            write_png(path, rows, scale_x=3, scale_y=2)
            data = path.read_bytes()
        self.assertEqual(b"\x89PNG\r\n\x1a\n", data[:8])
        width, height = struct.unpack(">II", data[16:24])
        self.assertEqual((6, 4), (width, height))
        idat_len = struct.unpack(">I", data[33:37])[0]
        raw = zlib.decompress(data[41:41 + idat_len])
        self.assertEqual(4 * (1 + 6 * 3), len(raw))
        self.assertEqual(bytes((0, 255, 0, 0)), raw[:4])  # filter byte, then red

    def test_empty_rows_rejected(self):
        with self.assertRaises(ValueError):
            write_png("unused.png", [])


if __name__ == "__main__":
    unittest.main()
