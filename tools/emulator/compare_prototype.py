"""Compare a Python prototype with its C++ port as a time-slice image.

Left: the prototype. Right: the firmware mode. One image row is one moment,
time goes down. Run from tools/emulator:

    python3 compare_prototype.py "sparkle (example)" "my effect" 20 compare.png
"""

import sys

from ledemu import mode_names
from ledemu.apng import write_apng
from ledemu.simulation import Simulation

ROWS = 450  # image height
SCALE = 3   # image pixels per LED
GAP = 10    # gray pixels between the two sides


def time_slice(prototype: str | None, mode: str, seconds: float) -> list[list[tuple[int, int, int]]]:
    sim = Simulation(99)
    sim.settings.mode_period_sec = 3600  # stay on this mode
    if prototype:
        sim.prototype = prototype
    else:
        sim.settings.modes_mask = 1 << mode_names().index(mode)
    frames = sim.advance(seconds * 1000)
    return [frames[i * len(frames) // ROWS] for i in range(ROWS)]


def main() -> None:
    prototype, mode, seconds, out = sys.argv[1], sys.argv[2], float(sys.argv[3]), sys.argv[4]
    left, right = time_slice(prototype, mode, seconds), time_slice(None, mode, seconds)
    gap = bytes([60, 60, 60]) * GAP
    lines = [b"".join(bytes(c) * SCALE for c in a) + gap + b"".join(bytes(c) * SCALE for c in b)
             for a, b in zip(left, right)]
    write_apng(out, [lines], 1000)  # one frame: a plain PNG for every viewer


if __name__ == "__main__":
    main()
