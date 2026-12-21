"""Undertonez skin: the live parts on top of the rendered instrument.

    python tools/make_skin.py build/params.json skins --preview docs/skin-preview

The pages are 3D plates baked once with Blender (tools/panel_paint.py, then tools/render_plates.py -> tools/chassis/,
checked in). This script needs only Pillow + NumPy and writes skins/ (TUI.json, Q-Links.json, PNGs):

  knobs      the plate holds the knob; one film strip holds its engraved white pointer (handbook
             shared/knob_indent_line.py, copied into tools/)
  read-outs  the plate holds the glass; the live value is a Label on it, and for a choice a small picture of it
  window     MIXTUR's string window: one string per oscillator. A film strip on the display parameters Lamp 1-8 (how
             loud each oscillator is, pulses included) makes it sound; on top of that a film strip on the divider
             itself puts the brass bridge at its number and covers the string's far side. The divider's number is
             left of its string; the two rows of step lights follow Step 1-2

Six function keys, every page in vertical Q-Link columns (top knob = top control); the page lists and the parameter
order come from tools/panel.py, every position from tools/panel_geom.py.
"""
import argparse, json, math, os, sys
from pathlib import Path
from PIL import Image, ImageDraw
here = Path(__file__).resolve().parent
sdk = Path(os.getenv("MPC_SDK", here.parents[2]))
sys.path.insert(0, str(sdk / "tools"))
from gen_ui import Obj, obj, entry, component_definition as comp, action, knob_filmstrip_data, overlay_component, \
    knob_overlay_data, dump_json
import art, panel, gc_mark                    # gc_mark: the Greasy.wtf mark is printed by panel_paint.py
import panel_geom as G
from knob_indent_line import indent_line_strip

ap = argparse.ArgumentParser()
ap.add_argument("params", type=Path); ap.add_argument("out", type=Path); ap.add_argument("--preview", type=Path, required=True)
args = ap.parse_args()
for path in (args.out, args.preview):
    path.mkdir(parents=True, exist_ok=True)
P = json.loads(args.params.read_text())["params"]
assert len(P) == len(panel.params) and all(p["name"] == q[1] for p, q in zip(P, panel.params)), "panel.py and the build disagree"
ID = panel.ID
CHASSIS = here / "chassis"
PTR = json.loads((CHASSIS / "pointer.json").read_text())
PHOSPHOR = art.NEON               # live values and the pictures of the choices
KNOB_BOX = 72                     # the pointer strip's frame: the whole knob is the drag area
POINTER_FRAMES = 101
VALUE_SIZE = 28
# what the previews show for the live picture: a chord sounding, sequence 1 on its third step
SHOW = {ID["lamp%d" % (b + 1)]: v for b, v in enumerate((0.8, 1.0, 0.75, 0.6, 0.0, 0.85, 0.45, 0.7))}
SHOW[ID["step1"]] = 0.75
SHOW[ID["step2"]] = 0.25


def handle(i): return "Parameter %d" % i
def rect(*v): return " ".join(str(int(round(x))) for x in v)
def argb(c): return "ff%02x%02x%02x" % tuple(c[:3])
def norm(i): return SHOW.get(i, P[i]["default"])


assets = {}
defs = {"knob overlay": overlay_component("KnobOverlay", knob_overlay_data(False), "ff191614")}
tabs, links, touch = [], [], []
ACTS = [action("Mouse Down", "Q-Link", "Data", ""), action("Double Click", "Show Overlay", "Data", "knob overlay"),
        action("Enter Pressed", "Show Overlay", "Data", "knob overlay")]


def asset(name, make):
    if name not in assets:
        assets[name] = make()
    return name


def frame_of(name, frames, v):
    im = assets[name]
    h = im.height // frames
    f = min(frames - 1, max(0, int(round(v * (frames - 1)))))
    return im.crop((0, f * h, im.width, (f + 1) * h))


def value_label(col, size, just="left"):
    return obj(("version", 1), ("textStyle", obj(("version", 1), ("font", obj(("version", 1), ("name", "Titillium Web"),
               ("style", "SemiBold"), ("height", float(size)))), ("colour", argb(col)),
               ("justification", just + " verticallyCentred"), ("case", "Original"))), ("type", "Value"), ("handleName", "Data"))


def focus(w, h, col):
    return entry("focus", "Focus", obj(("version", 1), ("backgroundColour", "10ffffff"), ("outlineColour", argb(col)),
                 ("backgroundInset", 1.), ("outlineThickness", 2.)), rect(0, 0, w, h), "No", "Show", "WhenFocussed")


def film(file, frames, animated=False):
    pairs = [("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", file), ("numFrames", frames), ("handleName", "Data")]
    if animated:
        pairs.append(("animated", True))
    return Obj(pairs)


def picture(name, file, frames, i, x, y):
    """A film strip that shows a parameter (no touch)."""
    im = assets[file]
    w, h = im.width, im.height // frames
    kids.append(entry(name, "Image", film(file, frames), rect(x, y, w, h), "No", "Show", "Always", remap=[("Data", handle(i))]))
    fg.alpha_composite(frame_of(file, frames, norm(i)), (int(x), int(y)))


def loop(name, file, frames, x, y, tick=0):
    """A film strip that runs by itself. It still needs a valid handle to be drawn: parameter 0 is always there."""
    im = assets[file]
    w, h = im.width, im.height // frames
    kids.append(entry(name, "Image", film(file, frames, True), rect(x, y, w, h), "No", "Show", "Always", remap=[("Data", handle(0))]))
    fg.alpha_composite(im.crop((0, (tick % frames) * h, w, (tick % frames + 1) * h)), (int(x), int(y)))


def still(name, file, x, y):
    im = assets[file]
    kids.append(entry(name, "Image", obj(("version", 2), ("imageType", "Regular"), ("colour", "0"), ("image", file)),
                      rect(x, y, im.width, im.height), "No", "Show", "Always"))
    fg.alpha_composite(im, (int(x), int(y)))


def pointer_strip():
    """The cap's white line, turning in the plate's own tilt. One strip serves every knob: the camera is orthographic."""
    c = KNOB_BOX / 2.0
    return indent_line_strip(KNOB_BOX, POINTER_FRAMES, (c, c + PTR["dy"]), (PTR["rx"], 0), (0, -PTR["ry"]), sweep=G.SWEEP,
                             rho=(0.16, 0.95), width=0.19, depth=1.0, paint=(250, 250, 246))


def glow_window(q):
    """The read-out's glass with its lamp on: a faint phosphor wash, darker at the top where the rim shades it."""
    x0, y0, x1, y1 = q
    w, h = x1 - x0, y1 - y0
    wash = Image.new("RGBA", (w, h))
    d = ImageDraw.Draw(wash)
    for y in range(h):
        t = y / (h - 1.0)
        d.line([0, y, w, y], fill=(96, 52, 18, int(16 + 34 * t)))
    d.line([0, 0, w, 0], fill=(0, 0, 0, 120))
    d.line([0, 1, w, 1], fill=(0, 0, 0, 60))
    bg.alpha_composite(wash, (x0, y0))


def live_text(x, y, w, h, s, size, col):
    """Preview only: roughly what the MPC's own value label will show."""
    ImageDraw.Draw(fg).text((x, y + h / 2), s, font=art.font(int(round(size * .72)), "bold"), fill=col, anchor="lm")


def cell(i, q):
    """One knob with its live value: the whole cell selects its Q-Link column, the knob's own box turns it."""
    x0, y0, x1, y1 = q
    w, h = x1 - x0, y1 - y0
    p = G.parts(q)
    kx, ky = p["knob"]
    wx0, wy0, wx1, wy1 = p["window"]
    kind = G.ICONS.get(panel.params[i][0])
    file = asset("pointer.png", pointer_strip)
    text_w = wx1 - wx0 - 14 - (44 if kind else 0)
    key = "cell %d %d %d" % (w, h, text_w)
    if key not in defs:
        defs[key] = comp(ACTS, [focus(w, h, PHOSPHOR),
                                entry("knob", "Knob", knob_filmstrip_data(file, POINTER_FRAMES),
                                      rect(kx - x0 - KNOB_BOX / 2, ky - y0 - KNOB_BOX / 2, KNOB_BOX, KNOB_BOX), "No", "Show", "Always"),
                                entry("value", "Label", value_label(PHOSPHOR, VALUE_SIZE), rect(wx0 - x0 + 9, wy0 - y0, text_w, wy1 - wy0),
                                      "No", "Show", "Always")], "00000000")
    kids.append(entry(P[i]["name"], key, obj(("version", 1), ("handleName", "Data")), rect(x0, y0, w, h), "Yes", "Hide", "Always",
                      remap=[("Data", handle(i))]))
    touch.append((len(tabs), P[i]["name"], x0, y0, w, h))
    glow_window(p["window"])
    live_text(wx0 + 9, wy0, text_w, wy1 - wy0, P[i]["display"], VALUE_SIZE, PHOSPHOR)
    fg.alpha_composite(frame_of(file, POINTER_FRAMES, norm(i)), (int(kx - KNOB_BOX / 2), int(ky - KNOB_BOX / 2)))
    if kind:                                                    # a picture of the choice, at the right end of its read-out
        n = len(panel.params[i][7])
        file2 = asset("icon_%s.png" % kind, lambda: art.icons(kind, 38, PHOSPHOR))
        picture(P[i]["name"] + " icon", file2, n, i, wx1 - 42, wy0 + (wy1 - wy0 - 38) // 2)


# ---- page plumbing -------------------------------------------------------------------------------------------
def begin(name):
    global bg, fg, kids
    bg = Image.open(CHASSIS / ("plate_%s.png" % name.lower())).convert("RGBA")
    assert bg.size == (G.W, G.H)
    fg = Image.new("RGBA", bg.size)
    kids = []


def qmap(groups):
    q = {13 + c - 4 * r: v for c, col in enumerate(groups) for r, v in enumerate(col)}
    return Obj(("Q-Link %d" % n, q.get(n, -1)) for n in range(1, 17))


def finish(name, groups, boxes):
    num = len(tabs)
    _, key, sub = panel.TABS[num]
    assert panel.TABS[num][0] == name
    file = "page_%d.png" % num
    assets[file] = bg.convert("RGB")
    tabs.append(obj(("version", 1), ("tabName", name), ("fnKeyIndex", key), ("fnKeySubIndex", sub),
                    ("componentDefinition", comp([], kids, "ff19191c", bg_image=file)), ("qlinkBoundsData", boxes)))
    links.append(obj(("Tab", key + 1), ("SubTab", sub + 1), ("Bank Direction", "Column"), ("Q-Links", qmap(groups))))
    im = bg.copy(); im.alpha_composite(fg)
    im.convert("RGB").save(args.preview / ("%d-%s.png" % (num + 1, name)))
    d = ImageDraw.Draw(im)
    for b in boxes:
        x, y, w, h = map(int, b.split())
        d.rounded_rectangle((x, y, x + w, y + h), 6, outline=(60, 200, 110), width=2)
    im.convert("RGB").save(args.preview / ("%d-%s (Q-Link frames).png" % (num + 1, name)))


def string_window():
    """The strings behind the glass, each with its bridge and its divider's number, and the step lights."""
    gx0, gy0, gx1, gy1 = G.LAMP_GLASS
    bg.alpha_composite(art.field(), (gx0, gy0))
    strings = asset("string.png", art.string_strip)
    bridges = asset("bridge.png", art.bridge_strip)
    asset("bridge_1.png", lambda: art.bridge(1))                # the masters' bridge never moves
    vx, vw = G.STR_VALUE
    defs["string value"] = comp([], [entry("value", "Label", value_label(PHOSPHOR, 26, "horizontallyCentred"), rect(0, 0, vw, G.STR_H),
                                           "No", "Show", "Always")], "00000000")
    for m in range(2):
        for j in range(4):
            x, y = G.STR_X, G.STR_ROWS[m][j]
            picture("string %s%d" % ("AB"[m], j), strings, art.LEVEL_FRAMES, ID["lamp1"] + 4 * m + j, x, y)
            if j:
                i = ID["%sdiv%d" % ("ab"[m], j)]
                picture("bridge %s%d" % ("AB"[m], j), bridges, G.DIVS, i, x, y)
                kids.append(entry("string %s%d value" % ("AB"[m], j), "string value", obj(("version", 1), ("handleName", "Data")),
                                  rect(vx, y, vw, G.STR_H), "No", "Show", "Always", remap=[("Data", handle(i))]))
                ImageDraw.Draw(fg).text((vx + vw / 2, y + G.STR_H / 2), P[i]["display"], font=art.font(26, "bold"), fill=PHOSPHOR, anchor="mm")
            else:
                still("bridge %s0" % "AB"[m], "bridge_1.png", x, y)
    steps = asset("steps.png", art.step_strip)
    for q in range(2):
        picture("steps %d" % (q + 1), steps, 5, ID["step%d" % (q + 1)], G.STEP_X[0] - art.STEP_PAD, G.STEP_Y[q] - art.STEP_H // 2)


def page(name):
    begin(name)
    if name == "MIXTUR":
        string_window()
    groups, boxes = [], []
    for caption, (fx0, fy0, fx1, fy1), col in G.columns(name):
        for i, q in col:
            cell(i, q)
        groups.append([i for i, _ in col])
        boxes.append(rect(fx0 + 3, G.ROW0 - 3, fx1 - fx0 - 6, G.PITCH * (len(col) - 1) + G.CELL_H + 6))
    finish(name, groups, boxes)


for name in G.PAGES:
    page(name)
art.tile_art().save(args.params.parent / "tile_art.png")

# The 16 knobs in the MPC's Program mode: the two manuals as on the MIXTUR page, then the formants, then playing.
PROGRAM_MODE = [["adiv1", "adiv2", "adiv3", "alevel"], ["bdiv1", "bdiv2", "bdiv3", "blevel"],
                ["f1freq", "f1res", "f2freq", "f2res"], ["aatk", "arel", "glide", "tdrive"]]

# ---- checks ---------------------------------------------------------------------------------------------------
for a in range(len(touch)):
    for b in range(a + 1, len(touch)):
        ta, na, ax, ay, aw, ah = touch[a]; tb, nb, bx, by, bw, bh = touch[b]
        if ta == tb and ax < bx + bw and bx < ax + aw and ay < by + bh and by < ay + ah:
            sys.exit("touch areas overlap on page %d: %s / %s" % (ta + 1, na, nb))
placed = {n for _, n, *_ in touch}
missing = [p[1] for p in panel.params[:panel.SOUND] if p[1] not in placed]
assert not missing, "not on any page: %s" % missing
assert len(tabs) == len(panel.TABS)

total = 0
for name, im in assets.items():
    im.save(args.out / name, optimize=True)
    if not name.startswith("page_"):
        total += im.width * im.height * 4
print("skin: %d images, film strips and pictures unpack to %.1f MB (pages %.1f MB)" %
      (len(assets), total / 1e6, len(tabs) * 1280 * 628 * 4 / 1e6))
strings = [obj(("key", handle(p["index"])), ("value", p["choices"])) for p in P if p["choices"] and panel.params[p["index"]][6] == "choice"]
info = obj(("version", 1), ("type", "CompleteDescription"))
tui = obj(("version", 1), ("componentDefinitions", obj(("version", 2), ("importFiles", []), ("localComponentDefinitions",
          [obj(("key", k), ("value", v)) for k, v in defs.items()]))), ("replacementStrings", strings), ("info", info), ("tabs", tabs))
q = obj(("version", 4), ("info", info), ("Screen Mode Q-Links", obj(("version", 4), ("map", links))),
        ("Program Mode Q-Links", qmap([[ID[k] for k in col] for col in PROGRAM_MODE])))
for fn, data in (("TUI", obj(("pageData", tui))), ("Q-Links", q)):
    (args.out / (fn + ".json")).write_text(dump_json(data) + "\n", encoding="utf8")
