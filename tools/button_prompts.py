#!/usr/bin/env python3
"""PlayStation button prompts for the front end, drawn over the Xbox 360 ones.

The game's prompts are small APT movies in data0.big
(fe/ion/external/ion_sports07/platform/{proxy,xenon}/art/<button>.big), each a Xenos
texture (nested file 2) and one or more shapes (3, 5, ...) that map a
rectangle of the movie onto it. A shape is a 2x2 matrix and an offset from
movie space to texels, so some glyphs are stored transposed.

This redraws the glyphs in place, keeping each shape's silhouette (its alpha):
- A, B, X, Y: a dark disc with the cross, circle, square or triangle.
- LB, RB, LT, RT and the LB+RB / LT+RT pairs: the body as it is, with L1, R1,
  L2, R2 in place of the letters.
- The sticks (LS, RS, with or without arrows): L and R; clicking them: L3, R3.
- Start, Back and Guide: the Options lines, a Create burst and a home icon.
Only the texture blocks that change are re-encoded. The D-pad looks alike on
both pads and is left alone. The large controller diagram
(artassets/controllerbig) is swapped for the PS3 one on the disc
(PLAYSTATION_COPIES), which src/nhl3on3_ui_patch.cpp copies at startup.

Some movies carry PS3 art of their own and pick it with
extern.gPlatform == "PS3" or _global.gIsPS3() (PLATFORM_CHECKS): the menu
controller icons, the warm-up controller and the help screen's diagrams.
Those checks are made true; the others (saves, input, online) are left alone.

    button_prompts.py GAME_DIR --preview OUT_DIR   before/after PNGs

tools/ui_mod.py --emit-cpp writes the result into src/nhl3on3_ui_patches.inc.
"""
import argparse
import math
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ea_big  # noqa: E402
import xenos_texture as xt  # noqa: E402

# The menus import the proxy copy (platform/proxy/art/A and so on); the xenon
# folder holds the same art. Both are redrawn.
ART_DIRS = ["fe/ion/external/ion_sports07/platform/proxy/art/",
            "fe/ion/external/ion_sports07/platform/xenon/art/"]
FACE = {"a": "cross", "b": "circle", "x": "square", "y": "triangle"}
# Lettered buttons: (side, what follows it). A side of None is picked by
# comparing the letters with the singles' (the LB+RB and LT+RT pairs).
STICK_ARROWS = ("", "_all", "_d", "_l", "_lr", "_none", "_r", "_u", "_ud")
LETTERED = {"lb": ("L", "1"), "rb": ("R", "1"), "lt": ("L", "2"), "rt": ("R", "2"),
            "lbrb": (None, "1"), "ltrt": (None, "2"), "l3": ("L", "3"), "r3": ("R", "3"),
            **{f"las{a}": ("L", "") for a in STICK_ARROWS},
            **{f"ras{a}": ("R", "") for a in STICK_ARROWS}}
# Round buttons with a symbol: (symbol, width of the rim kept, in movie units).
SYMBOL = {"start": ("options", 1.5), "select": ("create", 2.0), "hud": ("home", 0.0)}
TARGETS = [*FACE, *LETTERED, *SYMBOL]

# (destination entry, its nested file, source entry, its nested file): same
# size and format (360x200 A8R8G8B8), with the callouts in the same places.
PLAYSTATION_COPIES = [
    ("fe/ion/artassets/controllerbig/controller_360.big", "2",
     "fe/ion/artassets/controllerbig/controller_ps3.big", "2"),
]

# (movie, offset in its Apt code, bytes there, bytes written).
# extern.gPlatform == "PS3": `pushConst 'PS3'; equals2; not` becomes
# `pop; pushFalse; not; not`, so the branch to the Xbox art is not taken.
# _global.gIsPS3(): `callMethod; not; not` becomes `callMethod; pop; pushTrue`.
PLATFORM_CHECKS = [
    # The controller icons on the controller select and lock screens.
    ("fe/ion/game/components/nhlcontrollers.big", 0xC64, "a23e4912", "17741212"),
    ("fe/ion/external/ion_sports07/components/stdcontroller.big", 0xE04, "a2034912", "17741212"),
    # The labelled controller of the warm-up screen.
    ("fe/ion/game/screens/playnow/05_warmup.big", 0x57F8, "a2704912", "17741212"),
    # Help screen: the skill stick and button diagrams, and their labels.
    ("fe/ion/game/screens/misc/helpscreen.big", 0x2E7F, "521212", "521773"),
    ("fe/ion/game/screens/misc/helpscreen.big", 0x30A1, "521212", "521773"),
]

# Screens that only know the Xbox controller icon (controllerready's "ADVANCE"
# banner, the pause menu) import it from the component movies; there its fill
# is pointed at the PS3 pad drawn in the same texture: (movie, shape file and
# fill index of the Xbox pad, shape file and fill index of the PS3 pad).
ICON_RETARGETS = [
    ("fe/ion/game/components/nhlcontrollers.big", "16", 0, "5", 1),
    ("fe/ion/external/ion_sports07/components/stdcontroller.big", "31", 1, "22", 1),
]
# The controller on the red base of controllerready's "ADVANCE" banner is the
# art folders' controllers movie, whose texture has no PS3 pad: the one from
# nhlcontrollers is painted over the Xbox one (shape file and fill index of
# each).
ICON_PASTE_SOURCE = ("fe/ion/game/components/nhlcontrollers.big", "5", 1)
ICON_PASTES = {"controllers": ("5", 1)}

# The usual colors of the PlayStation face symbols.
SYMBOL_COLOR = {"cross": (124, 178, 232), "circle": (255, 102, 102),
                "square": (216, 138, 201), "triangle": (64, 226, 160)}
DISC = (34, 34, 38)
RIM = (205, 205, 210)

K_8_8 = 0x0A
K_DXT4_5 = 0x14


def tiled(x, y, width, log_bpp):
    """Index of element (x, y) in a tiled surface `width` elements wide."""
    aligned = (width + 31) & ~31
    macro = ((x >> 5) + (y >> 5) * (aligned >> 5)) << (log_bpp + 7)
    micro = ((x & 7) + ((y & 0xE) << 2)) << log_bpp
    off = macro + ((micro & ~0xF) << 1) + (micro & 0xF) + ((y & 1) << 4)
    return (((off & ~0x1FF) << 3) + ((y & 16) << 7) + ((off & 0x1C0) << 2)
            + (((((y & 8) >> 2) + (x >> 3)) & 3) << 6) + (off & 0x3F)) >> log_bpp


def big_directory(data):
    count = struct.unpack(">I", data[8:12])[0]
    p, out = 16, []
    for _ in range(count):
        off, size = struct.unpack(">II", data[p:p + 8])
        end = data.index(b"\0", p + 8)
        out.append((data[p + 8:end].decode("latin1"), off, size))
        p = end + 1
    return out


class Texture:
    """A Xenos 2D texture in an RW4 file: 4096-byte header, then the data."""

    def __init__(self, rw4):
        self.rw4 = bytearray(rw4)
        _, w1, w2, _ = struct.unpack(">4I", rw4[0x17C:0x18C])
        self.format = w1 & 0x3F
        self.width = (w2 & 0x1FFF) + 1
        self.height = ((w2 >> 13) & 0x1FFF) + 1
        self.data = self.rw4[4096:]
        if self.format == K_8_8:  # alpha and luminance, two bytes a texel
            self.rgba = bytearray(self.width * self.height * 4)
            for y in range(self.height):
                for x in range(self.width):
                    o = tiled(x, y, self.width, 1) * 2
                    a, lum_ = self.data[o], self.data[o + 1]
                    i = (y * self.width + x) * 4
                    self.rgba[i:i + 4] = bytes((lum_, lum_, lum_, a))
            return
        if self.format != K_DXT4_5 or self.width % 4 or self.height % 4:
            raise ValueError(f"unsupported texture {self.format:#x} {self.width}x{self.height}")
        self.rgba = xt.decode_dxt5(bytes(self.data), self.width, self.height)

    def store(self, rgba):
        """Re-encodes the texels (8_8) or 4x4 blocks (DXT5) that changed."""
        if self.format == K_8_8:
            for y in range(self.height):
                for x in range(self.width):
                    i = (y * self.width + x) * 4
                    if rgba[i:i + 4] != self.rgba[i:i + 4]:
                        o = tiled(x, y, self.width, 1) * 2
                        self.data[o:o + 2] = bytes((rgba[i + 3], round(lum(rgba[i:i + 3]))))
            self.rgba = bytearray(rgba)
            self.rw4[4096:] = self.data
            return bytes(self.rw4)
        bw = self.width // 4
        for by in range(self.height // 4):
            for bx in range(bw):
                rows = [((by * 4 + r) * self.width + bx * 4) * 4 for r in range(4)]
                if all(rgba[o:o + 16] == self.rgba[o:o + 16] for o in rows):
                    continue
                px = [tuple(rgba[o + 4 * c:o + 4 * c + 4]) for o in rows for c in range(4)]
                i = xt.tiled_block(bx, by, bw) * 16
                self.data[i:i + 16] = xt._swap16(xt._encode_block(px))
        self.rgba = bytearray(rgba)
        self.rw4[4096:] = self.data
        return bytes(self.rw4)


class Shape:
    """A textured rectangle: texel = M * movie + t, M a signed permutation."""

    def __init__(self, data):
        a, b, c, d, tx, ty = struct.unpack(">6f", data[0x40:0x58])
        self.m, self.t = (a, b, c, d), (tx, ty)
        xs = [struct.unpack(">f", data[o:o + 4])[0] for o in range(0x60, 0x120, 0x20)]
        ys = [struct.unpack(">f", data[o + 4:o + 8])[0] for o in range(0x60, 0x120, 0x20)]
        self.x0, self.x1, self.y0, self.y1 = min(xs), max(xs), min(ys), max(ys)

    def texel(self, x, y):
        a, b, c, d = self.m
        return a * x + c * y + self.t[0], b * x + d * y + self.t[1]

    def movie(self, u, v):
        a, b, c, d = self.m
        det = a * d - b * c
        u, v = u - self.t[0], v - self.t[1]
        return (d * u - c * v) / det, (a * v - b * u) / det


# --- Drawing (signed distances in movie units, sampled 4x4 per texel) ---------

def seg_dist(px, py, ax, ay, bx, by):
    dx, dy = bx - ax, by - ay
    t = max(0.0, min(1.0, ((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy or 1)))
    return math.hypot(px - ax - t * dx, py - ay - t * dy)


def polyline_dist(px, py, pts):
    return min(seg_dist(px, py, *pts[i], *pts[i + 1]) for i in range(len(pts) - 1))


def arc(cx, cy, r, a0, a1, n=10):
    return [(cx + r * math.cos(math.radians(a0 + (a1 - a0) * k / n)),
             cy + r * math.sin(math.radians(a0 + (a1 - a0) * k / n))) for k in range(n + 1)]


# Stroke font, y down, cap height 1.
FONT = {
    "L": (0.52, [[(0, 0), (0, 1), (0.52, 1)]]),
    "R": (0.60, [[(0, 1), (0, 0), (0.32, 0)] + arc(0.32, 0.25, 0.25, -90, 90) + [(0, 0.5)],
                 [(0.30, 0.5), (0.60, 1)]]),
    "1": (0.36, [[(0, 0.22), (0.30, 0), (0.30, 1)]]),
    "2": (0.58, [arc(0.29, 0.28, 0.28, -165, 30) + [(0, 1), (0.58, 1)]]),
    "3": (0.56, [arc(0.28, 0.26, 0.26, -160, 90), arc(0.28, 0.75, 0.25, -90, 160)]),
}


def text_strokes(text, height, cx, cy):
    """Strokes of `text` centered on (cx, cy), and the stroke radius."""
    r = 0.12
    gap = 0.18 + 2 * r
    width = sum(FONT[ch][0] for ch in text) + gap * (len(text) - 1)
    # Scale so the strokes' outer edges span `height`.
    s = height / (1 + 2 * r)
    x = cx - width * s / 2
    out = []
    for ch in text:
        adv, lines = FONT[ch]
        out += [[(x + px * s, cy + (py - 0.5) * s) for px, py in line] for line in lines]
        x += (adv + gap) * s
    return out, r * s


def coverage(sdf, x, y):
    """Fraction of a 1x1 texel centered at (x, y) where sdf <= 0."""
    n = 0
    for j in range(4):
        for i in range(4):
            if sdf(x + (i - 1.5) / 4, y + (j - 1.5) / 4) <= 0:
                n += 1
    return n / 16


def symbol_sdf(kind, cx, cy, r):
    w = 0.12 * r  # half the stroke width
    if kind == "cross":
        s = 0.40 * r
        return lambda x, y: min(seg_dist(x, y, cx - s, cy - s, cx + s, cy + s),
                                seg_dist(x, y, cx - s, cy + s, cx + s, cy - s)) - w
    if kind == "circle":
        return lambda x, y: abs(math.hypot(x - cx, y - cy) - 0.42 * r) - w
    if kind == "square":
        s = 0.38 * r
        pts = [(cx - s, cy - s), (cx + s, cy - s), (cx + s, cy + s), (cx - s, cy + s), (cx - s, cy - s)]
        return lambda x, y: polyline_dist(x, y, pts) - w
    s = 0.50 * r  # triangle, centered on its centroid
    pts = [(cx + s * math.cos(math.radians(a)), cy + 0.06 * r + s * math.sin(math.radians(a)))
           for a in (-90, 30, 150, -90)]
    return lambda x, y: polyline_dist(x, y, pts) - w


def blend(dst, color, alpha):
    return tuple(round(d + (c - d) * alpha) for d, c in zip(dst, color))


# --- Redrawing one shape -------------------------------------------------------

def shape_texels(shape, tex):
    """[(u, v, x, y)]: the texels the shape covers, with their movie position."""
    corners = [shape.texel(x, y) for x in (shape.x0, shape.x1) for y in (shape.y0, shape.y1)]
    u0, u1 = int(min(c[0] for c in corners)), math.ceil(max(c[0] for c in corners))
    v0, v1 = int(min(c[1] for c in corners)), math.ceil(max(c[1] for c in corners))
    out = []
    for v in range(max(v0, 0), min(v1, tex.height)):
        for u in range(max(u0, 0), min(u1, tex.width)):
            out.append((u, v, *shape.movie(u + 0.5, v + 0.5)))
    return out


def lum(p):
    return 0.299 * p[0] + 0.587 * p[1] + 0.114 * p[2]


def redraw_face(rgba, tex, shape, kind):
    texels = shape_texels(shape, tex)
    px = {(u, v): tuple(rgba[(v * tex.width + u) * 4:(v * tex.width + u) * 4 + 4])
          for u, v, _, _ in texels}
    solid = [(x, y, px[u, v][3]) for u, v, x, y in texels if px[u, v][3] > 0]
    area = sum(a for _, _, a in solid) / 255
    cx = sum(x * a for x, _, a in solid) / (area * 255)
    cy = sum(y * a for _, y, a in solid) / (area * 255)
    r = math.sqrt(area / math.pi)
    sym = symbol_sdf(kind, cx, cy, r)
    for u, v, x, y in texels:
        a = px[u, v][3]
        if not a:
            continue
        color = blend(DISC, RIM, max(0.0, min(1.0, math.hypot(x - cx, y - cy) - (r - 2.2))))
        color = blend(color, SYMBOL_COLOR[kind], coverage(sym, x, y))
        o = (v * tex.width + u) * 4
        rgba[o:o + 4] = bytes((*color, a))


def iou(a, b):
    """Best overlap of two pixel sets, allowing a shift of a pixel."""
    return max(len(a & {(x + i, y + j) for x, y in b}) / len(a | {(x + i, y + j) for x, y in b})
               for i in (-1, 0, 1) for j in (-1, 0, 1))


def body_and_mark(rgba, tex, texels):
    """Splits the shape's opaque texels by brightness: the body is the larger
    part, the mark (letters, symbol) the rest. Returns (at, center, interior,
    body color, mark keys), texels keyed by movie cell."""
    # Keyed by movie cell (whole units), for neighbors; texels are 1x1 in movie space.
    at = {(math.floor(x), math.floor(y)): (u, v) for u, v, x, y in texels}
    center = {(math.floor(x), math.floor(y)): (x, y) for u, v, x, y in texels}
    alpha = {k: rgba[(v * tex.width + u) * 4 + 3] for k, (u, v) in at.items()}
    # Interior: opaque, with opaque neighbors (skips the antialiased rim).
    opaque = [k for k, a in alpha.items() if a >= 250]
    interior = {k for k in opaque if all(
        alpha.get((k[0] + i, k[1] + j), 0) >= 250 for i in (-1, 0, 1) for j in (-1, 0, 1))}
    lums = {k: lum(rgba[(at[k][1] * tex.width + at[k][0]) * 4:][:3]) for k in opaque}
    mid = (min(lums.values()) + max(lums.values())) / 2
    light = [k for k in opaque if lums[k] >= mid]
    dark = [k for k in opaque if lums[k] < mid]
    body, mark = (light, dark) if len(light) >= len(dark) else (dark, light)
    return at, center, interior, alpha, body, mark


def mean_color(rgba, tex, at, keys):
    return tuple(round(sum(rgba[(at[k][1] * tex.width + at[k][0]) * 4 + c] for k in keys)
                       / len(keys)) for c in range(3))


def redraw_lettered(rgba, tex, shape, side, suffix, refs):
    """Replaces the shape's letters (LB, RT, LS, ...) with `side` (L or R) and
    `suffix`. A side of None picks the side whose letters in `refs`
    ({side: [letter pixel sets]}) look most like these; refs, when given,
    collects the letters under their side."""
    at, center, interior, alpha, body, text = body_and_mark(rgba, tex, shape_texels(shape, tex))
    # The letters are inside the body.
    text = [k for k in text if k in interior]
    body_color, text_color = mean_color(rgba, tex, at, body), mean_color(rgba, tex, at, text)
    tx0, tx1 = min(k[0] for k in text), max(k[0] for k in text) + 1
    ty0, ty1 = min(k[1] for k in text), max(k[1] for k in text) + 1
    letters = frozenset((kx - tx0, ky - ty0) for kx, ky in text)
    if side is None:
        side = max("LR", key=lambda s: max((iou(letters, r) for r in refs.get(s, [])), default=0))
    if refs is not None:
        refs.setdefault(side, []).append(letters)
    # The letters' extent in movie units (texel centers +- half a texel).
    xs = [center[k][0] for k in text]
    ys = [center[k][1] for k in text]
    strokes, radius = text_strokes(side + suffix, max(ys) - min(ys) + 1,
                                   (min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2)

    def sdf(x, y):
        return min(polyline_dist(x, y, s) for s in strokes) - radius

    # Everything visible around the letters is repainted, so letter texels
    # on the body's edge (the stick's notches) go too.
    for (kx, ky), (u, v) in at.items():
        if not alpha[kx, ky] or not (tx0 - 1 <= kx < tx1 + 1 and ty0 - 1 <= ky < ty1 + 1):
            continue
        color = blend(body_color, text_color, coverage(sdf, *center[kx, ky]))
        o = (v * tex.width + u) * 4
        rgba[o:o + 4] = bytes((*color, alpha[kx, ky]))


def symbol_strokes(kind, cx, cy, r):
    """Polylines of a round button's symbol, and the stroke radius."""
    if kind == "options":  # three lines
        return [[(cx - 0.42 * r, cy + k * r), (cx + 0.42 * r, cy + k * r)]
                for k in (-0.30, 0, 0.30)], 0.08 * r
    if kind == "create":  # three rays from the lower left corner
        ox, oy = cx - 0.36 * r, cy + 0.36 * r
        return [[(ox + 0.36 * r * math.cos(math.radians(a)), oy + 0.36 * r * math.sin(math.radians(a))),
                 (ox + 0.88 * r * math.cos(math.radians(a)), oy + 0.88 * r * math.sin(math.radians(a)))]
                for a in (-90, -45, 0)], 0.08 * r
    # home: a house
    return [[(cx - 0.52 * r, cy + 0.02 * r), (cx, cy - 0.50 * r), (cx + 0.52 * r, cy + 0.02 * r)],
            [(cx - 0.34 * r, cy - 0.12 * r), (cx - 0.34 * r, cy + 0.44 * r),
             (cx + 0.34 * r, cy + 0.44 * r), (cx + 0.34 * r, cy - 0.12 * r)]], 0.08 * r


def redraw_symbol(rgba, tex, shape, kind, rim):
    """Redraws a round button's symbol, in the colors it had, keeping a rim
    of `rim` movie units."""
    at, center, interior, alpha, body, mark = body_and_mark(rgba, tex, shape_texels(shape, tex))
    body_color, mark_color = mean_color(rgba, tex, at, body), mean_color(rgba, tex, at, mark)
    solid = [k for k, a in alpha.items() if a >= 128]
    x0, x1 = min(center[k][0] for k in solid), max(center[k][0] for k in solid)
    y0, y1 = min(center[k][1] for k in solid), max(center[k][1] for k in solid)
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    r = (x1 - x0 + y1 - y0) / 4 + 0.5
    strokes, radius = symbol_strokes(kind, cx, cy, r)

    def sdf(x, y):
        return min(polyline_dist(x, y, s) for s in strokes) - radius

    for k, (u, v) in at.items():
        x, y = center[k]
        if not alpha[k] or math.hypot(x - cx, y - cy) > r - rim - 0.5:
            continue
        color = blend(body_color, mark_color, coverage(sdf, x, y))
        o = (v * tex.width + u) * 4
        rgba[o:o + 4] = bytes((*color, alpha[k]))


def redraw(entry_blob, button, refs):
    """The nested archive with its glyphs redrawn: (new bytes, before, after).
    The pairs (lbrb, ltrt) need the singles drawn first with the same refs."""
    blob = bytearray(entry_blob)
    files = {name: (off, size) for name, off, size in big_directory(blob)}
    tex_name = next(n for n, (o, s) in files.items() if blob[o:o + 4] == b"\x89RW4")
    o, s = files[tex_name]
    tex = Texture(blob[o:o + s])
    before = bytearray(tex.rgba)
    rgba = bytearray(tex.rgba)
    shapes = [Shape(blob[so:so + ss]) for n, (so, ss) in files.items()
              if ss == 0x120 and blob[so:so + 4] == b"\0\0\x01\x20"]
    for shape in shapes:
        if button in FACE:
            redraw_face(rgba, tex, shape, FACE[button])
        elif button in SYMBOL:
            redraw_symbol(rgba, tex, shape, *SYMBOL[button])
        else:
            side, suffix = LETTERED[button]
            # Only the shoulder letters teach the pairs which side is which.
            redraw_lettered(rgba, tex, shape, side, suffix,
                            refs if button[1] in "bt" else None)
    blob[o:o + s] = tex.store(rgba)
    return bytes(blob), (tex.width, tex.height, before), (tex.width, tex.height, rgba)


def playstation_entries(big):
    """Yields (archive entry, new uncompressed bytes, original uncompressed
    bytes) for every redrawn prompt, then the PLATFORM_CHECKS movies."""
    directory = {name: (off, size) for name, off, size in big_directory(big)}
    refs = {}
    for entry, button in ((f"{art}{b}.big", b) for art in ART_DIRS for b in TARGETS):
        off, size = directory[entry]
        original = ea_big.unpack(big[off:off + size])
        new, _, _ = redraw(original, button, refs)
        yield entry, new, original
    for entry, (shape, fill) in ((f"{art}{n}.big", f) for art in ART_DIRS
                                 for n, f in ICON_PASTES.items()):
        off, size = directory[entry]
        original = ea_big.unpack(big[off:off + size])
        yield entry, paste_icon(big, original, shape, fill), original
    yield from platform_entries(big)


def fills(shape):
    """[(offset of the matrix, (a, b, c, d, tx, ty), movie rect)] for each
    textured fill of a shape file. The matrix follows the fill's 0xFFFFFFFF
    marker by 16 bytes, its six vertices (x, y every 32 bytes) by 32."""
    out, i = [], 0
    while (i := shape.find(b"\xff\xff\xff\xff\x00\x00\x00", i)) >= 0:
        m = i + 0x10
        pts = [struct.unpack(">2f", shape[p:p + 8]) for p in range(m + 0x20, m + 0xE0, 0x20)]
        xs, ys = [p[0] for p in pts], [p[1] for p in pts]
        out.append((m, struct.unpack(">6f", shape[m:m + 24]), (min(xs), min(ys), max(xs), max(ys))))
        i += 8
    return out


def retarget(blob, files, dst, dst_fill, src, src_fill):
    """Points fill dst_fill of shape file dst at the texels fill src_fill of
    shape file src shows, stretched over the destination's own rectangle."""
    (so, _), (do, ds) = files[src], files[dst]
    _, (a, b, c, d, tx, ty), (x0, y0, x1, y1) = fills(blob[so:so + files[src][1]])[src_fill]
    m, _, (X0, Y0, X1, Y1) = fills(blob[do:do + ds])[dst_fill]
    sx, sy = (x1 - x0) / (X1 - X0), (y1 - y0) / (Y1 - Y0)
    a2, b2, c2, d2 = a * sx, b * sx, c * sy, d * sy
    # The source's (x0, y0) corner lands on the destination's (X0, Y0).
    u0, v0 = a * x0 + c * y0 + tx, b * x0 + d * y0 + ty
    t2 = (u0 - a2 * X0 - c2 * Y0, v0 - b2 * X0 - d2 * Y0)
    blob[do + m:do + m + 24] = struct.pack(">6f", a2, b2, c2, d2, *t2)


def fill_texels(blob, files, shape, fill):
    """The fill's texture rectangle (u0, v0, u1, v1) and whether it is
    transposed (movie x runs along v)."""
    o, s = files[shape]
    _, (a, b, c, d, tx, ty), (x0, y0, x1, y1) = fills(blob[o:o + s])[fill]
    us = [a * x + c * y + tx for x in (x0, x1) for y in (y0, y1)]
    vs = [b * x + d * y + ty for x in (x0, x1) for y in (y0, y1)]
    return (min(us), min(vs), max(us), max(vs)), abs(b) > abs(a)


def texture_of(blob, files):
    name = next(n for n, (o, s) in files.items() if blob[o:o + 4] == b"\x89RW4")
    o, s = files[name]
    return name, Texture(blob[o:o + s])


def paste_icon(big, entry_blob, shape, fill):
    """The art movie with the PS3 pad (ICON_PASTE_SOURCE) painted over the
    texels of the given fill, scaled to fit and centered."""
    directory = {n: (o, s) for n, o, s in big_directory(big)}
    src_entry, src_shape, src_fill = ICON_PASTE_SOURCE
    o, s = directory[src_entry]
    src_blob = ea_big.unpack(big[o:o + s])
    src_files = {n: (o, s) for n, o, s in big_directory(src_blob)}
    _, src = texture_of(src_blob, src_files)
    (su0, sv0, su1, sv1), src_t = fill_texels(src_blob, src_files, src_shape, src_fill)

    blob = bytearray(entry_blob)
    files = {n: (o, s) for n, o, s in big_directory(blob)}
    tex_name, tex = texture_of(blob, files)
    (du0, dv0, du1, dv1), dst_t = fill_texels(blob, files, shape, fill)
    if src_t != dst_t:
        raise ValueError("the pads are drawn in different orientations")
    scale = min((du1 - du0) / (su1 - su0), (dv1 - dv0) / (sv1 - sv0))
    ou = du0 + ((du1 - du0) - (su1 - su0) * scale) / 2
    ov = dv0 + ((dv1 - dv0) - (sv1 - sv0) * scale) / 2
    rgba = bytearray(tex.rgba)
    for v in range(int(dv0), math.ceil(dv1)):
        for u in range(int(du0), math.ceil(du1)):
            # Average 4x4 samples of the source, weighted by alpha.
            acc, alpha = [0.0, 0.0, 0.0], 0.0
            for j in range(4):
                for i in range(4):
                    sx = su0 + (u + (i + 0.5) / 4 - ou) / scale
                    sy = sv0 + (v + (j + 0.5) / 4 - ov) / scale
                    if not (su0 <= sx < su1 and sv0 <= sy < sv1):
                        continue
                    p = src.rgba[(int(sy) * src.width + int(sx)) * 4:][:4]
                    alpha += p[3]
                    for k in range(3):
                        acc[k] += p[k] * p[3]
            o = (v * tex.width + u) * 4
            color = tuple(round(x / alpha) for x in acc) if alpha else (0, 0, 0)
            rgba[o:o + 4] = bytes((*color, round(alpha / 16)))
    o, s = files[tex_name]
    blob[o:o + s] = tex.store(rgba)
    return bytes(blob)


def platform_entries(big):
    """Yields (archive entry, new uncompressed bytes, original uncompressed
    bytes) for the movies in PLATFORM_CHECKS and ICON_RETARGETS."""
    directory = {name: (off, size) for name, off, size in big_directory(big)}
    patched = {}

    def load(entry):
        if entry not in patched:
            off, size = directory[entry]
            original = ea_big.unpack(big[off:off + size])
            patched[entry] = (original, bytearray(original))
        return patched[entry][1]

    for entry, dst, dst_fill, src, src_fill in ICON_RETARGETS:
        blob = load(entry)
        retarget(blob, {n: (o, s) for n, o, s in big_directory(blob)}, dst, dst_fill, src, src_fill)
    for entry, at, old, new in PLATFORM_CHECKS:
        blob = load(entry)
        apt_off, apt_size = next((o, s) for n, o, s in big_directory(blob) if n == "0")
        old, new = bytes.fromhex(old), bytes.fromhex(new)
        if at + len(old) > apt_size or blob[apt_off + at:apt_off + at + len(old)] != old:
            raise ValueError(f"{entry}: unexpected bytes at {at:#x}; wrong game version?")
        blob[apt_off + at:apt_off + at + len(new)] = new
    for entry, (original, blob) in patched.items():
        yield entry, bytes(blob), original


def preview(game_dir, out_dir):
    big = open(os.path.join(game_dir, "data0.big.orig") if os.path.exists(
        os.path.join(game_dir, "data0.big.orig")) else os.path.join(game_dir, "data0.big"),
        "rb").read()
    directory = {name: (off, size) for name, off, size in big_directory(big)}
    os.makedirs(out_dir, exist_ok=True)
    scale, rows, refs = 6, [], {}
    for button in TARGETS:
        off, size = directory[f"{ART_DIRS[0]}{button}.big"]
        _, before, after = redraw(ea_big.unpack(big[off:off + size]), button, refs)
        rows.append((button, before, after))
    width = max(w for _, (w, _, _), _ in rows) * 2 * scale + 3 * scale
    height = sum(h for _, (_, h, _), _ in rows) * scale
    sheet = bytearray(b"\x70\x70\x78\xff" * (width * height))
    y0 = 0
    for _, (w, h, a), (_, _, b) in rows:
        for k, img in enumerate((a, b)):
            x0 = k * (w * scale + 3 * scale)
            for y in range(h * scale):
                for x in range(w * scale):
                    p = img[((y // scale) * w + x // scale) * 4:][:4]
                    o = ((y0 + y) * width + x0 + x) * 4
                    sheet[o:o + 4] = bytes((*blend((0x70, 0x70, 0x78), p[:3], p[3] / 255), 255))
        y0 += h * scale
    path = os.path.join(out_dir, "button_prompts.png")
    xt.write_png(path, width, height, sheet)
    print(f"wrote {path}")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("game_dir")
    ap.add_argument("--preview", metavar="OUT_DIR", required=True)
    args = ap.parse_args()
    preview(args.game_dir, args.preview)


if __name__ == "__main__":
    main()
