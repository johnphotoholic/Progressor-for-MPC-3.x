#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Draws Progressor's touch pages: skins/TUI.json, skins/Q-Links.json and their pictures.

    python3 plugins/Progressor/tools/make_skin.py      from the SDK's folder, after a build (it reads build/params.json)

How the MPC treats a skin decides how this is made:
  * a label over a button takes its taps, so texts lie UNDER buttons whose pictures are almost clear;
  * a wholly clear picture may have no touch area, so "clear" is alpha 3;
  * the order of the keys in the JSON matters;
  * fixed text is part of the page's picture.
"""
import json, os, sys
from PIL import Image, ImageDraw
HERE = os.path.dirname(os.path.abspath(__file__)); PLUGIN = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(PLUGIN, "..", "..", "tools"))
from skin_art import font

OUT = os.path.join(PLUGIN, "skins")
PARAMS = json.load(open(os.path.join(PLUGIN, "build", "params.json")))["params"]
ID = {p["name"]: p["index"] for p in PARAMS}
CHOICES = {p["index"]: p["choices"] for p in PARAMS if len(p["choices"]) > 1}

BG, PANEL, KEYCAP, LINE = "#12141a", "#1c1f28", "#282c37", "#3c4252"
TEXT, DIM, TEAL, AMBER, RED = "#eceef4", "#939bb0", "#4fd1b5", "#f0ad4e", "#e06666"
W, H, S = 1280, 628, 3  # pictures are drawn three times as large


def hexa(c, a=255): return tuple(int(c[i:i + 2], 16) for i in (1, 3, 5)) + (a,)
def argb(c): return "ff" + c[1:]


class Art:
    def __init__(self, w, h, back=None):
        self.w, self.h = w, h; self.im = Image.new("RGBA", (w * S, h * S), hexa(back) if back else (0, 0, 0, 0)); self.d = ImageDraw.Draw(self.im)
    def box(self, x, y, w, h, fill=PANEL, line=None, r=8, a=255, width=1.5):
        self.d.rounded_rectangle([x * S, y * S, (x + w) * S - 1, (y + h) * S - 1], r * S, fill=hexa(fill, a) if fill else None, outline=hexa(line) if line else None, width=int(width * S))
    def text(self, x, y, s, size=18, colour=TEXT, weight="SemiBold", anchor="mm"): self.d.text((x * S, y * S), s, font=font(size * S, weight), fill=hexa(colour), anchor=anchor)
    def shape(self, points, colour): self.d.polygon([(x * S, y * S) for x, y in points], fill=hexa(colour))
    def save(self, name):
        im = self.im.resize((self.w, self.h), Image.LANCZOS)
        os.makedirs(os.path.join(OUT, os.path.dirname(name)), exist_ok=True); im.save(os.path.join(OUT, name)); return name


made = {}
def glass(w, h, lit, colour=TEAL):
    """A button's picture: almost clear, or lit so that the text below still reads."""
    name = "img/%s_%dx%d%s.png" % (lit, w, h, "" if colour == TEAL else "_" + colour[1:])
    if name not in made:
        a = Art(w, h); made[name] = name
        if lit == "off": a.d.rectangle([0, 0, w * S, h * S], fill=(255, 255, 255, 3))
        if lit == "on": a.d.rectangle([0, 0, w * S, h * S], fill=(255, 255, 255, 3)); a.box(0, 0, w, h, colour, None, a=62); a.box(0, 0, w, h, None, colour, width=2.5)
        if lit == "tap": a.box(0, 0, w, h, "#ffffff", None, a=70)
        if lit == "now": a.box(0, 0, w, h, colour, None, a=105); a.box(0, 0, w, h, None, colour, width=3)
        a.save(name)
    return name


def style(size, colour=TEXT, just="horizontallyCentred verticallyCentred", weight="SemiBold"):
    return {"version": 1, "font": {"version": 1, "name": "Titillium Web", "style": weight, "height": float(size)}, "colour": argb(colour), "justification": just, "case": "Original"}
def entry(name, kind, data, rect, handle=None, focus="No", when="Always", only=None):
    b = {"version": 2 if only else 1, "acceptsHWFocus": focus, "showWhenDataModelInvalid": "Hide" if handle is not None else "Show", "whenVisible": when, "boundsType": "Absolute", "bounds": "%d %d %d %d" % rect}
    if only: b["additionalInvalidatingHandles"] = only
    return {"version": 2, "componentData": {"version": 1, "name": name, "type": kind, "data": data},
            "handle remapping": {"version": 1, "map": [{"key": "Data", "value": "Parameter %d" % handle}] if handle is not None else []}, "bounds": b}
CLEAR = {"version": 1, "focussed": {"version": 1, "colour": "0", "image": ""}, "unfocussed": {"version": 1, "colour": "0", "image": ""}}
def component(children, actions=(), through=False):
    return {"version": 2, "actions": list(actions), "backgroundData": CLEAR, "ignoreMousePresses": through, "disableCoarseDataWheel": False, "componentsData": children}
def action(on, what, more=""): return {"version": 1, "onAction": on, "handler": what, "handleName": "Data", "additionalData": more}


components = {}
def slot(w, h, inner, key):
    """A value: drag it, turn its Q-Link, or tap it twice for the MPC's large knob."""
    if key not in components:
        ring = {"version": 1, "backgroundColour": "10ffffff", "outlineColour": argb(TEAL), "backgroundInset": 0.0, "outlineThickness": 2.0}
        components[key] = component(inner + [entry("focus", "Focus", ring, (0, 0, w, h), when="WhenFocussed")],
                                    [action("Mouse Down", "Q-Link"), action("Double Click", "Show Overlay", "knob overlay"), action("Enter Pressed", "Show Overlay", "knob overlay")])
    return key


class Page:
    def __init__(self, name): self.name = name; self.art = Art(W, H, BG); self.items = []; self.links = {}; self.groups = []
    def label(self, param, rect, size=26, colour=TEXT, just="horizontallyCentred verticallyCentred", weight="SemiBold"):
        self.items.append(entry(PARAMS[param]["name"], "Label", {"version": 1, "textStyle": style(size, colour, just, weight), "type": "Value", "handleName": "Data"}, rect, param))
    def tap(self, param, rect, on, id=1, group=1):
        self.items.append(entry(PARAMS[param]["name"], "Button", {"version": 2, "onImage": on, "offImage": glass(rect[2], rect[3], "off"), "buttonId": id, "numButtonsInGroup": group, "handleName": "Data", "gestureBehaviour": "Instant"}, rect, param))
    def lamp(self, param, step, steps, rect, colour=AMBER, lit="now"):
        self.items.append(entry("lamp", "Image", {"version": 2, "imageType": "Regular", "colour": "0", "image": glass(rect[2], rect[3], lit, colour)}, rect, None, only=["IndexedEnabling/%d/%d/Parameter %d" % (step, steps, param)]))
    def button(self, param, rect, caption, colour=TEXT, lit=False, icon=None, size=18):
        x, y, w, h = rect; self.art.box(x, y, w, h, KEYCAP, LINE)
        cx, cy = x + w / 2, y + h / 2
        if icon and caption: cx += -11 if icon == "right" else 11
        if caption: self.art.text(cx, cy, caption, size, colour)
        if icon:
            left = cx - self.art.d.textlength(caption, font(size * S, "SemiBold")) / S / 2 - 16 if caption else x + w / 2
            if icon == "right" and caption: left = 2 * cx - left
            t = {"play": [(-6, -8), (8, 0), (-6, 8)], "left": [(6, -9), (-8, 0), (6, 9)], "right": [(-6, -9), (8, 0), (-6, 9)], "up": [(-11, 6), (0, -8), (11, 6)], "down": [(-11, -6), (0, 8), (11, -6)]}[icon]
            self.art.shape([(left + a, cy + b) for a, b in t], colour)
        self.tap(param, rect, glass(w, h, "on") if lit else glass(w, h, "tap"))
    def field(self, param, rect, caption, turn=False, colour=TEAL):
        x, y, w, h = rect; tall = h > 70; self.art.box(x, y, w, h, PANEL, LINE)
        if tall: self.art.text(x + w / 2, y + 20, caption, 15, DIM)
        else: self.art.text(x + 14, y + h / 2, caption, 16, DIM, anchor="lm")
        if turn:
            cy = y + 62; cx = x + w / 2; self.art.text(cx, cy, "TURN", 17, colour)
            for s in (-1, 1): self.art.shape([(cx + s * 34, cy - 8), (cx + s * 48, cy), (cx + s * 34, cy + 8)], colour)
        r = (4, 34, w - 8, h - 42) if tall else (int(w * .42), 0, w - int(w * .42) - 10, h)
        if PARAMS[param]["kind"] == "bool":
            self.label(param, (x + r[0], y + r[1], r[2], r[3]), 30, colour); self.tap(param, rect, glass(w, h, "off")); return
        inner = [] if turn else [entry("value", "Label", {"version": 1, "textStyle": style(30, colour), "type": "Value", "handleName": "Data"}, r)]
        # The knob lies over the text: a film strip of one clear picture is only something to drag.
        inner.append(entry("drag", "Knob", {"version": 3, "knobType": "FilmStrip", "filmStrip": strip_clear(), "numFrames": 2, "invert": False, "dragOrientation": "Vertical", "handleName": "Data"}, (0, 0, w, h)))
        self.items.append(entry(PARAMS[param]["name"], slot(w, h, inner, "%s %dx%d %s" % ("turn" if turn else "field", w, h, colour[1:])), {"version": 1, "handleName": "Data"}, rect, param, focus="Yes"))
    def knob(self, param, rect, colour):
        x, y, w, h = rect; self.art.box(x, y, w, h, PANEL, LINE); self.art.text(x + 126, y + 46, PARAMS[param]["name"].replace("Chord ", "").replace("Melody ", "").replace("Bass ", ""), 18, DIM, anchor="lm")
        inner = [entry("value", "Label", {"version": 1, "textStyle": style(32, TEXT, "left verticallyCentred"), "type": "Value", "handleName": "Data"}, (126, 60, w - 130, 46)),
                 entry("knob", "Knob", {"version": 3, "knobType": "FilmStrip", "filmStrip": strip_knob(colour), "numFrames": 65, "invert": False, "dragOrientation": "Vertical", "handleName": "Data"}, (14, (h - 100) // 2, 100, 100))]
        self.items.append(entry(PARAMS[param]["name"], slot(w, h, inner, "knob " + colour[1:]), {"version": 1, "handleName": "Data"}, rect, param, focus="Yes"))
    def row(self, r, params, rect=None):
        for c, p in enumerate(params): self.links[13 + c - 4 * r] = p
        if rect: self.groups.append("%d %d %d %d" % rect)


def strip_clear():
    name = "img/drag.png"
    if name not in made: made[name] = name; os.makedirs(OUT + "/img", exist_ok=True); Image.new("RGBA", (20, 40), (255, 255, 255, 3)).save(os.path.join(OUT, name))
    return name
def strip_knob(colour):
    name = "img/knob_%s.png" % colour[1:]
    if name not in made:
        made[name] = name; sheet = Image.new("RGBA", (100, 6500))
        for f in range(65):
            a = Art(100, 100); box = [8 * S, 8 * S, 92 * S, 92 * S]; end = 135 + 270 * f / 64
            a.d.arc(box, 135, 405, fill=hexa(LINE), width=8 * S)
            if f: a.d.arc(box, 135, end, fill=hexa(colour), width=8 * S)
            a.d.ellipse([23 * S, 23 * S, 77 * S, 77 * S], fill=hexa(KEYCAP), outline=hexa(LINE), width=2 * S)
            import math
            c, s = math.cos(math.radians(end)), math.sin(math.radians(end))
            a.d.line([(50 + 10 * c) * S, (50 + 10 * s) * S, (50 + 23 * c) * S, (50 + 23 * s) * S], fill=hexa(TEXT), width=5 * S)
            sheet.paste(a.im.resize((100, 100), Image.LANCZOS), (0, 100 * f))
        sheet.save(os.path.join(OUT, name))
    return name


def presets():
    p = Page("PRESETS")
    for r in range(9):
        y = 8 + 62 * r
        p.art.box(8, y, 244, 58); p.label(ID["category 1"] + r, (20, y, 224, 58), 28, TEXT, "left verticallyCentred"); p.tap(ID["category row"], (8, y, 244, 58), glass(244, 58, "on"), r, 10)
        p.art.box(260, y, 444, 58); p.label(ID["preset 1"] + r, (274, y + 3, 420, 30), 28, TEXT, "left verticallyCentred"); p.label(ID["chords 1"] + r, (274, y + 31, 420, 24), 22, DIM, "left verticallyCentred", "Regular")
        p.tap(ID["preset row"], (260, y, 444, 58), glass(444, 58, "on"), r, 10)
    for x, w, what, text in ((8, 244, "category", 0), (260, 444, "preset", 1)):
        p.button(ID[what + " up"], (x, 566, 76, 54), "", icon="up"); p.button(ID[what + " down"], (x + w - 76, 566, 76, 54), "", icon="down"); p.label(ID["text 1"] + text, (x + 80, 566, w - 160, 54), 26, DIM)
    p.label(ID["text 1"] + 2, (716, 4, 480, 42), 38, TEXT, "left verticallyCentred", "Bold"); p.label(ID["text 1"] + 3, (716, 46, 480, 30), 24, AMBER, "left verticallyCentred", "Regular")
    star(p, (1208, 8, 64, 66))
    for i in range(16):
        x, y = 712 + 141 * (i % 4), 84 + 64 * (i // 4); r = (x, y, 137, 60); p.art.box(*r, fill=KEYCAP)
        p.lamp(ID["tile slot"], i, 17, r, TEAL, "on"); p.lamp(ID["now tile"], i, 17, r); p.label(ID["tile text 1"] + i, (x + 4, y + 4, 129, 32), 32, TEXT, weight="Bold"); p.label(ID["tile length 1"] + i, (x + 4, y + 34, 129, 24), 22, DIM, weight="Regular"); p.tap(ID["tile 1"] + i, r, glass(137, 60, "tap"))
    for i, (n, cap, col) in enumerate((("play preset", "PLAY", TEAL), ("add chord", "ADD CHORD", TEAL), ("add to song", "ADD PRESET", TEAL), ("preset midi", "MIDI FILE", TEXT), ("surprise", "SURPRISE", AMBER))):
        p.button(ID[n], (712 + 113 * i, 346, 108, 62), cap, col, i == 0, None if i else "play", 16)
    a = ["Category", "Preset", "Key", "Voicing"]; b = ["Octave", "Added Root", "Sound", "Volume"]
    for c in range(4): p.field(ID[a[c]], (712 + 141 * c, 418, 137, 98), a[c].upper(), c < 2, AMBER if c < 2 else TEAL); p.field(ID[b[c]], (712 + 141 * c, 522, 137, 98), b[c].upper())
    p.row(0, [ID[x] for x in a], (708, 414, 568, 104)); p.row(1, [ID[x] for x in b], (708, 518, 568, 106)); p.row(2, [ID[x] for x in ("Rhythm", "Bass", "Melody", "Swing")])
    return p
def star(p, rect):
    import math
    x, y, w, h = rect; p.art.box(*rect, fill=KEYCAP, line=LINE)
    points = [(w / 2 + math.sin(k * math.pi / 5) * (20 if k % 2 == 0 else 8.5), h / 2 + 1 - math.cos(k * math.pi / 5) * (20 if k % 2 == 0 else 8.5)) for k in range(10)]
    p.art.d.polygon([((x + a) * S, (y + b) * S) for a, b in points], fill=None, outline=hexa(DIM), width=2 * S)
    on = Art(w, h); on.box(0, 0, w, h, None, AMBER, width=2.5); on.shape(points, AMBER); p.tap(ID["star"], rect, on.save("img/star.png"))


def song():
    p = Page("SONG")
    p.label(ID["text 1"] + 4, (16, 6, 900, 42), 30, AMBER, "left verticallyCentred")
    p.button(ID["page up"], (1036, 4, 76, 48), "", icon="left"); p.label(ID["text 1"] + 5, (1114, 4, 80, 48), 26, DIM); p.button(ID["page down"], (1196, 4, 76, 48), "", icon="right")
    for i in range(24):
        x, y = 8 + 158 * (i % 8), 56 + 100 * (i // 8); r = (x, y, 154, 96); p.art.box(*r, fill=KEYCAP)
        p.lamp(ID["now slot"], i, 25, r); p.label(ID["slot text 1"] + i, (x + 6, y + 14, 142, 42), 40, TEXT, weight="Bold"); p.label(ID["slot length 1"] + i, (x + 6, y + 60, 142, 26), 23, DIM, weight="Regular")
        p.tap(ID["song slot"], r, glass(154, 96, "on"), i, 25)
    at = lambda i, y: (8 + 158 * i, y, 154, 58)
    p.button(ID["shorter"], at(0, 362), "SHORTER"); p.art.box(*at(1, 362), fill=PANEL); p.label(ID["text 1"] + 6, at(1, 362), 30, TEAL)
    p.button(ID["longer"], at(2, 362), "LONGER"); p.button(ID["root"], at(3, 362), "ADDED ROOT"); p.button(ID["move left"], at(4, 362), "MOVE", icon="left"); p.button(ID["move right"], at(5, 362), "MOVE", icon="right"); p.button(ID["copy"], at(6, 362), "COPY"); p.button(ID["remove"], at(7, 362), "REMOVE", RED)
    p.button(ID["play song"], at(0, 424), "PLAY SONG", TEAL, True, "play"); p.button(ID["add to song"], at(1, 424), "ADD PRESET", TEAL); p.button(ID["song midi"], at(2, 424), "MIDI FILE"); p.button(ID["save song"], at(3, 424), "SAVE PRESET"); p.button(ID["key down"], at(4, 424), "KEY DOWN"); p.button(ID["key up"], at(5, 424), "KEY UP"); p.button(ID["undo"], at(6, 424), "UNDO", AMBER); p.button(ID["clear"], at(7, 424), "CLEAR", RED)
    rows = [["Chord", "Rhythm", "Bass", "Melody"], ["With MPC Play", "Swing", "Sound", "Volume"]]
    for r, names in enumerate(rows):
        for c, n in enumerate(names): p.field(ID[n], (8 + 316 * c, 490 + 66 * r, 312, 62), n.upper())
        p.row(r, [ID[n] for n in names], (4, 487 + 66 * r, 1272, 68))
    return p


def chords():
    p = Page("CHORDS")
    p.art.box(8, 6, 1264, 44); p.label(ID["text 1"] + 7, (20, 6, 1240, 44), 28, AMBER, "left verticallyCentred")
    # How usual a chord is after the last one: four frames, from the presets themselves.
    a = Art(162, 256)
    for f in range(4): a.box(0, 64 * f, 162, 64, ["#22252f", "#23403f", "#256157", "#288a77"][f], None)
    usual = a.save("img/usual.png")
    for r, name in enumerate(["Triads", "Sevenths", "Ninths", "Sus, sixth", "Borrowed", "Colour"]):
        y = 58 + 68 * r; p.art.text(14, y + 32, name, 18, DIM, anchor="lm")
        for c in range(7):
            i = 7 * r + c; b = (118 + 165 * c, y, 161, 64)
            p.items.append(entry("usual", "Image", {"version": 2, "imageType": "FilmStrip", "colour": "0", "image": usual, "numFrames": 4, "handleName": "Data"}, b, ID["usual 1"] + i))
            p.label(ID["cell text 1"] + i, (b[0] + 4, y, 154, 64), 34, TEXT, weight="Bold"); p.tap(ID["cell 1"] + i, b, glass(161, 64, "tap"))
    p.art.text(14, 478, "The brighter a chord, the more often songs in the presets go there next.", 16, DIM, "Regular", "lm")
    names = ["Key", "Scale", "New Length", "Voicing"]
    for c, n in enumerate(names): p.field(ID[n], (8 + 316 * c, 494, 312, 60), n.upper())
    p.row(0, [ID[n] for n in names], (4, 491, 1272, 66)); p.row(1, [ID[n] for n in ("Octave", "Added Root", "Sound", "Volume")])
    p.field(ID["Tap Adds"], (8, 560, 312, 60), "TAP ADDS TO SONG")
    x = 324
    for n, cap, col, w in (("remove", "REMOVE", RED, 154), ("undo", "UNDO", AMBER, 154), ("clear", "CLEAR", RED, 154), ("song midi", "MIDI FILE", TEXT, 154), ("play song", "PLAY SONG", TEAL, 316)):
        p.button(ID[n], (x, 560, w, 60), cap, col, n == "play song", "play" if n == "play song" else None); x += w + 4
    return p


def groove():
    p = Page("GROOVE")
    rows = [("CHORDS", TEAL, ["Rhythm", "Chord Length", "Chord Velocity", "Strum"]), ("BASS", AMBER, ["Bass", "Bass Length", "Bass Velocity", "Bass Octave"]),
            ("MELODY", "#8fa8ff", ["Melody", "Melody Rate", "Melody Length", "Melody Octave"]), ("FEEL", "#d68fe0", ["Swing", "Human", "Sound", "Volume"])]
    for r, (name, colour, names) in enumerate(rows):
        y = 8 + 154 * r; p.art.box(8, y, 122, 150, PANEL); p.art.shape([(8, y + 12), (14, y + 12), (14, y + 138), (8, y + 138)], colour); p.art.text(72, y + 75, name, 20, colour, "Bold")
        for c, n in enumerate(names): p.knob(ID[n], (138 + 285 * c, y, 281, 150), colour)
        p.row(r, [ID[n] for n in names], (134, y - 3, 1144, 156))
    return p


def setup():
    p = Page("SETUP")
    g = lambda c, r: (8 + 253 * c, 8 + 82 * r, 249, 78)
    a = ["Pads", "Pads Play", "Pad 1"]; b = ["With MPC Play", "MPC Play Plays", "Count-In", "Auto Play"]
    for c, n in enumerate(a): p.field(ID[n], g(c, 0), {"Pads": "PLAY CHORDS WITH", "Pads Play": "PADS PLAY", "Pad 1": "PAD 1 IS NOTE"}[n])
    p.button(ID["learn"], g(3, 0), "LEARN PAD 1", AMBER, True)
    for c, n in enumerate(b): p.field(ID[n], g(c, 1), {"Auto Play": "CHOOSING A PRESET PLAYS"}.get(n, n.upper()))
    p.button(ID["panic"], (1020, 8, 252, 160), "ALL NOTES OFF", RED)
    p.row(0, [ID[n] for n in a] + [ID["Volume"]], (4, 5, 1012, 84)); p.row(1, [ID[n] for n in b], (4, 87, 1012, 84))
    p.art.box(8, 178, 508, 442); p.art.text(28, 206, "OUTPUTS", 18, DIM, "Bold", "lm")
    for i, (n, colour) in enumerate((("Chords", TEAL), ("Bass", AMBER), ("Melody", "#8fa8ff"))):
        y = 232 + 106 * i; p.art.box(24, y, 476, 96, KEYCAP); p.art.box(24, y, 6, 96, colour, r=3); p.art.text(48, y + 30, "Progressor " + n, 24, colour, "Bold", "lm"); p.art.text(484, y + 30, "Channel %d" % (i + 2), 17, DIM, anchor="rm")
        p.label(ID["text 1"] + 10 + i, (48, y + 50, 430, 38), 27, TEXT, "left verticallyCentred", "Regular")
    p.label(ID["text 1"] + 8, (28, 556, 470, 50), 27, AMBER, "left verticallyCentred")
    p.art.box(524, 178, 748, 442); p.art.text(544, 206, "PLAY ANOTHER TRACK WITH PROGRESSOR", 18, DIM, "Bold", "lm")
    steps = ["Preferences, MIDI: Track on, Global off for the Progressor ports.", "Open the track that should play, such as Harmonic Link.", "MIDI Input Port: Progressor Chords. Channel: Any.", "MIDI Monitor: Merge. Now PLAY here sounds there.", "To keep the notes, arm that track and record.", "Then set With MPC Play to Off here, or it plays twice."]
    for i, s in enumerate(steps):
        y = 246 + 48 * i; p.art.d.ellipse([544 * S, (y - 15) * S, 574 * S, (y + 15) * S], fill=hexa(TEAL)); p.art.text(559, y - 1, str(i + 1), 18, BG, "Bold"); p.art.text(590, y, s, 21, TEXT, "Regular", "lm")
    p.art.text(544, 550, "Bass and Melody work the same way, each on a track of its own.", 18, DIM, "Regular", "lm"); p.art.text(544, 582, "Set SOUND to Off when the other tracks play.", 18, DIM, "Regular", "lm")
    return p


def main():
    import shutil
    shutil.rmtree(OUT, ignore_errors=True); os.makedirs(OUT)
    pages = [presets(), song(), chords(), groove(), setup()]; tabs = []; map_ = []
    for i, p in enumerate(pages):
        back = p.art.save("img/page%d.png" % (i + 1))
        items = [entry("page", "Image", {"version": 2, "imageType": "Regular", "colour": "0", "image": back}, (0, 0, W, H))] + p.items
        root = component(items); root["backgroundData"] = {"version": 1, **{k: {"version": 1, "colour": argb(BG), "image": ""} for k in ("focussed", "unfocussed")}}
        tabs.append({"version": 1, "tabName": p.name, "fnKeyIndex": i, "fnKeySubIndex": 0, "componentDefinition": root, "qlinkBoundsData": p.groups})
        map_.append({"Tab": i + 1, "SubTab": 1, "Bank Direction": "RowTopDown", "Q-Links": {"Q-Link %d" % q: p.links.get(q, -1) for q in range(1, 17)}})
    big = {"version": 2, "VERSION": 1, "actions": [{"version": 1, "onAction": "Focus Lost", "handler": "Focus Lost", "handleName": "Focus Lost", "additionalData": ""}],
           "overlayType": "Knob With Header", "scaleType": "Linear", "polarityType": "Unipolar", "showMinusSign": True, "handleName": "Data"}
    over = entry("overlay", "KnobOverlay", big, (0, 0, 1280, 800), focus="Yes"); components["knob overlay"] = component([over], through=True)
    used = [i for i in CHOICES if i <= ID["now slot"] or i in (ID["Count-In"], ID["tile slot"])]
    tui = {"pageData": {"version": 1, "componentDefinitions": {"version": 2, "importFiles": [], "localComponentDefinitions": [{"key": k, "value": v} for k, v in components.items()]},
                        "replacementStrings": [{"key": "Parameter %d" % i, "value": CHOICES[i]} for i in used], "info": {"version": 1, "type": "CompleteDescription"}, "tabs": tabs}}
    with open(os.path.join(OUT, "TUI.json"), "w") as f: f.write(json.dumps(tui, indent=1).replace('"VERSION"', '"version"'))  # the MPC wants this key twice
    first = [ID[n] for n in ("Category", "Preset", "Key", "Voicing", "Octave", "Added Root", "Chord", "Volume", "Rhythm", "Bass", "Melody", "Melody Rate", "Swing", "Human", "Strum", "Sound")]
    links = {"version": 4, "info": {"version": 1, "type": "CompleteDescription"}, "Screen Mode Q-Links": {"version": 4, "map": map_}, "Program Mode Q-Links": {"Q-Link %d" % (13 + i % 4 - 4 * (i // 4)): first[i] for i in range(16)}}
    links["Program Mode Q-Links"] = {"Q-Link %d" % q: links["Program Mode Q-Links"]["Q-Link %d" % q] for q in range(1, 17)}
    with open(os.path.join(OUT, "Q-Links.json"), "w") as f: json.dump(links, f, indent=1)
    print(len(pages), "pages,", sum(len(p.items) for p in pages), "parts,", len(os.listdir(OUT + "/img")), "pictures")


if __name__ == "__main__": main()
