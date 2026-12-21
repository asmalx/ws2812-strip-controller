"""Side-by-side time slices: Python prototype (left) vs C++ mode (right).
Usage: python3 compare.py <prototype name> <firmware mode name> <seconds> <out.png>"""
import sys
from PIL import Image
from ledemu import PROTOTYPES, mode_names
from ledemu.simulation import Simulation
proto, mode, secs, out = sys.argv[1], sys.argv[2], float(sys.argv[3]), sys.argv[4]
every = max(1, round(secs * 50 / 450))
ims = []
for use_proto in (True, False):
    sim = Simulation(99)
    sim.settings.mode_period_sec = 3600
    if use_proto:
        sim.prototype = proto
    else:
        sim.settings.modes_mask = 1 << mode_names().index(mode)
    fr = sim.advance(secs * 1000)[::every]
    im = Image.new('RGB', (99, len(fr))); im.putdata([p for f in fr for p in f])
    ims.append(im.resize((297, 450), Image.NEAREST))
m = Image.new('RGB', (2 * 307, 450), (60, 60, 60))
for k, im in enumerate(ims):
    m.paste(im, (k * 307, 0))
m.save(out)
