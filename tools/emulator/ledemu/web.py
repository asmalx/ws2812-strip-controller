"""The device settings page, served by the emulator.

It serves the real page from src/web_page.h with the same HTTP API as the
firmware (GET /, /state, /set), so you change the emulator with the same
page as the strip.
"""

from __future__ import annotations

import dataclasses
import json
import re
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlsplit

from .engine import ROOT, clamp_settings, mode_names, mode_params
from .simulation import Simulation

WEB_PAGE_H = ROOT / "src" / "web_page.h"


def device_page() -> bytes:
    """The HTML of the device settings page (the raw string in web_page.h)."""
    match = re.search(r'R"HTML\((.*)\)HTML"', WEB_PAGE_H.read_text(), re.S)
    if not match:
        raise RuntimeError(f"no R\"HTML(...)HTML\" string in {WEB_PAGE_H}")
    return match.group(1).encode()


def state_json(sim: Simulation) -> bytes:
    """The same JSON as WebPortal::handleState() in the firmware."""
    s = sim.settings
    def param(p, value: int) -> dict:
        out = {"name": p.name, "min": p.min, "max": p.max, "decimals": p.decimals, "value": value}
        if p.log:
            out["log"] = True
        return out

    modes = [{"name": name, "params": [param(p, s.params[m][i]) for i, p in enumerate(mode_params(m))]}
             for m, name in enumerate(mode_names())]
    mode = sim.engine.mode
    live = sim.engine.params()[:len(mode_params(mode))]
    return json.dumps({"colorPeriodSec": s.color_period_sec, "modePeriodSec": s.mode_period_sec,
                       "variation": s.variation, "modesMask": s.modes_mask, "mode": mode, "live": live,
                       "modes": modes}, separators=(",", ":")).encode()


def apply_query(sim: Simulation, query: str) -> None:
    """Apply /set like WebPortal::handleSet(): cp, mp, var, mask, mode + p0..p5, show.
    Missing keys stay."""
    args = {k: v[0] for k, v in parse_qs(query).items()}

    def number(key: str, current: int) -> int:
        try:
            return int(args[key]) if key in args else current
        except ValueError:
            return 0  # like String::toInt() on the device

    s = sim.settings
    params = [row[:] for row in s.params]
    count = len(mode_names())
    mode = number("mode", -1)
    if 0 <= mode < count:
        for i in range(len(params[mode])):
            params[mode][i] = number(f"p{i}", params[mode][i])
    mask = number("mask", s.modes_mask)
    show = number("show", -1)
    if 0 <= show < count:  # show a mode now; it is also checked, so that it stays on
        mask |= 1 << show
        sim.show_request = show
    sim.settings = clamp_settings(dataclasses.replace(
        s, color_period_sec=number("cp", s.color_period_sec),
        mode_period_sec=number("mp", s.mode_period_sec), variation=number("var", s.variation),
        modes_mask=mask, params=params))


def serve(sim: Simulation, port: int) -> ThreadingHTTPServer:
    """Start the HTTP server in a background thread and return it."""
    page = device_page()

    class Handler(BaseHTTPRequestHandler):
        def do_GET(self) -> None:
            url = urlsplit(self.path)
            if url.path == "/":
                self.reply(200, "text/html", page)
            elif url.path == "/state":
                self.reply(200, "application/json", state_json(sim))
            elif url.path == "/set":
                apply_query(sim, url.query)
                self.reply(200, "text/plain", b"OK")
            else:
                self.reply(404, "text/plain", b"Not found")

        def reply(self, code: int, kind: str, body: bytes) -> None:
            self.send_response(code)
            self.send_header("Content-Type", kind)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, *_args) -> None:  # keep the terminal quiet
            pass

    server = ThreadingHTTPServer(("127.0.0.1", port), Handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return server
