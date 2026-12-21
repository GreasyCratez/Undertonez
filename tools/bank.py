"""Undertonez factory programs: the source of truth. Writes src/ut_bank.h.

    python tools/bank.py            write the header (uses tools/bank_levels.json when it is there)
    python tools/bank.py --level    read build/levels.txt (written by the probe) and store a Volume for every program
                                    so they all play at about the same loudness, then write the header

A program is a name plus the parameters that differ from the defaults (ids from tools/panel.py; a choice may be given
by its name). Names are moods and workshop words, never brands or artists.
"""
import json, sys, pathlib
import panel

root = pathlib.Path(__file__).resolve().parents[1]
TARGET_DB = -19.0       # RMS of the probe's four-note chord (or its one bass note) over three seconds
PEAK_MAX = 0.62         # ... but never a peak above this


def prog(name, **kw):
    v = {}
    for k, x in kw.items():
        assert k in panel.ID, (name, k)
        p = panel.params[panel.ID[k]]
        if isinstance(x, str):
            assert p[6] == "choice" and x in p[7], (name, k, x)
            x = p[7].index(x)
        v[k] = x
    return name, v


def subs(m, a, b, c):
    return {m + "div1": a, m + "div2": b, m + "div3": c}


def mix(m, master, a, b, c):
    return {m + "master": master, m + "mix1": a, m + "mix2": b, m + "mix3": c}


def seq(q, a, b, c, d):
    return {"s%da" % q: a, "s%db" % q: b, "s%dc" % q: c, "s%dd" % q: d}


def clocks(a, b, c, d):
    return dict(r1div=a, r2div=b, r3div=c, r4div=d)


def routes(a, b, c="Off", d="Off"):
    return dict(r1to=a, r2to=b, r3to=c, r4to=d)


DRY = dict(chorus=0, rmix=0, dmix=0)

PROGRAMS = [
    # ---- the instrument as it is: both manuals, the first undertones ----
    prog("Mixtur One", **subs("a", 2, 3, 4), **subs("b", 2, 5, 6), binterval=0, detune=12, f1freq=900, f2freq=2400),
    prog("Minor Machine", octave=3, **subs("a", 4, 5, 6), **mix("a", 0, 80, 80, 80), blevel=0, f1freq=1400, f1res=25,
         f2type="Off", aatk=20, arel=700, chorus=30, rmix=30, spread=80),
    prog("Undertow", octave=2, **subs("a", 2, 3, 5), **subs("b", 3, 4, 7), **mix("a", 30, 70, 70, 60), **mix("b", 0, 60, 60, 50),
         detune=20, aatk=900, arel=2500, asus=100, f1freq=600, fenv=10, matk=3000, msus=100, chorus=35, rmix=45, rsize=75,
         spread=100, drift=30),
    prog("Cathedral Floor", octave=1, **subs("a", 2, 4, 8), **subs("b", 3, 6, 12), **mix("a", 60, 80, 70, 60),
         **mix("b", 0, 60, 50, 40), ashape=30, f1freq=500, f1res=15, f2freq=1800, f2level=30, aatk=400, arel=3000, asus=100,
         rmix=55, rsize=85, chorus=20, tdrive=10),
    prog("Formant Choir", octave=2, **subs("a", 2, 3, 4), **subs("b", 2, 3, 5), binterval=0, detune=25,
         f1type="Band", f1freq=650, f1res=62, f1level=100, f2type="Band", f2freq=1100, f2res=66, f2level=90,
         fkey=10, fenv=0, aatk=250, arel=1200, asus=100, vib=10, lfade=800, lformant=12, lrate=0.3, chorus=40, rmix=40,
         spread=90),
    prog("Slow Mixture", octave=2, **subs("a", 3, 5, 7), **subs("b", 4, 6, 9), **mix("a", 0, 70, 70, 70), **mix("b", 0, 60, 60, 60),
         aatk=1500, arel=3500, asus=100, f1freq=450, fenv=45, matk=5000, mdec=4000, msus=60, f2level=25, rmix=50, rsize=80,
         chorus=30, spread=100, lsync="4 Bars", lformant=20),
    # ---- the string manual: one voice, glide, pressure ----
    prog("Rail Glide", voices="Legato", glide=140, octave=1, **subs("a", 2, 3, 4), **mix("a", 80, 60, 30, 0), blevel=0,
         f1freq=1100, f1res=30, fenv=25, fkey=60, wheelvib=60, vib=8, lfade=600, presslevel=40, fpress=40, dmix=18, rmix=22,
         spread=20),
    prog("Trumpet Rail", voices="Legato", glide=60, octave=1, **subs("a", 2, 2, 2), **mix("a", 90, 50, 0, 0), blevel=0,
         f1type="Band", f1freq=1300, f1res=40, f1level=100, f2type="Low", f2freq=2600, f2res=20, f2level=100,
         tdrive=65, fenv=35, mdec=250, msus=40, aatk=25, fkey=50, vib=6, lfade=500, rmix=25, spread=0),
    prog("Cello Wire", voices="Legato", glide=90, octave=0, **subs("a", 2, 3, 4), **mix("a", 80, 70, 25, 10), blevel=40,
         **mix("b", 40, 0, 0, 0), detune=8, f1freq=800, f1res=35, f2type="Band", f2freq=2600, f2res=50, f2level=35,
         aatk=90, arel=500, vib=10, lrate=5.2, lfade=700, fkey=55, rmix=28, tdrive=30, spread=30),
    prog("Reed Manual", voices="Legato", glide=30, octave=1, ashape=100, **subs("a", 2, 3, 4), **mix("a", 80, 40, 0, 0),
         blevel=0, f1type="Band", f1freq=1500, f1res=55, f2freq=900, f2type="Low", f2level=60, aatk=30, fkey=60,
         vib=5, lfade=400, rmix=20, spread=0),
    prog("Bird Alarm", voices="Legato", glide=220, octave=3, **subs("a", 2, 3, 5), **mix("a", 80, 40, 20, 10), blevel=0,
         f1type="Band", f1freq=3200, f1res=70, f2type="Band", f2freq=5200, f2res=70, f2level=80, fkey=80,
         lrate=11, vib=45, trem=60, lfade=0, lshape="Triangle", noise=18, ncolor=80, aatk=15, arel=250, dmix=25,
         dtime="1/8 D", rmix=30, wheelvib=100, spread=40),
    # ---- bass ----
    prog("Sub Pedal", voices="Mono", octave=0, **subs("a", 2, 4, 2), **mix("a", 70, 90, 50, 0), blevel=0, f1freq=380,
         f1res=20, f2type="Off", fenv=35, mdec=300, fkey=50, arel=160, spread=0, glide=0, **DRY),
    prog("Divider Bass", voices="Mono", octave=1, ashape=100, **subs("a", 2, 4, 3), **mix("a", 0, 90, 70, 30), blevel=0,
         f1freq=300, f1res=55, fenv=60, mdec=220, msus=0, f2type="Off", fkey=40, arel=140, tdrive=45, spread=0, glide=0,
         **DRY),
    prog("Fifth Under", voices="Legato", glide=50, octave=1, **subs("a", 2, 3, 6), **mix("a", 60, 80, 80, 50), blevel=0,
         f1freq=700, f1res=30, fenv=40, mdec=400, f2type="Off", arel=200, tdrive=35, spread=10, chorus=10, rmix=10, dmix=0),
    # ---- keys and plucks ----
    prog("Glass Dividers", octave=3, **subs("a", 2, 3, 4), **subs("b", 5, 6, 8), **mix("a", 40, 70, 60, 50),
         **mix("b", 0, 40, 40, 30), f1freq=2500, f1res=20, fenv=40, mdec=350, msus=0, adec=900, asus=0, arel=900, aatk=2,
         rmix=40, dmix=20, chorus=15, spread=90, fvel=50),
    prog("Workshop Keys", octave=2, ashape=60, bshape=60, **subs("a", 2, 3, 4), **subs("b", 2, 4, 6), detune=10,
         f1freq=900, f1res=25, fenv=50, mdec=450, msus=10, adec=1500, asus=30, arel=400, aatk=3, chorus=35, rmix=20,
         fvel=45),
    prog("Brass Mixture", octave=2, **subs("a", 2, 3, 4), **subs("b", 2, 3, 5), binterval=0, detune=18, f1freq=500,
         f1res=20, fenv=60, matk=60, mdec=700, msus=55, aatk=40, arel=350, tdrive=50, chorus=20, rmix=25, f2level=30),
    # ---- rhythm: the sequences walk the undertones ----
    prog("Sub Walker", octave=2, **subs("a", 2, 3, 4), **mix("a", 30, 80, 70, 60), blevel=0, **clocks(4, 3, 4, 5),
         **routes("Seq 1", "Seq 1"), **seq(1, 0, 1, 2, 4), s1dst="A Subs", strig="Retrigger", adec=260, asus=20,
         f1freq=800, fenv=50, mdec=200, msus=0, dmix=25, dtime="1/8 D", rmix=20),
    prog("Three On Four", octave=2, **subs("a", 2, 3, 4), **subs("b", 3, 4, 5), **mix("a", 0, 80, 70, 60),
         **mix("b", 0, 70, 60, 50), **clocks(3, 4, 4, 5), **routes("Seq 1", "Seq 2"), **seq(1, 0, 2, 1, 3),
         **seq(2, 0, 1, 0, 2), s1dst="A Subs", s2dst="B Subs", strig="Retrigger", adec=300, asus=30, f1freq=900,
         fenv=45, mdec=260, msus=0, dmix=20, rmix=25, spread=100),
    prog("Clockwork", octave=2, ashape=100, **subs("a", 2, 4, 6), **mix("a", 50, 80, 60, 50), blevel=0,
         **clocks(2, 3, 5, 7), **routes("Seq 1", "Seq 1", "Seq 1", "Off"), **seq(1, 0, 7, 12, 5), s1dst="Pitch",
         strig="Retrigger", adec=180, asus=0, f1freq=700, f1res=45, fenv=55, mdec=160, msus=0, dmix=28, dtime="1/8",
         rmix=18, clock="1/16"),
    prog("Five Against Seven", octave=2, **subs("a", 2, 3, 4), **subs("b", 2, 5, 7), binterval=7, **clocks(5, 7, 4, 3),
         **routes("Seq 1", "Seq 2"), **seq(1, 0, 3, 7, 10), **seq(2, 0, -2, 5, 3), s1dst="A Pitch", s2dst="B Pitch",
         strig="Retrigger", adec=400, asus=25, f1freq=1000, fenv=40, mdec=300, msus=0, dmix=22, rmix=30, spread=100),
    prog("Night Shift", voices="Mono", octave=1, ashape=80, **subs("a", 2, 3, 4), **mix("a", 60, 80, 40, 30), blevel=0,
         **clocks(2, 6, 4, 5), **routes("Seq 1", "Seq 2"), **seq(1, 0, 0, 12, 0), **seq(2, 0, 3, 5, -2), s1dst="A Pitch",
         s2dst="A Pitch", strig="Retrigger", adec=160, asus=0, f1freq=350, f1res=60, fenv=65, mdec=180, msus=0,
         f2type="Off", tdrive=45, dmix=20, rmix=8, chorus=0, spread=0, glide=0),
    # ---- pulse: every undertone beats at its own division of the tempo ----
    prog("Pulse Chord", octave=3, **subs("a", 2, 3, 4), **subs("b", 5, 6, 7), **mix("a", 0, 80, 80, 80),
         **mix("b", 0, 80, 80, 80), blevel=80, pulse=100, prate="1/8", pmode="Under", plen=60, asus=100, arel=600,
         f1freq=1800, f1res=20, fenv=0, f2level=40, dmix=20, rmix=35, spread=100),
    prog("Wheel Of Light", octave=3, **subs("a", 2, 3, 4), **subs("b", 5, 6, 8), **mix("a", 70, 70, 70, 70),
         **mix("b", 0, 70, 70, 70), blevel=80, pulse=100, prate="1 Bar", pmode="Over", plen=45, asus=100, arel=900,
         f1freq=2200, f1res=15, f2type="Off", rmix=40, dmix=15, spread=100, chorus=20),
    prog("Slow Gears", octave=2, **subs("a", 3, 4, 5), **subs("b", 6, 7, 9), **mix("a", 0, 80, 80, 80),
         **mix("b", 0, 70, 70, 70), blevel=80, pulse=85, prate="1/4", pmode="Under", plen=100, aatk=200, asus=100,
         arel=2000, f1freq=1200, fenv=0, rmix=50, rsize=80, chorus=30, spread=100),
    # ---- noise and odd ones ----
    prog("Wind On Wire", octave=2, **subs("a", 2, 3, 4), **mix("a", 0, 40, 30, 20), blevel=0, noise=80, ncolor=55,
         f1type="Band", f1freq=900, f1res=75, f2type="Band", f2freq=2400, f2res=75, f2level=80, fkey=100,
         aatk=700, arel=2500, asus=100, lrate=0.15, lformant=25, lshape="Drift", rmix=50, rsize=75, spread=70),
    prog("Seventh Deep", octave=2, **subs("a", 4, 5, 7), **subs("b", 6, 7, 9), **mix("a", 0, 80, 70, 70), **mix("b", 0, 60, 60, 50),
         ashape=40, f1freq=700, f1res=30, fenv=30, mdec=1200, aatk=60, arel=1200, chorus=35, rmix=35, spread=100),
    prog("Bare Dividers", **subs("a", 2, 3, 4), blevel=0, f1type="Off", f2type="Off", spread=0, drift=0, tdrive=0,
         arel=200, glide=0, **DRY),
]


def main():
    levels_file = root / "tools/bank_levels.json"
    levels = json.loads(levels_file.read_text()) if levels_file.exists() else {}
    if "--level" in sys.argv:
        import math
        for line in (root / "build/levels.txt").read_text().splitlines():
            parts = line.split("\t")
            if len(parts) < 4 or parts[0] != "LEVEL":
                continue
            name, rms, peak = parts[1], float(parts[2]), float(parts[3])
            now = levels.get(name, panel.params[0][2])
            step = min(TARGET_DB - rms, 20 * math.log10(PEAK_MAX / max(peak, 1e-6)))
            levels[name] = round(max(-30.0, min(3.0, now + step)), 1)
        levels_file.write_text(json.dumps(levels, indent=1) + "\n")
    names = [n for n, _ in PROGRAMS]
    assert len(set(names)) == len(names)
    out = ["// Written by tools/bank.py: do not edit.", "#pragma once", '#include "ut_params.h"', "namespace ut {",
           "struct BankValue { int id; float value; };", "struct BankProgram { const char* name; int count; BankValue values[56]; };",
           "static const BankProgram factoryBank[] = {"]
    for name, v in PROGRAMS:
        v = dict(v)
        if name in levels:
            v["volume"] = levels[name]
        for k, x in v.items():
            _, _, _, lo, hi, _, _, _, _ = panel.params[panel.ID[k]]
            assert lo <= x <= hi, (name, k, x)
        assert len(v) <= 56 and len(name) <= 24, name
        items = ", ".join("{k%s, %gf}" % (k, x) if isinstance(x, float) and x != int(x) else "{k%s, %d}" % (k, x)
                          for k, x in v.items())
        out.append('    {"%s", %d, {%s}},' % (name, len(v), items))
    out += ["};", "}"]
    (root / "src/ut_bank.h").write_text("\n".join(out) + "\n")
    print("bank: %d programs%s" % (len(PROGRAMS), "" if levels else " (not levelled yet)"))


if __name__ == "__main__":
    main()
