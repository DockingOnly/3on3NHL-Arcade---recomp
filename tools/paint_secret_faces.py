#!/usr/bin/env python3
"""paint_secret_faces.py - paints the secret players' face textures from scratch.

Writes roster/secrets/<id>_face.png (1024x1024) for Happy, KC and Toxie. Nothing here reads
the game's files: every face is drawn with shapes, strokes and noise, so the PNGs are this
repository's own art. The loader (src/nhl3on3_roster.cpp) encodes them into the game's DXT1
face texture at startup; tools/head_preview.py shows one on its 3D head without the game.

The game's player heads share one UV layout (1024x1024, mirrored about x = 512): brows
y~295, eyes y~340 (centres x~385 / 639), nose tip y~430, mouth y~530, chin y~665, back of the
ears x~190 / 834 (y 320-480), the ear fronts as islands near (208, 936) / (816, 936), neck and
chest below. Where the face map shows above the forehead depends on the head's hair mesh;
the hairlines below were measured for the heads each secret uses (roster.json "head"):
Frolov's hair covers down to y~220-270, Lecavalier's leaves the map visible up to y~60,
Phaneuf's up to y~140.

Usage: paint_secret_faces.py [happy] [kc] [toxie] [--out DIR]
(KC's face then needs tools/fit_secret_mask.py run on it, to bake his mask in.)

Needs numpy and OpenCV (pip install numpy opencv-python).
"""
from pathlib import Path

import cv2
import numpy as np

W = 1024
CX = 511.5
YY, XX = np.mgrid[0:W, 0:W].astype(np.float32)


def mx(x):
    return 2 * CX - x


def mirror(pts):
    return [(mx(x), y) for x, y in pts]


def blur(m, s):
    return cv2.GaussianBlur(m, (0, 0), s) if s > 0 else m


class Canvas:
    def __init__(self, seed):
        self.rng = np.random.default_rng(seed)
        self.img = np.zeros((W, W, 3), np.float32)

    # --- noise -------------------------------------------------------------------------
    def noise(self, cell, octaves=4, persistence=0.55, aspect=(1.0, 1.0)):
        """Smooth value noise in 0..1; cell = size of the coarsest feature in texels."""
        total = np.zeros((W, W), np.float32)
        amp = norm = 1.0
        norm = 0.0
        for _ in range(octaves):
            nx = max(2, int(W / (cell * aspect[0])) + 3)
            ny = max(2, int(W / (cell * aspect[1])) + 3)
            g = self.rng.random((ny, nx)).astype(np.float32)
            total += cv2.resize(g, (W, W), interpolation=cv2.INTER_CUBIC) * amp
            norm += amp
            amp *= persistence
            cell /= 2
        return np.clip(total / norm, 0, 1)

    def grain(self, s=0.7):
        return blur(self.rng.random((W, W)).astype(np.float32), s)

    # --- masks -------------------------------------------------------------------------
    @staticmethod
    def poly(pts, soft=0.0):
        m = np.zeros((W, W), np.float32)
        cv2.fillPoly(m, [np.int32(np.round(np.array(pts) * 16))], 1.0, cv2.LINE_AA, 4)
        return blur(m, soft)

    @staticmethod
    def line(pts, thick, soft=0.0):
        m = np.zeros((W, W), np.float32)
        cv2.polylines(m, [np.int32(np.round(np.array(pts) * 16))], False, 1.0,
                      max(1, int(round(thick))), cv2.LINE_AA, 4)
        return blur(m, soft)

    @staticmethod
    def ellipse(c, axes, soft=0.0, angle=0.0):
        m = np.zeros((W, W), np.float32)
        cv2.ellipse(m, (int(c[0] * 16), int(c[1] * 16)), (int(axes[0] * 16), int(axes[1] * 16)),
                    angle, 0, 360, 1.0, -1, cv2.LINE_AA, 4)
        return blur(m, soft)

    @staticmethod
    def radial(c, r):
        d = np.hypot(XX - c[0], YY - c[1]) / r
        return np.clip(1 - d, 0, 1) ** 2

    # --- paint -------------------------------------------------------------------------
    def fill(self, color):
        self.img[:] = color

    def over(self, color, mask, alpha=1.0):
        a = np.clip(mask * alpha, 0, 1)[..., None]
        col = np.asarray(color, np.float32)
        self.img[:] = self.img * (1 - a) + col * a

    def multiply(self, factor, mask, alpha=1.0):
        a = np.clip(mask * alpha, 0, 1)[..., None]
        self.img[:] = self.img * (1 - a + a * np.asarray(factor, np.float32))

    def tint(self, rgb_delta, mask):
        self.img[:] += mask[..., None] * np.asarray(rgb_delta, np.float32)

    def hairs(self, n, place, color, alpha=0.9, width=1.0):
        """Short strokes; place(rng) returns (x, y, angle, length) or None."""
        m = np.zeros((W * 2, W * 2), np.float32)
        for _ in range(n):
            p = place(self.rng)
            if p is None:
                continue
            x, y, ang, ln = p
            x2, y2 = x + np.cos(ang) * ln, y + np.sin(ang) * ln
            cv2.line(m, (int(x * 32), int(y * 32)), (int(x2 * 32), int(y2 * 32)), 1.0,
                     max(1, int(round(width * 2))), cv2.LINE_AA, 4)
        m = cv2.resize(m, (W, W), interpolation=cv2.INTER_AREA)
        self.over(color, np.clip(m * 1.6, 0, 1), alpha)

    def save(self, path):
        out = np.clip(self.img * 255 + 0.5, 0, 255).astype(np.uint8)
        cv2.imwrite(str(path), cv2.cvtColor(out, cv2.COLOR_RGB2BGR), [cv2.IMWRITE_PNG_COMPRESSION, 9])


# --- the shared face layout -------------------------------------------------------------

EYE_L = (386, 340)
BROW_L = [(458, 304), (430, 295), (398, 288), (365, 287), (336, 293), (316, 303)]
LASH_L = [(450, 344), (430, 337), (400, 333), (370, 334), (345, 338), (328, 343)]
LOWER_L = [(450, 346), (420, 351), (385, 352), (352, 349), (330, 344)]
NOSTRIL_L = (487, 442)
MOUTH = [(426, 531), (455, 529), (485, 528), (512, 529), (539, 528), (569, 529), (598, 531)]
UPPER_LIP = [(426, 531), (452, 520), (482, 512), (499, 510), (512, 515), (525, 510), (542, 512),
             (572, 520), (598, 531), (569, 529), (539, 528), (512, 529), (485, 528), (455, 529)]
LOWER_LIP = [(426, 531), (455, 529), (485, 528), (512, 529), (539, 528), (569, 529), (598, 531),
             (575, 543), (545, 551), (512, 554), (479, 551), (449, 543)]
EAR_BACK_L = (192, 400)
EAR_FRONT_L = (208, 936)
FACE_OVAL = dict(c=(512, 445), axes=(250, 235))


def face_shading(cv, depth=1.0):
    """Soft creases and hollows that give the flat map some shape."""
    sh = np.zeros((W, W), np.float32)
    for side in (lambda p: p, mirror):
        sh += 0.5 * cv.line(side([(462, 418), (470, 450), (458, 485), (440, 520), (428, 540)]),
                            6, 6)                                         # nasolabial fold
        sh += 0.55 * cv.line(side([(455, 322), (420, 314), (385, 312), (350, 316), (330, 326)]),
                             5, 5)                                        # upper-lid crease
        sh += 0.45 * cv.line(side([(445, 362), (410, 372), (375, 372), (345, 362)]), 6, 6)
        sh += 0.35 * cv.ellipse(side([(462, 350)])[0], (16, 22), 8)       # inner eye corner
        sh += 0.35 * cv.line(side([(474, 415), (472, 437), (480, 452)]), 4, 3)  # nose wing
    sh += 0.6 * cv.ellipse((512, 455), (36, 7), 4)                         # under the nose
    sh += 0.55 * cv.ellipse((512, 565), (52, 10), 7)                       # under the lower lip
    sh += 0.25 * cv.line([(500, 460), (500, 508)], 4, 4) + 0.25 * cv.line([(524, 460), (524, 508)], 4, 4)
    sh += 0.4 * cv.line([(330, 600), (400, 660), (470, 690), (512, 696), (554, 690), (624, 660),
                         (694, 600)], 18, 16)                              # under the jaw
    cv.multiply((0.72, 0.62, 0.62), np.clip(sh, 0, 1), depth)
    hi = cv.ellipse((512, 395), (14, 50), 10) * 0.5 + cv.ellipse((512, 600), (40, 22), 12) * 0.35
    for side in (lambda p: p, mirror):
        hi += 0.35 * cv.ellipse(side([(350, 405)])[0], (40, 26), 18)      # cheekbone
    cv.tint((0.05, 0.045, 0.04), np.clip(hi, 0, 1) * depth)


def skin(cv, base, blotch=0.06, red=(0.08, -0.02, -0.02)):
    cv.fill(base)
    low = cv.noise(220, 3)
    mid = cv.noise(60, 3)
    cv.img *= (1 + (low - 0.5) * blotch * 2)[..., None]
    cv.tint(red, np.clip(mid - 0.45, 0, 1) * 0.8)
    cv.img *= (1 + (cv.grain(0.8) - 0.5) * 0.10)[..., None]               # pores


def warm_zones(cv, strength=1.0):
    r = np.zeros((W, W), np.float32)
    for side in (lambda p: p, mirror):
        r += 0.7 * cv.ellipse(side([(365, 445)])[0], (55, 45), 25)        # cheeks
        r += 0.8 * cv.ellipse(side([EAR_BACK_L])[0], (40, 95), 20)        # ear backs
        r += 0.8 * cv.ellipse(side([EAR_FRONT_L])[0], (55, 50), 15)       # ear fronts
    r += 0.7 * cv.ellipse((512, 425), (32, 26), 12)                        # nose tip
    r += 0.3 * cv.ellipse((512, 250), (150, 40), 30)                       # forehead
    cv.tint((0.06, -0.015, -0.01), np.clip(r, 0, 1) * strength)


def ears(cv, canal=(0.18, 0.07, 0.06)):
    for side in (lambda p: p, mirror):
        c = side([EAR_FRONT_L])[0]
        cv.multiply((0.75, 0.62, 0.6), cv.ellipse(c, (30, 26), 6) - cv.ellipse(c, (18, 15), 5), 0.6)
        cv.over(canal, cv.ellipse((c[0] + (8 if c[0] < CX else -8), c[1] + 4), (9, 8), 2.5), 0.9)
        cv.multiply((0.8, 0.68, 0.66), cv.line(side([(165, 320), (158, 400), (170, 480)]), 8, 6), 0.6)


def eyes(cv, lash=(0.08, 0.05, 0.04), lid=(0.66, 0.46, 0.42), lid_alpha=0.35, sock=1.0):
    for side in (lambda p: p, mirror):
        cv.multiply((0.78, 0.66, 0.66), cv.ellipse(side([EYE_L])[0], (72, 34), 16), 0.45 * sock)
        cv.over(lid, cv.poly(side(LASH_L + LOWER_L[::-1]), 2), lid_alpha)
        cv.over(lash, cv.line(side(LASH_L), 4, 1.0), 0.95)
        cv.over(lash, cv.line(side(LOWER_L), 2, 1.0), 0.45)
        cv.over((0.85, 0.55, 0.52), cv.ellipse(side([(452, 345)])[0], (5, 4), 1.5), 0.6)  # caruncle


def brows(cv, color, density=260, thick=1.0, alpha=0.9, sparse=0.0):
    pts = np.array(BROW_L, np.float32)
    seg = np.hypot(*np.diff(pts, axis=0).T)
    cum = np.concatenate([[0], np.cumsum(seg)]) / seg.sum()

    def at(t):
        x = np.interp(t, cum, pts[:, 0])
        y = np.interp(t, cum, pts[:, 1])
        return x, y

    for flip in (False, True):
        def place(rng, flip=flip):
            t = rng.random()
            if sparse and rng.random() < sparse * (0.5 + np.sin(t * 9) ** 2):
                return None
            x, y = at(t)
            half = (9 - 5 * t) * thick
            y += rng.normal(0, half * 0.45)
            ang = np.radians(-150 + 40 * t + rng.normal(0, 10))   # inner hairs up, outer along
            if t < 0.15:
                ang = np.radians(-105 + rng.normal(0, 12))
            ln = rng.uniform(7, 13)
            if flip:
                x, ang = mx(x), np.pi - ang
            return x, y, ang, ln
        cv.hairs(density, place, color, alpha, 1.0)


def nose(cv, dark=(0.22, 0.1, 0.09)):
    for side in (lambda p: p, mirror):
        c = side([NOSTRIL_L])[0]
        cv.over(dark, cv.ellipse(c, (11, 6), 2.5, angle=(-12 if c[0] < CX else 12)), 0.85)


def lips(cv, upper, lower, line=(0.3, 0.12, 0.11)):
    cv.over(upper, cv.poly(UPPER_LIP, 1.5), 0.8)
    cv.over(lower, cv.poly(LOWER_LIP, 1.5), 0.75)
    cv.tint((0.05, 0.04, 0.04), cv.ellipse((512, 541), (30, 5), 4))
    cv.over(line, cv.line(MOUTH, 3, 1.0), 0.85)


def stubble(cv, color, density=0.22, alpha=0.55, region=None, shadow=0.25):
    if region is None:
        region = np.zeros((W, W), np.float32)
        region += cv.poly([(300, 470), (340, 560), (400, 630), (470, 668), (512, 674), (554, 668),
                           (624, 630), (684, 560), (724, 470), (690, 520), (620, 575), (560, 600),
                           (512, 604), (464, 600), (404, 575), (334, 520)], 10)
        region += cv.poly([(440, 500), (470, 470), (512, 466), (554, 470), (584, 500), (560, 512),
                           (512, 508), (464, 512)], 6) * 0.9
        region += cv.poly([(450, 560), (512, 570), (574, 560), (585, 640), (512, 665), (439, 640)], 8)
        region += cv.poly([(330, 640), (420, 700), (512, 720), (604, 700), (694, 640), (690, 690),
                           (600, 750), (512, 770), (424, 750), (334, 690)], 18) * 0.6
        region = np.clip(region, 0, 1)
        region *= 1 - cv.poly(UPPER_LIP, 3) - cv.poly(LOWER_LIP, 3)
        region = np.clip(region, 0, 1)
    cv.multiply((0.86, 0.84, 0.86), region, shadow)
    dots = (cv.rng.random((W, W)) < density).astype(np.float32)
    dots = blur(dots, 0.55) * 1.8
    cv.over(color, np.clip(dots, 0, 1) * region, alpha)


def hair_region(cv, top, sides, color, streak=0.45, tips=0.0):
    """top: hairline y at the centre and how far it sweeps up at the temples; sides: x of the
    side hair and the y it reaches behind the ears."""
    y_c, rise, temple_x = top
    x_side, y_bottom = sides
    t = np.clip((np.abs(XX - CX) - 60) / max(1, temple_x - 60), 0, 1)
    hairline = y_c - rise * np.sin(t * np.pi / 2) ** 2
    hairline += (cv.noise(18, 2) - 0.5) * 18
    m = (YY < hairline).astype(np.float32)
    side = ((np.abs(XX - CX) > (CX - x_side)) & (YY < y_bottom + (cv.noise(30, 2) - 0.5) * 40))
    m = np.clip(m + side.astype(np.float32), 0, 1)
    m = blur(m, 2.5)
    streaks = cv.noise(28, 3, aspect=(0.25, 4.0))
    base = np.asarray(color, np.float32)
    hair = base[None, None] * (1 - streak / 2 + streak * streaks)[..., None]
    a = m[..., None]
    cv.img[:] = cv.img * (1 - a) + hair * a
    return m


def fringe(cv, y_at, x_range, color, n=900, length=(14, 34), alpha=0.95, curl=0.25):
    """Strands hanging down over the hairline: y_at(x) is where the hair starts."""
    def place(rng):
        x = rng.uniform(*x_range)
        y = y_at(x) - rng.uniform(4, 22)
        ang = np.pi / 2 + rng.normal(0, curl) + (x - CX) / 900
        return x, y, ang, rng.uniform(*length)
    cv.hairs(n, place, color, alpha, 1.2)


def tufts(cv, y0, x_range, color, n=40):
    """Matted clumps hanging from the hairline: each clump's strands share a direction."""
    for _ in range(n):
        cx = cv.rng.uniform(*x_range)
        ang = np.pi / 2 + cv.rng.normal(0, 0.45) + (cx - CX) / 800
        ln = cv.rng.uniform(12, 60)
        width = cv.rng.uniform(6, 16)
        def place(rng, cx=cx, ang=ang, ln=ln, width=width):
            x = cx + rng.normal(0, width / 2)
            y = y0 - rng.uniform(0, 10) + rng.normal(0, 4)
            return x, y, ang + rng.normal(0, 0.08), ln * rng.uniform(0.6, 1.0)
        cv.hairs(int(width * 3), place, color, 0.95, 1.2)


# --- the characters ------------------------------------------------------------------------

def happy():
    cv = Canvas(18)
    skin(cv, (0.86, 0.68, 0.58), blotch=0.07)
    warm_zones(cv, 1.1)
    face_shading(cv, 1.0)
    ears(cv)
    stubble(cv, (0.2, 0.15, 0.12), density=0.2, alpha=0.5, shadow=0.3)
    eyes(cv, lid=(0.7, 0.5, 0.46))
    brows(cv, (0.2, 0.13, 0.09), density=320, thick=1.15)
    nose(cv)
    lips(cv, (0.66, 0.38, 0.37), (0.74, 0.45, 0.43))
    hair_region(cv, (250, 45, 250), (255, 572), (0.2, 0.13, 0.08), streak=0.6)
    fringe(cv, lambda x: 250 - 45 * min(1, max(0, (abs(x - CX) - 60) / 190)) ** 2, (230, 794),
           (0.16, 0.1, 0.06), n=1400, length=(18, 44))
    fringe(cv, lambda x: 250 - 45 * min(1, max(0, (abs(x - CX) - 60) / 190)) ** 2, (230, 794),
           (0.32, 0.22, 0.13), n=500, length=(14, 36), alpha=0.7)
    cv.tint((0.06, 0.06, 0.06), cv.ellipse((512, 546), (26, 4), 3))        # lower-lip shine
    return cv


def sym(left):
    """A closed outline from its left half (top centre first, bottom centre last)."""
    return left + mirror(left[-2:0:-1])


def cracks(cv, n, box, dark=(0.35, 0.4, 0.25), weight=None, steps=(6, 16), width=1.5):
    """Branching cracks like dried skin; each starts at a random point in box (x0, y0, x1, y1)."""
    m = np.zeros((W * 2, W * 2), np.float32)
    rng = cv.rng
    for _ in range(n):
        for _ in range(20):
            x, y = rng.uniform(box[0], box[2]), rng.uniform(box[1], box[3])
            if weight is None or rng.random() < weight[int(y), int(x)]:
                break
        stack = [(x, y, rng.uniform(0, 2 * np.pi), int(rng.integers(*steps)))]
        while stack:
            x, y, ang, k = stack.pop()
            pts = [(x, y)]
            for _ in range(k):
                ang += rng.normal(0, 0.45)
                x, y = x + np.cos(ang) * 7, y + np.sin(ang) * 7
                pts.append((x, y))
                if rng.random() < 0.12 and len(stack) < 6:
                    stack.append((x, y, ang + rng.choice([-1, 1]) * rng.uniform(0.6, 1.3),
                                  int(k * 0.6)))
            cv2.polylines(m, [np.int32(np.array(pts) * 32)], False, 1.0,
                          max(1, int(round(width * 2))), cv2.LINE_AA, 4)
    m = np.clip(cv2.resize(m, (W, W), interpolation=cv2.INTER_AREA) * 1.6, 0, 1)
    lit = np.roll(np.roll(m, 1, 0), 1, 1) * (1 - m)            # raised edge below-right
    cv.tint((0.06, 0.07, 0.03), lit * 0.8)
    cv.multiply(dark, m, 0.9)


# KC wears a 3D mask (roster.json "mask_model"), not a painted one: his face is painted bare
# and tools/fit_secret_mask.py bakes the mask into it afterwards. False paints the old mask
# (with its shape for the mask shell, roster.json "mask_shape").
KC_MASK_MODEL = True


def kc():
    cv = Canvas(2)
    skin(cv, (0.8, 0.62, 0.52), blotch=0.06)
    warm_zones(cv, 0.9)
    face_shading(cv, 0.8)
    ears(cv)
    stubble(cv, (0.12, 0.1, 0.09), density=0.18, alpha=0.4, shadow=0.25)
    # In game the head is drawn over its hair, so this painted scalp shows through as part of
    # the hair, and the skin shader adds a warm dark brown (~50,43,38) to it whatever it is
    # painted: a touch of blue-green here evens that out to a neutral charcoal.
    hair_region(cv, (190, 0, 300), (300, 592), (0.0, 0.008, 0.016), streak=0.7)

    def swept(rng):                                        # strands combed back from the mask
        x = rng.uniform(250, 774)
        y = rng.uniform(20, 185)
        return x, y, -np.pi / 2 + (x - CX) / 700 + rng.normal(0, 0.12), rng.uniform(20, 60)
    cv.hairs(1600, swept, (0.0, 0.0, 0.005), 0.8, 1.0)
    cv.hairs(500, swept, (0.035, 0.035, 0.045), 0.45, 1.0)    # faint sheen
    if KC_MASK_MODEL:
        # The mask is a 3D model (tools/fit_secret_mask.py), which bakes its own look into the
        # face here under it: the face is left bare, with a shadowed brow and eyes for the holes.
        eyes(cv, sock=1.4)
        brows(cv, (0.04, 0.035, 0.035), thick=1.2)
        nose(cv)
        lips(cv, (0.62, 0.42, 0.38), (0.66, 0.46, 0.42))
        return cv

    # The painted mask (before the 3D one), after the 1990 film's: wide across the brow, the cheeks sloping in hard below
    # the cheekbones to a narrow, squared-off muzzle that juts out over the mouth. Angry eye
    # cuts under a heavy brow, a nose ridge running down into the muzzle, three tall slots in
    # its front. (The top corners stop short of the temples: the long hair falls over them.)
    outline = sym([(512, 138), (388, 146), (306, 166), (294, 262), (292, 380), (318, 468),
                   (380, 548), (428, 618), (440, 690), (512, 698)])
    mask = cv.poly(outline, 1.2)
    # Just outside the edge the head rises to the shell, which stands off the face: a shadow
    # band there reads as the gap under the mask rather than stretched skin.
    cv.multiply((0.25, 0.22, 0.21), cv.line(outline + [outline[0]], 30, 14) * (1 - mask), 0.9)
    grey = np.array((0.93, 0.93, 0.9), np.float32)       # white, as on the 1990 film's mask
    shade = 1 - 0.14 * np.clip(np.hypot((XX - 512) / 240, (YY - 420) / 260) - 0.5, 0, 1)
    wear = cv.noise(80, 4)
    body = grey[None, None] * (shade * (0.95 + 0.08 * wear))[..., None]
    a = mask[..., None]
    cv.img[:] = cv.img * (1 - a) + body * a

    facets = np.zeros((W, W), np.float32)
    for side in (lambda p: p, mirror):
        # cheek planes turn away from the light: the outer side of each cheek crease is darker
        cheek = cv.poly(side([(470, 456), (300, 420), (292, 520), (330, 592), (400, 650),
                              (462, 640)]), 3)
        facets += 0.12 * cheek
        cv.multiply((0.62, 0.62, 0.62), cv.line(side([(472, 456), (440, 540), (420, 610),
                                                       (404, 648)]), 4, 2.5) * mask, 0.5)
        cv.tint((0.05, 0.05, 0.05), cv.line(side([(478, 460), (446, 540), (426, 612)]), 3, 2) * mask)
        # brow ridge over each eye: lit above, shadowed under
        cv.tint((0.06, 0.06, 0.06), cv.line(side([(500, 334), (420, 300), (330, 282)]), 10, 5) * mask)
    cv.multiply((0.8, 0.8, 0.8), facets * mask, 1.0)
    # nose piece: a ridge from the brow down to a blunt tip
    nose_piece = cv.poly([(500, 300), (524, 300), (556, 448), (536, 460), (488, 460), (468, 448)], 2)
    cv.tint((0.05, 0.05, 0.05), nose_piece * cv.ellipse((506, 380), (18, 80), 12))
    cv.multiply((0.7, 0.7, 0.7), cv.line([(524, 302), (554, 446)], 5, 3) * mask, 0.6)
    cv.multiply((0.72, 0.72, 0.72), cv.line([(500, 302), (470, 446)], 4, 3) * mask, 0.4)
    cv.multiply((0.45, 0.45, 0.45), cv.line([(470, 452), (490, 464), (534, 464), (554, 452)], 6, 3)
                * mask, 0.7)
    cv.tint((0.06, 0.06, 0.06), cv.line([(512, 150), (512, 300)], 3, 2) * mask)

    # Eye cut-outs: points toward the nose, the top edge climbing to the temple.
    holes = np.zeros((W, W), np.float32)
    for side in (lambda p: p, mirror):
        hole_pts = side([(472, 356), (436, 340), (336, 300), (330, 330), (342, 350), (420, 362)])
        hole = cv.poly(hole_pts, 0.8)
        holes = np.maximum(holes, cv.poly(hole_pts, 0))
        cv.multiply((0.4, 0.4, 0.4), cv.line(side([(476, 350), (436, 334), (334, 292)]), 7, 3) * mask,
                    0.6)                                           # the cut's top bevel
        # Inside the cut: the dark gap between mask and face, so the head's own eyeballs (copied
        # at startup from the donor head) show through the eyelids instead of painted white.
        cv.over((0.07, 0.055, 0.05), hole, 1.0)
        cv.over((0.02, 0.02, 0.02), cv.line(hole_pts + [hole_pts[0]], 4, 0.8), 0.95)

    SHAPES["kc"] = cv.poly(outline, 0) * (1 - holes)
    # Its sculpt (MaskShell's green channel, 1 = 2.4 cm out on top of the 1 cm shell): a
    # brow ridge over each eye cut, a nose ridge, and the muzzle standing well out.
    relief = np.zeros((W, W), np.float32)
    for side in (lambda p: p, mirror):
        relief = np.maximum(relief, 0.32 * cv.line(side([(486, 330), (420, 304), (330, 282)]), 34, 30))
    nose_ridge = cv.poly([(492, 290), (532, 290), (548, 470), (476, 470)], 0) * np.clip((YY - 280) / 190, 0, 1)
    relief = np.maximum(relief, 0.55 * nose_ridge)
    muzzle = cv.poly([(452, 452), (572, 452), (590, 560), (574, 664), (450, 664), (434, 560)], 0)
    relief = np.maximum(relief, 1.0 * muzzle)
    relief = blur(relief, 14)
    RELIEF["kc"] = relief * SHAPES["kc"]

    # Three mouth slots: wide bars like the film mask's, so they still read at game distance.
    for x in (470, 512, 554):
        hw = 11
        slot = (cv.poly([(x - hw, 484), (x + hw, 484), (x + hw, 604), (x - hw, 604)], 0.8)
                + cv.ellipse((x, 484), (hw, hw), 0.8) + cv.ellipse((x, 604), (hw, hw), 0.8))
        cv.tint((0.06, 0.06, 0.06), cv.line([(x - hw - 1, 614), (x + hw + 1, 614)], 3, 2) * mask)
        cv.over((0.05, 0.05, 0.05), np.clip(slot, 0, 1), 1.0)

    # Scuffs, scratches and grime in the recesses.
    cv.multiply((0.82, 0.8, 0.78), np.clip(cv.noise(40, 3) - 0.62, 0, 1) * 3 * mask, 0.6)
    for _ in range(30):
        x, y = cv.rng.uniform(300, 724), cv.rng.uniform(160, 660)
        ang, ln = cv.rng.uniform(0, np.pi), cv.rng.uniform(8, 40)
        pts = [(x, y), (x + np.cos(ang) * ln, y + np.sin(ang) * ln)]
        cv.over((0.6, 0.6, 0.58) if cv.rng.random() < 0.6 else (0.95, 0.95, 0.93),
                cv.line(pts, 1.2, 0.5) * mask, 0.7)
    cv.multiply((0.55, 0.55, 0.55), cv.line(outline + [outline[0]], 4, 1.5) * mask, 0.7)  # rim

    # Brown straps: one up over the top of the head, and a short tab at each temple that runs
    # under the hair (painted round the back of the head, it read as a headband in game).
    leather = (0.42, 0.27, 0.15)
    # The top one stops short of the map's top edge: the crown of the head maps there, and a
    # strap painted to the edge stretches into a patch over the top of the hair.
    straps = [[(512, 150), (512, 110), (512, 80)],
              [(300, 240), (262, 238), (225, 236)],
              [(724, 240), (762, 238), (799, 236)]]
    for pts in straps:
        band = cv.line(pts, 30, 0.8)
        cv.over(leather, band, 1.0)
        cv.multiply((0.6, 0.55, 0.5), cv.line(pts, 30, 0.8) - cv.line(pts, 22, 0.8), 0.8)
        cv.tint((0.05, 0.03, 0.01), (cv.noise(12, 2) - 0.5) * band)
    for (x, y) in [(512, 162), (310, 240), (714, 240)]:
        cv.over((0.25, 0.22, 0.2), cv.ellipse((x, y), (8, 8), 1.0), 1.0)
        cv.over((0.7, 0.68, 0.64), cv.ellipse((x - 1.5, y - 1.5), (4, 4), 1.0), 1.0)
    return cv


def toxie():
    cv = Canvas(84)
    # Bright, sickly green with olive hollows and yellow highlights; bald, so the scalp counts.
    skin(cv, (0.36, 0.52, 0.19), blotch=0.2, red=(0.02, -0.03, 0.0))
    cv.tint((-0.16, -0.17, -0.07), np.clip(cv.noise(70, 4) - 0.5, 0, 1) * 2.4)
    cv.tint((0.18, 0.14, -0.01), np.clip(cv.noise(45, 3) - 0.6, 0, 1) * 2.4)
    high = cv.ellipse((512, 250), (190, 70), 40) + cv.ellipse((512, 410), (26, 50), 14)
    for side in (lambda p: p, mirror):
        high += cv.ellipse(side([(350, 410)])[0], (50, 30), 20)
    cv.tint((0.14, 0.12, 0.02), np.clip(high, 0, 1) * 0.8)
    # Pebbly lumps: many small ones everywhere, larger ones on the brow, cheeks and scalp.
    for count, r_range, k in ((700, (3, 8), 0.45), (220, (8, 18), 0.8), (60, (18, 40), 1.0)):
        for _ in range(count):
            x, y = cv.rng.uniform(60, 964), cv.rng.uniform(10, 880)
            r = cv.rng.uniform(*r_range)
            cv.tint((0.09, 0.1, 0.04), cv.ellipse((x, y - r * 0.3), (r * 0.7, r * 0.5), r * 0.3) * k)
            cv.multiply((0.62, 0.6, 0.55), cv.ellipse((x, y + r * 0.5), (r * 0.85, r * 0.35),
                                                       r * 0.3), 0.8 * k)
    # Heavy brow: an overhanging ridge, lit on top, black shadow under it. No eyebrows.
    face_shading(cv, 1.4)
    for side in (lambda p: p, mirror):
        cv.tint((0.1, 0.11, 0.05), cv.line(side([(470, 292), (420, 280), (360, 280), (318, 296)]),
                                           22, 10))
        cv.multiply((0.35, 0.38, 0.25), cv.line(side([(468, 318), (420, 310), (360, 310),
                                                      (322, 322)]), 16, 8), 0.9)
    ears(cv, canal=(0.08, 0.1, 0.03))
    # Eyes: the right one (on screen left) sunk in a black, red-rimmed socket; the other
    # heavy-lidded and shadowed.
    eyes(cv, lash=(0.05, 0.06, 0.02), lid=(0.3, 0.38, 0.15), lid_alpha=0.6, sock=1.8)
    cv.over((0.04, 0.05, 0.02), cv.ellipse(EYE_L, (62, 36), 10), 0.95)
    cv.over((0.5, 0.12, 0.04), cv.ellipse(EYE_L, (40, 22), 6) - cv.ellipse(EYE_L, (30, 15), 5), 0.8)
    cv.multiply((0.4, 0.42, 0.3), cv.ellipse((mx(EYE_L[0]), EYE_L[1]), (64, 34), 14), 0.8)
    # Broad, flattened nose with big nostrils.
    cv.multiply((0.6, 0.62, 0.5), cv.ellipse((512, 432), (52, 28), 14), 0.5)
    for side in (lambda p: p, mirror):
        c = side([NOSTRIL_L])[0]
        cv.over((0.05, 0.06, 0.02), cv.ellipse(c, (15, 8), 2.5, angle=(-15 if c[0] < CX else 15)), 0.95)
    # A snarl: the lips pulled back off yellow, gapped teeth.
    cv.over((0.08, 0.07, 0.03), cv.poly([(430, 530), (466, 510), (512, 505), (558, 510), (594, 530),
                                         (560, 552), (512, 558), (464, 552)], 2), 1.0)
    for row, (y0, y1) in enumerate(((510, 530), (531, 552))):
        x = 444.0
        while x < 580:
            w = cv.rng.uniform(11, 15)
            if cv.rng.random() > 0.12:                              # a few missing
                tone = cv.rng.uniform(0.75, 1.0)
                col = (0.82 * tone, 0.7 * tone, 0.36 * tone)
                top = y0 + (6 if row == 0 and abs(x - 512) > 44 else 0)
                bottom = y1 - (6 if row == 1 and abs(x - 512) > 44 else 0)
                cv.over(col, cv.poly([(x + 1, top), (x + w - 1, top), (x + w - 2, bottom),
                                      (x + 2, bottom)], 0.7), 1.0)
                cv.tint((-0.2, -0.2, -0.12), cv.line([(x + 2, bottom - 2), (x + w - 2, bottom - 2)],
                                                     2, 1) * 0.6)
            x += w
    cv.multiply((0.55, 0.5, 0.4), cv.line([(428, 531), (466, 503), (512, 498), (558, 503), (596, 531),
                                           (562, 560), (512, 566), (462, 560), (428, 531)], 9, 3), 0.9)
    # Cracked skin all over, densest on the brow and scalp.
    weight = np.clip(1.1 - YY / 600, 0.1, 1)
    cracks(cv, 26, (180, 30, 844, 700), dark=(0.55, 0.6, 0.45), weight=weight, steps=(5, 12),
           width=1.1)
    cracks(cv, 16, (300, 60, 724, 300), dark=(0.45, 0.5, 0.35), steps=(8, 18), width=1.2)
    cracks(cv, 5, (470, 330, 554, 420), dark=(0.5, 0.55, 0.4), steps=(4, 8), width=1.0)
    # A cluster of round growths high on the forehead (on screen right), on raw skin.
    cx, cy = mx(420), 190
    cv.tint((0.12, -0.1, -0.02), cv.ellipse((cx, cy), (70, 52), 18))
    for _ in range(16):
        x, y = cx + cv.rng.normal(0, 26), cy + cv.rng.normal(0, 18)
        r = cv.rng.uniform(9, 15)
        cv.multiply((0.35, 0.3, 0.3), cv.ellipse((x + 2, y + 3), (r + 3, r + 3), 2), 0.9)
        cv.over((0.62, 0.55, 0.52), cv.ellipse((x, y), (r, r), 1.5), 1.0)
        cv.over((0.85, 0.8, 0.76), cv.ellipse((x - r * 0.3, y - r * 0.35), (r * 0.35, r * 0.3), 2), 0.8)
    # A smaller cluster on the collarbone (on screen left).
    for _ in range(7):
        x, y = 360 + cv.rng.normal(0, 16), 800 + cv.rng.normal(0, 12)
        r = cv.rng.uniform(7, 11)
        cv.over((0.58, 0.55, 0.5), cv.ellipse((x, y), (r, r), 1.5), 1.0)
        cv.over((0.82, 0.8, 0.74), cv.ellipse((x - r * 0.3, y - r * 0.35), (r * 0.35, r * 0.3), 2), 0.8)
    return cv


PAINTERS = {"happy": happy, "kc": kc, "toxie": toxie}

# Mask shapes: where a painted mask covers the face, for the loader to flatten the head mesh
# into a hard shell there (roster.json "mask_shape"). White = the shell, black = not (eye
# holes included). Set by the painters that have one.
SHAPES = {}
RELIEF = {}


def save_shape(shape, path, relief=None, size=256):
    """Red: where the mask covers the face; green: its sculpt (see MaskShell)."""
    def fit(m):
        m = cv2.resize(np.clip(m, 0, 1), (size, size), interpolation=cv2.INTER_AREA)
        return np.round(m * 255).astype(np.uint8)
    red = fit(shape)
    green = fit(relief) if relief is not None else np.zeros_like(red)
    cv2.imwrite(str(path), cv2.merge([np.zeros_like(red), green, red]), [cv2.IMWRITE_PNG_COMPRESSION, 9])


def main():
    import argparse
    ap = argparse.ArgumentParser(description="Paints the secret players' face textures.")
    ap.add_argument("names", nargs="*", help=f"any of {', '.join(PAINTERS)} (default: all)")
    ap.add_argument("--out", default=str(Path(__file__).resolve().parent.parent / "roster" / "secrets"))
    a = ap.parse_args()
    unknown = [n for n in a.names if n not in PAINTERS]
    if unknown:
        ap.error(f"unknown secret player {', '.join(unknown)}")
    out = Path(a.out)
    out.mkdir(parents=True, exist_ok=True)
    for name in a.names or PAINTERS:
        PAINTERS[name]().save(out / f"{name}_face.png")
        print("painted", out / f"{name}_face.png")
        if name in SHAPES:
            save_shape(SHAPES[name], out / f"{name}_mask.png", RELIEF.get(name))
            print("mask shape", out / f"{name}_mask.png")


if __name__ == "__main__":
    main()
