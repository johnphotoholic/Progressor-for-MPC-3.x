#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""The picture behind the plugin's name in the MPC's browser: build/tile.png, for the SDK's tools/make_tile.py --background."""
import os
from make_skin import AMBER, BG, KEYCAP, TEAL, Art, PLUGIN
a = Art(540, 220, BG)
for i in range(8):
    x, y = 12 + 131 * (i % 4), 12 + 101 * (i // 4)
    a.box(x, y, 123, 93, {1: AMBER, 4: TEAL, 6: "#8fa8ff"}.get(i, KEYCAP), r=12)
a.im.convert("RGB").resize((540, 220)).save(os.path.join(PLUGIN, "build", "tile.png"))
