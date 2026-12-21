"""One ordered contract for Undertonez: the parameter list (order and ids are permanent once released), which page and
Q-Link column each parameter is on, and src/ut_params.h for the engine. tools/make_skin.py imports it to draw the skin.

    python tools/panel.py        writes src/ut_params.h and refreshes plugin.json
"""
import json, pathlib

VERSION = "0.1.0"
UID = "Undz"
DESCRIPTION = ("Subharmonic synthesizer. Two manuals, each a sawtooth master with three dividers that play its "
               "undertones (the master's pitch divided by 1 to 24), locked to it like the dividers of the 1930s "
               "string-manual instruments. Two formant filters, a noise source, tube drive, glide and pressure "
               "swell. Four rhythm dividers step two four-step sequences through pitches or undertones, and Pulse "
               "beats every undertone at its own division of the tempo, so chords turn into polyrhythms.")
root = pathlib.Path(__file__).resolve().parents[1]

FTYPES = ["Off", "Low", "Band"]
LSHAPES = ["Sine", "Triangle", "Saw", "Square", "Steps", "Drift"]
SYNC = ["Free", "8 Bars", "4 Bars", "2 Bars", "1 Bar", "1/2", "1/4", "1/8", "1/16"]
DIVS = ["1/16", "1/8 T", "1/8", "1/8 D", "1/4", "1/4 D", "1/2"]
ROUTES = ["Off", "Seq 1", "Seq 2", "Both"]
TARGETS = ["Off", "Pitch", "A Pitch", "B Pitch", "A Subs", "B Subs", "All Subs"]
TRIG = ["Off", "Retrigger"]
CLOCKS = ["1/32", "1/16", "1/8", "1/4"]
PRATES = ["1/16", "1/8", "1/4", "1/2", "1 Bar", "2 Bars"]
PMODES = ["Under", "Over"]
RUN = ["Free", "Keys"]
VOICES = ["Mono", "Legato", "2", "4", "6"]

pages = {}      # page -> list of columns, each (caption, [parameter indices])
params = []     # (id, name, default, lo, hi, unit, kind, choices, decimals)


def page(label):
    global cols
    cols = pages.setdefault(label, [])


def col(caption):
    global slots
    slots = []
    cols.append((caption, slots))


def add(id, name, val, lo=0, hi=100, unit="%", kind="float", choices=None, dec=0):
    slots.append(len(params))
    params.append((id, name, val, lo, hi, unit, kind, choices, dec))


def choice(id, name, opts, index=0):
    add(id, name, index, 0, len(opts) - 1, "", "choice", opts)


def whole(id, name, val, lo, hi, unit=""):
    add(id, name, val, lo, hi, unit, "int")


def adsr(pre, name, a, d, s, r):
    add(pre + "atk", name + " Attack", a, 1, 8000, "ms", "log")
    add(pre + "dec", name + " Decay", d, 5, 10000, "ms", "log")
    add(pre + "sus", name + " Sustain", s)
    add(pre + "rel", name + " Release", r, 5, 12000, "ms", "log")


# Parameter 0 is the master volume: the MPC nudges parameter 0 on every load. It is drawn on the FX page (TONE).
page("FX")
col("TONE")
add("volume", "Volume", -8, -40, 6, "dB", dec=1)
tone = slots

page("MIXTUR")
for m, divs, level in (("A", (2, 3, 4), 80), ("B", (2, 5, 6), 60)):
    col("MANUAL " + m)          # the three dividers: which undertones this manual plays
    for n, d in enumerate(divs, 1):
        whole("%sdiv%d" % (m.lower(), n), "%s Sub %d" % (m, n), d, 1, 24)
    add(m.lower() + "level", m + " Level", level)
col("PITCH")
whole("binterval", "B Interval", 0, -24, 24, "st")
add("detune", "Detune", 12)
add("glide", "Glide", 40, 0, 2000, "ms")
whole("octave", "Octave", 1, -2, 3)

page("MIXER")
for m, levels in (("A", (70, 80, 60, 50)), ("B", (0, 60, 50, 40))):
    col(m + " MIX")
    add(m.lower() + "master", m + " Master", levels[0])
    for n in (1, 2, 3):
        add("%smix%d" % (m.lower(), n), "%s Mix %d" % (m, n), levels[n])
col("WAVE")
add("ashape", "A Shape", 0)
add("bshape", "B Shape", 0)
add("noise", "Noise", 0)
add("ncolor", "Noise Color", 50)
col("BODY")
add("spread", "Spread", 50)
add("drift", "Drift", 15)
add("tdrive", "Tube Drive", 20)

page("FORMANT")
for n, (freq, res, level, typ) in enumerate(((700, 35, 100, 1), (2200, 45, 50, 2)), 1):
    col("FORMANT %d" % n)
    add("f%dfreq" % n, "F%d Freq" % n, freq, 40, 12000, "Hz", "log")
    add("f%dres" % n, "F%d Reso" % n, res)
    add("f%dlevel" % n, "F%d Level" % n, level)
    choice("f%dtype" % n, "F%d Type" % n, FTYPES, typ)
col("MOVE")
add("fenv", "Formant Env", 30, -100, 100)
add("fkey", "Formant Key", 40)
add("fvel", "Formant Vel", 20)
add("fpress", "Formant Press", 0)

page("ENV")
col("LOUDNESS")
adsr("a", "Amp", 8, 600, 85, 350)
col("FORMANT ENVELOPE")
adsr("m", "Mod", 4, 500, 20, 400)
col("LFO")
add("lrate", "LFO Rate", 5.5, 0.02, 30, "Hz", "log", dec=2)
choice("lshape", "LFO Shape", LSHAPES, 0)
choice("lsync", "LFO Sync", SYNC, 0)
add("lfade", "LFO Fade", 300, 0, 5000, "ms")
col("DEPTH")
add("vib", "Vibrato", 0)
add("lformant", "LFO Formant", 0, -100, 100)
add("trem", "Tremolo", 0)
add("wheelvib", "Wheel Vibrato", 40)

page("RHYTHM")
col("CLOCKS")           # four dividers of the tempo clock
for n, d in enumerate((2, 3, 4, 5), 1):
    whole("r%ddiv" % n, "Rhythm %d" % n, d, 1, 16)
col("ROUTE")            # which sequence each one steps
for n in (1, 2, 3, 4):
    choice("r%dto" % n, "Rhythm %d To" % n, ROUTES, 0)
for q in (1, 2):
    col("SEQUENCE %d" % q)
    for n in (1, 2, 3, 4):
        whole("s%d%s" % (q, "abcd"[n - 1]), "Seq %d Step %d" % (q, n), 0, -12, 12)

page("PULSE")
col("SEQUENCER")
choice("s1dst", "Seq 1 Target", TARGETS, 4)
choice("s2dst", "Seq 2 Target", TARGETS, 5)
choice("strig", "Seq Trigger", TRIG, 0)
col("PULSE")            # every undertone beats at its own division of the tempo
add("pulse", "Pulse", 0)
choice("prate", "Pulse Rate", PRATES, 2)
choice("pmode", "Pulse Mode", PMODES, 0)
add("plen", "Pulse Length", 50, 5, 100)
col("CLOCK")
choice("clock", "Clock Rate", CLOCKS, 1)
choice("run", "Clock Run", RUN, 1)

page("FX")
col("CHORUS")
add("chorus", "Chorus", 15)
add("chrate", "Chorus Rate", 0.5, 0.05, 8, "Hz", "log", dec=2)
add("chdepth", "Chorus Depth", 50)
add("width", "Width", 100, 0, 200)
col("DELAY")
add("dmix", "Delay", 0)
choice("dtime", "Delay Time", DIVS, 3)
add("dfb", "Delay Repeat", 40, 0, 95)
add("dtone", "Delay Tone", 60)
col("REVERB")
add("rmix", "Reverb", 22)
add("rsize", "Reverb Size", 60)
add("rdamp", "Reverb Damp", 45)
add("rmod", "Reverb Mod", 30)
slots = tone
add("drive", "Drive", 0)
add("low", "Low", 0, -12, 12, "dB", dec=1)
add("high", "High", 0, -12, 12, "dB", dec=1)
# on screen TONE is the last column, with Volume at the bottom
pages["FX"] = pages["FX"][1:] + [("TONE", tone[1:] + tone[:1])]

page("PLAY")
col("KEYS")
choice("voices", "Voices", VOICES, 3)
whole("bend", "Bend", 2, 1, 24, "st")
add("tune", "Fine Tune", 0, -100, 100, "ct")
col("TOUCH")
add("vellevel", "Vel Level", 40)
add("presslevel", "Pressure Level", 0)

# Display parameters, appended after the sound: the eight glow lamps (one per oscillator) and the two sequences'
# step lights. Not on a Q-Link, not automatable, no value text. The engine sets them (Undertonez.cpp, show()).
LAMPS = 8
page("LIVE")
col("LIVE")
for i in range(LAMPS):
    add("lamp%d" % (i + 1), "Lamp %d" % (i + 1), 0, 0, 1, "")
add("step1", "Step 1", 0, 0, 1, "")
add("step2", "Step 2", 0, 0, 1, "")

ID = {p[0]: i for i, p in enumerate(params)}
SOUND = ID["lamp1"]      # number of sound parameters (programs set these)
TABS = [("MIXTUR", 0, 0), ("MIXER", 1, 0), ("FORMANT", 2, 0), ("ENV", 3, 0), ("RHYTHM", 4, 0), ("PULSE", 4, 1),
        ("FX", 5, 0), ("PLAY", 5, 1)]       # (page, function key, sub-tab)


def generate():
    path = root / "plugin.json"
    p = json.loads(path.read_text())
    p.update(version=VERSION, uid=UID, url="https://greasy.wtf/cratez", description=DESCRIPTION)
    path.write_text(json.dumps(p, indent=2) + "\n")
    enum = ", ".join("k" + a[0] for a in params)
    counts = "constexpr int kSound = k%s, kLamps = %d;" % (params[SOUND][0], LAMPS)
    src = ["// Written by tools/panel.py: do not edit. The order and the ids are permanent.", "#pragma once",
           '#include "mpc_plugin.h"', "namespace ut {", "enum Param { " + enum + ", Count };", counts,
           "inline mpc::Param descriptor(int i) {", "    switch (i) {"]
    for i, (id, name, v, lo, hi, u, k, c, dec) in enumerate(params):
        a = '%s,%s,%s,"%s"' % (lo, hi, v, u)
        if k in ("float", "log"):
            a += ",%d" % dec
        if k == "choice":
            a = "{" + ",".join(json.dumps(t) for t in c) + "}," + str(v)
        if k == "bool":
            a = "false"
        src.append('    case %d: return mpc::%sParam("%s","%s",%s);' % (i, k, id, name, a))
    (root / "src/ut_params.h").write_text("\n".join(src + ["    default: return {};", "    }", "}", "}"]) + "\n")
    print("panel: %d parameters (%d sound + %d display), %d pages" % (len(params), SOUND, len(params) - SOUND, len(TABS)))


if __name__ == "__main__":
    generate()
