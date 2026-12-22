"""Emulator tests. Run from tools/emulator: python -m unittest -v"""

import json
import struct
import tempfile
import unittest
import urllib.request
import zlib
from pathlib import Path

from ledemu import PROTOTYPES, Engine, Frame, Settings, mode_names
from ledemu.engine import hsv_to_rgb, mode_params
from ledemu.__main__ import export
from ledemu.apng import strip_image, write_apng
from ledemu.simulation import Simulation
from ledemu.web import apply_query, device_page, serve, state_json

# The same checksums as test_render_regression in test/test_animation.
# (mode, settings changes {index: value}, checksum), the same as test_render_regression.
FIRMWARE_HASHES = [
    (0, {}, 0xE40E31E0),            # clouds
    (1, {}, 0x9708DE8E),            # bicolor
    (0, {1: 0, 2: 100}, 0xFF47B8E7),  # clouds as the old "saturation" mode
]


def render_hash(mode: int, changes: dict[int, int]) -> int:
    engine = Engine(99, 21, 0)
    settings = Settings(modes_mask=1 << mode, mode_period_sec=3600, color_period_sec=6)
    for index, value in changes.items():
        settings.params[mode][index] = value
    h = 2166136261
    for frame in range(500):
        engine.update(frame * 200, settings)
        for pixel in engine.render():
            for byte in pixel:
                h = ((h ^ byte) * 16777619) & 0xFFFFFFFF
    return h


class EngineTest(unittest.TestCase):
    def test_matches_firmware_checksums(self):
        for mode, changes, expected in FIRMWARE_HASHES:
            with self.subTest(mode=mode_names()[mode], changes=changes):
                self.assertEqual(hex(expected), hex(render_hash(mode, changes)))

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
        self.assertEqual(["clouds", "bicolor", "fireworks"], mode_names()[:3])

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
        frames = sim.advance(1000)  # 50 fps: frames at t = 0, 20, ..., 1000
        self.assertEqual(51, len(frames))
        self.assertEqual(33, len(sim.advance(666.7)))  # 1020 .. 1660

    def test_every_prototype_returns_valid_colors(self):
        for name in PROTOTYPES:
            with self.subTest(prototype=name):
                sim = Simulation(40)
                sim.prototype = name
                for colors in sim.advance(2000):
                    self.assertEqual(40, len(colors))
                    for pixel in colors:
                        self.assertTrue(all(0 <= c <= 255 for c in pixel))

    def test_prototype_params_work_at_their_limits(self):
        for name, proto in PROTOTYPES.items():
            for param, (lo, hi) in getattr(proto, "PARAMS", {}).items():
                default = getattr(proto, param)
                with self.subTest(prototype=name, param=param):
                    self.assertTrue(lo <= default <= hi)
                    try:
                        for value in (lo, hi):
                            setattr(proto, param, type(default)(value))
                            sim = Simulation(30)
                            sim.prototype = name
                            for colors in sim.advance(1500):
                                self.assertEqual(30, len(colors))
                    finally:
                        setattr(proto, param, default)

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


def png_chunks(data: bytes) -> list[tuple[bytes, bytes]]:
    """Split a PNG file into (type, data) chunks and check each CRC."""
    assert data[:8] == b"\x89PNG\r\n\x1a\n"
    chunks, pos = [], 8
    while pos < len(data):
        length, kind = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + length]
        crc = struct.unpack(">I", data[pos + 8 + length:pos + 12 + length])[0]
        assert crc == zlib.crc32(kind + body), kind
        chunks.append((kind, body))
        pos += 12 + length
    return chunks


class ApngTest(unittest.TestCase):
    def test_strip_image(self):
        lines = strip_image([(255, 0, 0), (0, 0, 255)], led_px=4, gap=2)
        self.assertEqual(6, len(lines))                    # one cell high
        self.assertEqual(2 * 6 * 3, len(lines[0]))         # two cells wide, RGB
        self.assertEqual(bytes((255, 0, 0)), lines[1][3:6])   # inside the first LED
        self.assertEqual(bytes((0, 0, 255)), lines[1][21:24])  # inside the second LED
        self.assertEqual(bytes((16, 16, 16)), lines[5][0:3])  # gap

    def test_apng_structure(self):
        frames = [strip_image([(i, i, i)] * 3, led_px=2, gap=1) for i in range(4)]
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / "x.png"
            write_apng(path, frames, delay_ms=50)
            chunks = png_chunks(path.read_bytes())
        kinds = [k for k, _ in chunks]
        self.assertEqual([b"IHDR", b"acTL", b"fcTL", b"IDAT"] + [b"fcTL", b"fdAT"] * 3 + [b"IEND"], kinds)
        self.assertEqual((9, 3), struct.unpack(">II", chunks[0][1][:8]))   # width, height
        self.assertEqual((4, 0), struct.unpack(">II", chunks[1][1]))       # 4 frames, loop forever
        seqs = [struct.unpack(">I", body[:4])[0] for k, body in chunks if k in (b"fcTL", b"fdAT")]
        self.assertEqual(list(range(7)), seqs)
        delay = struct.unpack(">HH", chunks[2][1][20:24])
        self.assertEqual((50, 1000), delay)
        last = zlib.decompress(chunks[-2][1][4:])
        self.assertEqual(bytes((0, 3, 3, 3)), last[:4])  # filter byte, then the LED colour

    def test_no_frames_rejected(self):
        with self.assertRaises(ValueError):
            write_apng("unused.png", [], 40)

    def test_export_frame_rate(self):
        sim = Simulation(5)
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / "x.png"
            export(sim, 1, str(path), led_px=2, fps=25)
            chunks = png_chunks(path.read_bytes())
        frames, _ = struct.unpack(">II", chunks[1][1])
        delay, _ = struct.unpack(">HH", chunks[2][1][20:24])
        self.assertEqual(26, frames)  # 51 frames at 50 fps, every 2nd kept
        self.assertEqual(40, delay)   # 2 / 50 s


class WebTest(unittest.TestCase):
    def test_serves_the_device_page(self):
        page = device_page()
        self.assertIn(b"<title>LED Config</title>", page)
        self.assertIn(b"fetch('/set?", page)
        self.assertIn(b"show=", page)

    def test_state_has_the_firmware_keys(self):
        state = json.loads(state_json(Simulation(5)))
        self.assertEqual({"colorPeriodSec": 300, "modePeriodSec": 6000, "variation": 0,
                          "modesMask": (1 << len(mode_names())) - 1, "mode": 0,
                          "live": [500, 47, 0]},
                         {k: v for k, v in state.items() if k != "modes"})
        self.assertEqual(mode_names(), [m["name"] for m in state["modes"]])
        self.assertEqual({"name": "speed (rows/s)", "min": 1, "max": 5000, "decimals": 2, "value": 500,
                          "log": True}, state["modes"][0]["params"][0])  # cloud: its own speed
        fireworks = state["modes"][mode_names().index("fireworks")]
        self.assertEqual({"name": "sparks", "min": 3, "max": 30, "decimals": 0, "value": 12},
                         fireworks["params"][1])

    def test_log_slider_scale(self):
        speed = mode_params(0)[0]  # cloud speed: 1..5000, log
        self.assertTrue(speed.log)
        self.assertEqual((0, 1000), speed.slider_range())
        self.assertEqual((1, 5000), (speed.from_slider(0), speed.from_slider(1000)))
        self.assertEqual(730, speed.to_slider(500))  # the old default position of the speed slider
        self.assertEqual("5.00", speed.show(500))
        gap = mode_params(1)[1]  # bicolor dark gaps: linear
        self.assertFalse(gap.log)
        self.assertEqual((0, 2000), gap.slider_range())

    def test_variation_changes_the_settings_after_a_cycle_switch(self):
        sim = Simulation(5)
        apply_query(sim, "var=100&mask=3&mp=1")
        self.assertEqual(100, sim.settings.variation)
        sim.advance(1100)  # the cycle starts bicolor with random settings
        state = json.loads(state_json(sim))
        self.assertEqual(1, state["mode"])
        speed = mode_params(1)[0]
        self.assertTrue(speed.random_min <= state["live"][0] <= speed.random_max)
        self.assertNotEqual([500, 100], state["live"])

    def test_button_starts_the_next_mode(self):
        sim = Simulation(5)
        apply_query(sim, "mask=5&mp=3600")
        sim.advance(100)
        sim.next_request = True
        sim.advance(40)
        self.assertEqual(2, sim.engine.mode)

    def test_set_mode_params_and_show(self):
        sim = Simulation(5)
        fireworks = mode_names().index("fireworks")
        apply_query(sim, f"mode={fireworks}&p1=99&p3=6")
        self.assertEqual([22, 30, 38, 6], sim.settings.params[fireworks][:4])  # 99 -> max 30
        apply_query(sim, "mode=99&p0=1")  # unknown mode: no change
        self.assertEqual([22, 30, 38, 6], sim.settings.params[fireworks][:4])
        apply_query(sim, f"mask=1&show={fireworks}")
        self.assertEqual(1 | 1 << fireworks, sim.settings.modes_mask)  # checked, so that it stays
        sim.advance(40)
        self.assertEqual(fireworks, sim.engine.mode)

    def test_set_uses_the_firmware_limits(self):
        sim = Simulation(5)
        apply_query(sim, "mode=0&p0=99999&mask=0")
        self.assertEqual((5000, 300, 6000, 1), (sim.settings.params[0][0], sim.settings.color_period_sec,
                                            sim.settings.mode_period_sec, sim.settings.modes_mask))
        apply_query(sim, "cp=abc&mp=20&mask=6")  # bad number -> 0 -> minimum, like toInt()
        self.assertEqual((5000, 1, 20, 6), (sim.settings.params[0][0], sim.settings.color_period_sec,
                                            sim.settings.mode_period_sec, sim.settings.modes_mask))

    def test_http_round_trip(self):
        sim = Simulation(5)
        server = serve(sim, 0)  # port 0: any free port
        try:
            base = f"http://127.0.0.1:{server.server_address[1]}"
            with urllib.request.urlopen(base + "/set?mode=0&p0=42&mask=3") as r:
                self.assertEqual(b"OK", r.read())
            with urllib.request.urlopen(base + "/state") as r:
                state = json.loads(r.read())
            self.assertEqual((42, 3), (state["modes"][0]["params"][0]["value"], state["modesMask"]))
            self.assertEqual(42, sim.settings.params[0][0])
        finally:
            server.shutdown()
            server.server_close()


if __name__ == "__main__":
    unittest.main()
