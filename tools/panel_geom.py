"""panel_geom.py - where everything sits on Undertonez's eight pages, in final screen pixels (1280 x 628).

The print painter (panel_paint.py), the Blender bake (render_plates.py) and the skin (make_skin.py) all read this one
file, so the art, the hardware and the touch areas cannot drift apart. It needs only panel.py (the parameter contract).

The bake's camera is orthographic and tilted TILT degrees, so a rectangle on the panel stays a rectangle on the screen
and a point of the panel's top lands exactly where it is written here. Only things that stand up shift upwards, by
height * sin(TILT) * PPU pixels (a knob's cap: about 9 px).

The instrument: a warm anthracite steel panel between two dark oak cheeks, brass trim. Every Q-Link column is a
printed frame with an ivory header tab; in it up to four cells, each a knob on the left, its name in print and its
live value in a small glass read-out. MIXTUR adds the string window on the left (eight strings, one per oscillator)
and the two sequences' step lights under it.
"""
import math

import panel

W, H = 1280, 628
PPU = 100.0
TILT = 15.0
CT = math.cos(math.radians(TILT))    # a circle on the panel is this much flatter on the screen
PANEL_Z = 0.42                    # top of the panel over the chassis
CHEEK = 36                        # each wooden cheek, in screen pixels
KNOB = (0.33, 0.37)               # skirt radius and height, in units (1 unit = PPU pixels)
CAP = 0.56                        # the cap's radius, in skirt radii
SWEEP = 270.0                     # a knob's travel in degrees, centred on 12 o'clock

HEADER_Y = 32                     # centre line of the header print
COL_TOP, COL_BOT = 64, 620        # a column's printed frame
TAB_H = 26                        # its header tab
ROW0, PITCH, CELL_H = 98, 129, 124
WIN_H = 42                        # a read-out's glass


def columns_x(page):
    """(x of the first column, column width, gap)."""
    return (470, 250, 8) if page == "MIXTUR" else (44, 292, 8)


def cell_rect(page, c, r):
    x0, w, gap = columns_x(page)
    x = x0 + (w + gap) * c
    return (x + 5, ROW0 + PITCH * r, x + w - 5, ROW0 + PITCH * r + CELL_H)


def parts(cell):
    """Where a cell's parts are: knob centre on the panel, the name's left-middle point, the read-out's glass."""
    x0, y0, x1, y1 = cell
    return dict(knob=(x0 + 50, y0 + 66), name=(x0 + 104, y0 + 36), window=(x0 + 100, y0 + 56, x1 - 5, y0 + 56 + WIN_H))


# ---- MIXTUR's left side: the string window and the step lights -------------------------------------------------------
LAMP_FRAME = (44, COL_TOP, 462, COL_BOT)  # the window's printed frame (the names are from the first skin's lamps;
LAMP_GLASS = (62, 104, 444, 500)          # the baked plates read them) and its glass
# Behind the glass: one string per oscillator. An undertone / n is a string n times as long, so each divider's brass
# bridge stands at its number on a scale where every octave down is the same step to the right.
STR_W, STR_H = 306, 38                    # one string's bed
STR_X = LAMP_GLASS[0] + 68                # left edge of the beds
STR_ROWS = [[LAMP_GLASS[1] + top + 40 * j for j in range(4)] for top in (34, 230)]   # manual A, manual B: master, sub 1-3
STR_CAPTION = (18, 214)                   # centre line of each manual's caption, from the top of the glass
STR_VALUE = (LAMP_GLASS[0] + 4, 62)       # the divider's read-out left of its string: x, width
STR_NUT, STR_ONE, STR_SPAN, STR_END = 6, 40, 256, 300     # in a bed: the nut, the bridge at / 1, from / 1 to / 24, the tail pin
DIVS = 24


def string_stop(n):
    """x of the bridge for divider n (1-24), from the left edge of the bed."""
    return STR_ONE + STR_SPAN * math.log2(n) / math.log2(DIVS)


STEP_Y = (546, 592)                       # centre lines of the two rows of step lights
STEP_X = [228 + 62 * i for i in range(4)]
STEP_R = 12                               # a step light's lens


# ---- what is on each page -------------------------------------------------------------------------------------------
SUBTITLE = {
    "MIXTUR": "undertones: the key's pitch divided by 1 to 24",
    "MIXER": "how loud each master and divider is, and their wave",
    "FORMANT": "two formant filters, side by side",
    "ENV": "envelopes and the LFO",
    "RHYTHM": "four dividers of the tempo step two sequences",
    "PULSE": "what the sequences move, and undertones that beat",
    "FX": "effects",
    "PLAY": "playing",
}
# Notes: (column, lines). A column the page does not have becomes a NOTES frame of its own (first line = its title);
# otherwise the lines go under that column's cells.
NOTES = {
    "MIXER": [(3, ["Tube Drive pushes the mix", "into the formant filters."])],
    "FORMANT": [(3, ["NOTES", "A formant is a fixed peak", "in the tone, like the shape", "of a mouth or a horn.", "",
                     "Low lets everything under", "its frequency through, Band", "only what is near it. Off", "takes a filter out.", "",
                     "Level over 70 % starts to", "clip: the brassy edge.", "",
                     "Key 100 % makes the", "formants follow the keys."])],
    "PULSE": [(3, ["HOW IT WORKS", "RHYTHM: each of the four", "clocks fires every so many", "steps of Clock Rate and",
                   "moves the sequence it is", "routed to one step on.", "",
                   "A sequence adds its step to", "a manual's pitch (semitones)", "or to its three dividers.", "",
                   "PULSE: every undertone", "beats by itself: / 3 once", "every 3 periods (Under) or", "3 times a period (Over)."])],
    "PLAY": [(1, ["Pressure Level: press into", "the pad or key to swell", "the note, like leaning on", "a string manual."]),
             (2, ["HOW IT WORKS", "Each manual has a master", "at the pitch of the key and", "three dividers.", "",
                  "A divider set to / 3 plays", "one third of that pitch:", "an undertone, locked to", "its master.", "",
                  "/ 2 is an octave below,", "/ 3 adds a fifth below that,", "/ 4 two octaves, / 5 a", "major third below that..."]),
             (3, ["TRY THIS", "Set a manual to / 4 / 5 / 6", "with the master off: one", "key plays a minor chord.", "",
                  "Octave lifts the masters", "so the undertones land", "where you want them.", "",
                  "Mono or Legato + Glide", "slides between notes like", "a wire pressed on a rail."])],
}
PREFIX = ("A ", "B ", "F1 ", "F2 ", "Amp ", "Mod ", "LFO ", "Chorus ", "Delay ", "Reverb ", "Pulse ", "Clock ")
NAMES = {"ashape": "A SHAPE", "bshape": "B SHAPE", "ncolor": "COLOR", "fenv": "ENVELOPE", "fkey": "KEY TRACK",
         "fvel": "VELOCITY", "fpress": "PRESSURE", "lformant": "FORMANT", "s1dst": "SEQ 1 TO", "s2dst": "SEQ 2 TO",
         "strig": "TRIGGER", "wheelvib": "WHEEL VIB", "presslevel": "PRESSURE", "vellevel": "VELOCITY"}
for _q in (1, 2):
    for _n in (1, 2, 3, 4):
        NAMES["s%d%s" % (_q, "abcd"[_n - 1])] = "STEP %d" % _n
for _n in (1, 2, 3, 4):
    NAMES["r%ddiv" % _n] = "RHYTHM %d" % _n
    NAMES["r%dto" % _n] = "RHYTHM %d TO" % _n
ICONS = {"lshape": "lshape", "f1type": "ftype", "f2type": "ftype"}
PAGES = [t[0] for t in panel.TABS]


def short(i):
    """A cell's printed name drops the column's own word: 'Amp Attack' under LOUDNESS reads 'ATTACK'."""
    if panel.params[i][0] in NAMES:
        return NAMES[panel.params[i][0]]
    n = panel.params[i][1]
    for pre in PREFIX:
        if n.startswith(pre) and len(n) > len(pre):
            n = n[len(pre):]
            break
    return n.upper()


def columns(page):
    """[(caption, frame rectangle, [(parameter index, cell rectangle)])] for a page's Q-Link columns."""
    x0, w, gap = columns_x(page)
    out = []
    for c, (caption, ids) in enumerate(panel.pages[page]):
        x = x0 + (w + gap) * c
        out.append((caption, (x, COL_TOP, x + w, COL_BOT), [(i, cell_rect(page, c, r)) for r, i in enumerate(ids)]))
    return out


def cells(page):
    """Every knob cell of a page: (parameter index, cell rectangle)."""
    return [q for _, _, col in columns(page) for q in col]


def notes(page):
    """(frame rectangle or None, title or None, x, first baseline y, lines) for each block of notes."""
    x0, w, gap = columns_x(page)
    n = len(panel.pages[page])
    out = []
    for c, lines in NOTES.get(page, []):
        x = x0 + (w + gap) * c
        if c >= n:
            out.append(((x, COL_TOP, x + w, COL_BOT), lines[0], x + 16, COL_TOP + 58, lines[1:]))
        else:
            rows = len(panel.pages[page][c][1])
            out.append((None, None, x + 16, ROW0 + PITCH * rows + 22, lines))
    return out
