#!/usr/bin/env python3
"""paint_secret_portraits.py - paints the secret players' lineup portraits from scratch.

Writes roster/secrets/<id>_portrait.png (934x506, transparent background) for Happy, KC
and Toxie: a front-facing head and shoulders in a team jersey, framed like the other
portraits in roster/headshots/. Everything is drawn with shapes, strokes and noise (the
helpers in paint_secret_faces.py); photos of the characters were only looked at as
reference, and no team logos are drawn, so the PNGs are this repository's own art.

Usage: paint_secret_portraits.py [happy] [kc] [toxie] [--out DIR]

Needs numpy and OpenCV (pip install numpy opencv-python).
"""
from pathlib import Path

import cv2
import numpy as np

import paint_secret_faces as f
from paint_secret_faces import Canvas, blur

W = f.W
XX, YY = f.XX, f.YY
CROP = 555                     # canvas rows kept: 1024 x 555 has the portrait's 934:506 shape
OUT_SIZE = (934, 506)

# The shared layout (canvas pixels): a head centred on x = 512, shoulders filling the bottom.
CX = 512
SKULL = dict(c=(512, 168), axes=(112, 130))
JAW = [(402, 176), (406, 236), (424, 288), (458, 324), (512, 340), (566, 324), (600, 288),
       (618, 236), (622, 176)]
EARS = [((398, 210), (17, 32)), ((626, 210), (17, 32))]
NECK = [(470, 290), (554, 290), (560, 330), (572, 392), (452, 392), (464, 330)]
SHOULDERS = [(446, 352), (372, 372), (282, 402), (222, 452), (196, 555), (828, 555), (802, 452),
             (742, 402), (652, 372), (578, 352)]
EYES = [(468, 206), (556, 206)]


def sym(pts):
    """Left-side points and their mirror images (the right side), as two lists."""
    return pts, [(2 * CX - x, y) for x, y in pts]


class Portrait(Canvas):
    def __init__(self, seed, background=(0.35, 0.42, 0.52)):
        super().__init__(seed)
        self.fill(background)
        self.alpha = np.zeros((W, W), np.float32)

    def solid(self, mask):
        self.alpha = np.maximum(self.alpha, np.clip(mask, 0, 1))

    def save(self, path):
        rgb = np.clip(self.img[:CROP] * 255 + 0.5, 0, 255).astype(np.uint8)
        a = np.clip(self.alpha[:CROP] * 255 + 0.5, 0, 255).astype(np.uint8)
        out = np.dstack([cv2.cvtColor(rgb, cv2.COLOR_RGB2BGR), a])
        out = cv2.resize(out, OUT_SIZE, interpolation=cv2.INTER_AREA)
        cv2.imwrite(str(path), out, [cv2.IMWRITE_PNG_COMPRESSION, 9])


# --- body -------------------------------------------------------------------------------

def jersey(cv, body, yoke=None, trim=(0.95, 0.95, 0.95), stripe=None, lace=True):
    """Shoulders in a hockey jersey: body colour, a shoulder yoke, a V collar with trim."""
    shoulders = cv.poly(SHOULDERS, 1.0)
    cv.over(body, shoulders)
    cv.solid(shoulders)
    if yoke is not None:
        top = cv.poly([(446, 352), (372, 372), (282, 402), (236, 436), (300, 440), (380, 410),
                       (512, 400), (644, 410), (724, 440), (788, 436), (742, 402), (652, 372),
                       (578, 352)], 1.0)
        cv.over(yoke, top * shoulders)
    if stripe is not None:
        for y0, col in stripe:
            band = cv.poly([(196, y0), (828, y0), (828, y0 + 16), (196, y0 + 16)], 0.8)
            sleeves = blur((np.abs(XX - CX) > 215).astype(np.float32), 2)
            cv.over(col, band * shoulders * sleeves)
    # fabric folds and shading: darker toward the arms, light across the chest
    cv.multiply((0.72, 0.72, 0.72), np.clip(np.abs(XX - CX) / 330 - 0.35, 0, 1) * shoulders, 1.0)
    cv.multiply((0.85, 0.85, 0.85), blur(cv.line([(300, 470), (330, 555)], 10), 8) * shoulders, 1.0)
    cv.multiply((0.85, 0.85, 0.85), blur(cv.line([(724, 470), (694, 555)], 10), 8) * shoulders, 1.0)
    cv.tint((0.05, 0.05, 0.05), cv.radial((470, 470), 220) * shoulders)
    # V collar: an opening showing the neck, a trim band around it
    opening = cv.poly([(446, 352), (512, 432), (578, 352)], 0.8)
    band = cv.line([(440, 348), (512, 438), (584, 348)], 22, 0.8)
    cv.over(trim, band)
    cv.solid(band)
    if lace:
        for y in (372, 392, 412):
            half = (432 - y) * 0.55
            cv.over((0.92, 0.9, 0.85), cv.line([(512 - half, y), (512 + half, y + 6)], 3, 0.6), 0.9)
    return opening


def neck(cv, skin, opening):
    m = cv.poly(NECK, 1.0)
    cv.over(skin, m)
    cv.solid(m)
    cv.multiply((0.55, 0.52, 0.52), blur(cv.ellipse((CX, 318), (60, 26)), 10) * m, 1.0)
    cv.multiply((0.7, 0.7, 0.7), np.clip(np.abs(XX - CX) / 58, 0, 1) ** 2 * m, 1.0)
    cv.multiply((0.8, 0.78, 0.78), cv.line([(500, 350), (512, 372), (524, 350)], 4, 3) * m, 0.6)
    cv.over(skin, opening * 0.0)  # (the opening is painted by the caller if it differs)


# --- head -------------------------------------------------------------------------------

def head_mask(cv):
    return np.clip(cv.ellipse(SKULL["c"], SKULL["axes"], 1.0) + cv.poly(JAW, 1.0), 0, 1)


def head(cv, skin, shadow=(0.62, 0.55, 0.55)):
    m = head_mask(cv)
    for c, axes in EARS:
        ear = cv.ellipse(c, axes, 1.0)
        cv.over(skin, ear)
        cv.multiply((0.7, 0.62, 0.6), cv.ellipse((c[0] + (4 if c[0] < CX else -4), c[1]), (8, 18), 2) * ear, 1.0)
        cv.solid(ear)
    cv.over(skin, m)
    cv.solid(m)
    # rounded form: dark toward the outline, light from the upper left
    inner = blur(m, 22)
    cv.multiply(shadow, np.clip(1 - inner * 1.25, 0, 1) * m, 1.0)
    cv.tint((0.07, 0.06, 0.05), cv.radial((476, 150), 170) * m)
    # cheekbones, eye sockets, under the chin
    for side in (1, -1):
        cv.multiply((0.85, 0.82, 0.82), cv.ellipse((CX - side * 44, 212), (34, 20), 8) * m, 1.0)
        cv.multiply((0.88, 0.86, 0.86), cv.ellipse((CX - side * 72, 262), (24, 36), 14) * m, 1.0)
    return m


def eye(cv, c, iris=(0.33, 0.22, 0.13), white=(0.92, 0.9, 0.86), lid=0.0, angry=0.0, size=1.0):
    x, y = c
    side = -1 if x < CX else 1
    w, h = 21 * size, 9 * size
    ball = cv.ellipse((x, y), (w, h), 0.8)
    cv.over(white, ball)
    cv.over(iris, cv.ellipse((x - side * 1, y), (8 * size, 8 * size), 0.6) * ball)
    cv.over((0.03, 0.03, 0.03), cv.ellipse((x - side * 1, y), (3.4 * size, 3.4 * size), 0.5) * ball)
    cv.over((1, 1, 1), cv.ellipse((x - side * 1 - 3, y - 3), (2, 2), 0.4) * ball, 0.9)
    # upper lid: covers the top of the eye (more when sleepy), lash line
    cover = cv.poly([(x - w - 2, y - h - 6), (x + w + 2, y - h - 6), (x + w + 2, y - h + 2 + lid * h * 1.4 + angry * side * 4),
                     (x - w - 2, y - h + 2 + lid * h * 1.4 - angry * side * 4)], 0.8) * ball
    return ball, cover


def lids(cv, c, skin, ball, cover, size=1.0):
    x, y = c
    cv.over(skin, cover)
    cv.over((0.08, 0.05, 0.04), cv.line([(x - 21 * size, y + 1), (x - 10 * size, y - 8 * size), (x + 10 * size, y - 8 * size),
                                         (x + 21 * size, y + 1)], 3, 0.7), 0.85)
    cv.multiply((0.8, 0.72, 0.7), cv.line([(x - 18 * size, y + 10 * size), (x + 18 * size, y + 10 * size)], 3, 2), 0.6)


def brow(cv, pts, color, thick=9):
    cv.over(color, cv.line(pts, thick, 1.2), 0.95)


def nose(cv, skin_dark=(0.6, 0.48, 0.44), tip_y=258, width=22):
    cv.multiply(skin_dark, blur(cv.line([(500, 200), (496, 240), (490, tip_y - 6)], 6), 3), 0.5)
    for side in (1, -1):
        cv.multiply(skin_dark, cv.ellipse((CX + side * width * 0.6, tip_y + 2), (7, 4), 1.5), 0.9)
    cv.multiply((0.82, 0.78, 0.76), blur(cv.ellipse((CX, tip_y + 6), (width, 6)), 4), 0.8)
    cv.tint((0.06, 0.05, 0.05), cv.ellipse((CX - 4, tip_y - 6), (8, 7), 4))


def mouth(cv, lip=(0.62, 0.36, 0.33), smirk=0.0, y=294, half=30):
    pts = [(CX - half, y + smirk * 2), (CX - half / 2, y + 2), (CX, y + 3), (CX + half / 2, y + 1),
           (CX + half, y - smirk * 6)]
    cv.over(lip, blur(cv.ellipse((CX, y + 8), (half * 0.7, 6)), 2), 0.6)
    cv.over((0.25, 0.1, 0.09), cv.line(pts, 4, 0.8), 0.95)
    cv.multiply((0.85, 0.8, 0.78), cv.ellipse((CX, y + 22), (22, 6), 4), 0.7)


def stubble(cv, m, color, density=0.35, region=None):
    jaw = cv.poly([(408, 236), (424, 288), (458, 324), (512, 340), (566, 324), (600, 288), (616, 236),
                   (580, 270), (556, 300), (512, 306), (468, 300), (444, 270)], 6)
    lip = cv.ellipse((CX, 280), (44, 12), 6)
    area = np.clip(jaw + lip * 0.8, 0, 1) * m
    if region is not None:
        area *= region
    dots = (cv.grain(0.6) > 1 - density * 0.5).astype(np.float32)
    cv.multiply(color, area * 0.45, 1.0)
    cv.over((0.12, 0.08, 0.06), dots * area, 0.55)


# --- the players -------------------------------------------------------------------------

def happy():
    cv = Portrait(18)
    skin = np.array((0.86, 0.66, 0.55), np.float32)
    # A black jersey with a gold yoke and gold-white-gold stripes, gold collar.
    gold, black = (0.98, 0.72, 0.1), (0.07, 0.07, 0.08)
    opening = jersey(cv, black, trim=gold,
                     stripe=[(470, gold), (486, (0.95, 0.95, 0.93)), (502, gold)], lace=False)
    neck(cv, skin * 0.92, opening)
    cv.over(skin * 0.8, opening * cv.poly(NECK, 1.0))
    m = head(cv, skin)
    # wide-set, a little sleepy, eyebrows raised in the middle: the easygoing look
    for c in EYES:
        ball, cover = eye(cv, c, iris=(0.33, 0.21, 0.12), lid=0.35)
        lids(cv, c, skin * 0.95, ball, cover)
    brow(cv, [(436, 186), (456, 178), (482, 177), (494, 182)], (0.2, 0.12, 0.07), 9)
    brow(cv, [(530, 182), (542, 177), (568, 178), (588, 186)], (0.2, 0.12, 0.07), 9)
    nose(cv, tip_y=258, width=24)
    mouth(cv, smirk=1.0, y=292, half=32)
    stubble(cv, m, (0.75, 0.66, 0.6), density=0.5)
    # Hair: dark brown, short on the sides, a loose mop on top falling onto the forehead.
    hair = (0.17, 0.1, 0.06)
    cap = cv.poly([(400, 214), (398, 150), (420, 92), (466, 52), (512, 40), (560, 50), (606, 88),
                   (626, 146), (624, 214), (608, 176), (590, 140), (560, 128), (530, 136), (498, 128),
                   (464, 138), (436, 150), (416, 178)], 2)
    cv.over(hair, cap)
    cv.solid(cap)
    cv.tint((0.06, 0.04, 0.02), cv.radial((476, 80), 110) * cap)

    def strand(rng):
        x = rng.uniform(410, 616)
        y = rng.uniform(46, 120)
        if cap[int(y), int(x)] < 0.5:
            return None
        ang = np.pi / 2 + (x - CX) / 260 + rng.normal(0, 0.25)
        return x, y, ang, rng.uniform(20, 55)
    cv.hairs(1400, strand, (0.1, 0.06, 0.03), 0.7, 1.2)
    cv.hairs(500, strand, (0.32, 0.2, 0.11), 0.5, 1.0)

    def fringe(rng):
        x = rng.uniform(440, 600)
        return x, rng.uniform(118, 136), np.pi / 2 + rng.normal(0.15, 0.3), rng.uniform(14, 34)
    cv.hairs(260, fringe, hair, 0.9, 1.6)
    return cv


def kc():
    cv = Portrait(2)
    skin = np.array((0.8, 0.6, 0.5), np.float32)
    blue, red = (0.05, 0.2, 0.62), (0.8, 0.08, 0.12)
    opening = jersey(cv, blue, trim=red, stripe=[(482, red), (498, (0.95, 0.95, 0.95))])
    neck(cv, skin * 0.9, opening)
    cv.over(skin * 0.75, opening * cv.poly(NECK, 1.0))
    # Long black hair behind the head, falling past the jaw onto the shoulders.
    hair = (0.06, 0.05, 0.05)
    back = cv.poly([(392, 120), (420, 66), (470, 40), (554, 40), (604, 66), (632, 120), (650, 220),
                    (660, 330), (640, 380), (600, 360), (590, 250), (434, 250), (424, 360), (384, 380),
                    (364, 330), (374, 220)], 3)
    cv.over(hair, back)
    cv.solid(back)

    def long_strand(rng):
        x = rng.uniform(370, 654)
        y = rng.uniform(60, 330)
        if back[int(y), int(x)] < 0.5:
            return None
        return x, y, np.pi / 2 + (x - CX) / 900 + rng.normal(0, 0.08), rng.uniform(40, 90)
    cv.hairs(1500, long_strand, (0.17, 0.14, 0.13), 0.45, 1.0)
    m = head(cv, skin)
    top = cv.ellipse((512, 120), (118, 86), 2) * np.clip(1 - cv.poly([(380, 160), (644, 160), (644, 400), (380, 400)]), 0, 1)
    top = np.maximum(top, cv.ellipse((512, 120), (118, 86), 2) * (YY < 150))
    cv.over(hair, top)
    cv.solid(top)

    def top_strand(rng):
        x, y = rng.uniform(400, 624), rng.uniform(36, 150)
        if top[int(y), int(x)] < 0.5:
            return None
        return x, y, np.pi / 2 + (x - CX) / 140 + rng.normal(0, 0.12), rng.uniform(30, 70)
    cv.hairs(900, top_strand, (0.18, 0.15, 0.14), 0.45, 1.0)
    # The mask: off-white, faceted, wide at the brow, squared at the chin.
    outline = [(512, 54), (452, 58), (414, 72), (404, 130), (408, 220), (418, 280), (446, 320), (488, 342),
               (512, 346), (536, 342), (578, 320), (606, 280), (616, 220), (620, 130), (610, 72), (572, 58)]
    mask = cv.poly(outline, 1.2)
    shell = np.array((0.86, 0.86, 0.83), np.float32)
    body = shell[None, None] * (0.93 + 0.08 * cv.noise(60, 4))[..., None]
    a = mask[..., None]
    cv.img[:] = cv.img * (1 - a) + body * a
    cv.solid(mask)
    # facets: cheek planes and a nose ridge, light from the upper left
    for side in (1, -1):
        plane = cv.poly([(CX - side * 10, 240), (CX - side * 96, 214), (CX - side * 94, 282),
                         (CX - side * 66, 318), (CX - side * 20, 336)], 3) * mask
        cv.multiply((0.86, 0.86, 0.86) if side < 0 else (0.94, 0.94, 0.94), plane, 1.0)
        cv.over((0.55, 0.55, 0.53), cv.line([(CX - side * 12, 242), (CX - side * 40, 300), (CX - side * 30, 336)], 3, 1.5) * mask, 0.6)
    cv.over((0.97, 0.97, 0.95), cv.line([(506, 150), (504, 250)], 7, 3) * mask, 0.7)
    cv.multiply((0.7, 0.7, 0.7), cv.line([(522, 150), (528, 254)], 5, 3) * mask, 0.6)
    cv.multiply((0.6, 0.6, 0.6), blur(cv.line(outline + [outline[0]], 6), 3) * mask, 0.7)
    # angry eye holes, dark inside, with a glint of an eye
    for side in (1, -1):
        hole = cv.poly([(CX - side * 14, 216), (CX - side * 30, 200), (CX - side * 92, 178), (CX - side * 96, 196),
                        (CX - side * 84, 212), (CX - side * 40, 222)], 0.8)
        cv.over((0.05, 0.04, 0.04), hole)
        cv.over((0.02, 0.02, 0.02), cv.line([(CX - side * 14, 216), (CX - side * 30, 200), (CX - side * 92, 178)], 4, 0.8), 0.9)
        cv.over((0.85, 0.82, 0.76), cv.ellipse((CX - side * 52, 206), (5, 3), 1), 0.8)
        cv.over((0.3, 0.2, 0.12), cv.ellipse((CX - side * 52, 206), (2.5, 2.5), 0.6), 0.9)
        cv.multiply((0.55, 0.55, 0.55), cv.line([(CX - side * 12, 210), (CX - side * 32, 192), (CX - side * 96, 170)], 8, 3) * mask, 0.6)
    # three mouth slots
    for x in (492, 512, 532):
        slot = cv.poly([(x - 4, 268), (x + 4, 268), (x + 4, 322), (x - 4, 322)], 0.8)
        cv.over((0.04, 0.04, 0.04), slot)
    # scuffs and grime
    cv.multiply((0.82, 0.8, 0.77), np.clip(cv.noise(30, 3) - 0.6, 0, 1) * 3 * mask, 0.6)
    for _ in range(18):
        x, y = cv.rng.uniform(420, 604), cv.rng.uniform(80, 330)
        ang, ln = cv.rng.uniform(0, np.pi), cv.rng.uniform(6, 24)
        cv.over((0.6, 0.6, 0.58), cv.line([(x, y), (x + np.cos(ang) * ln, y + np.sin(ang) * ln)], 1.5, 0.5) * mask, 0.6)
    # brown leather straps across the hair, riveted to the mask
    strap = (0.42, 0.26, 0.14)
    for pts in ([(410, 104), (392, 110)], [(614, 104), (632, 110)], [(512, 56), (512, 30)]):
        band = cv.line(pts, 10, 0.8)
        cv.over(strap, band)
        cv.solid(band)
    for c in ((414, 104), (610, 104), (512, 62)):
        cv.over((0.25, 0.25, 0.26), cv.ellipse(c, (4, 4), 0.6))
    return cv


def toxie():
    cv = Portrait(23)
    skin = np.array((0.5, 0.58, 0.28), np.float32)
    red, black = (0.78, 0.07, 0.12), (0.06, 0.06, 0.06)
    opening = jersey(cv, red, trim=black, stripe=[(482, black), (498, (0.95, 0.95, 0.93)), (514, black)], lace=False)
    neck(cv, skin * 0.85, opening)
    cv.over(skin * 0.7, opening * cv.poly(NECK, 1.0))
    m = head(cv, skin, shadow=(0.55, 0.6, 0.45))
    # lumpy, mottled skin: bumps, darker blotches, yellow pus spots
    lumps = cv.noise(26, 4)
    cv.multiply((0.75, 0.8, 0.6), np.clip(lumps - 0.45, 0, 1) * 2.2 * m, 1.0)
    cv.tint((0.06, 0.07, 0.01), np.clip(0.55 - lumps, 0, 1) * 1.5 * m)
    for _ in range(40):
        x, y = cv.rng.uniform(420, 604), cv.rng.uniform(70, 320)
        r = cv.rng.uniform(4, 10)
        if m[int(y), int(x)] < 0.9:
            continue
        cv.multiply((0.7, 0.72, 0.5), cv.ellipse((x + 2, y + 3), (r, r * 0.8), 2), 0.7)
        cv.tint((0.08, 0.09, 0.03), cv.ellipse((x - 1, y - 1), (r * 0.7, r * 0.6), 2))
    # the exposed growth on the upper left of the scalp: pink-purple, folded
    growth = cv.ellipse((462, 82), (54, 40), 3, angle=-20) * m
    cv.over((0.74, 0.46, 0.55), growth)
    folds = cv.noise(10, 3)
    cv.multiply((0.72, 0.6, 0.66), np.clip(folds - 0.5, 0, 1) * 3 * growth, 1.0)
    cv.tint((0.08, 0.06, 0.07), np.clip(0.45 - folds, 0, 1) * 2 * growth)
    cv.multiply((0.5, 0.45, 0.4), cv.line([(410, 96), (440, 120), (490, 122), (516, 100)], 6, 3) * m, 0.7)
    # cracks
    cv.multiply((0.45, 0.45, 0.3), cv.line([(560, 110), (574, 150), (566, 180)], 2.5, 0.8) * m, 0.8)
    cv.multiply((0.45, 0.45, 0.3), cv.line([(430, 250), (446, 280), (440, 300)], 2.5, 0.8) * m, 0.8)
    # heavy brow ridge, one eye small and dark, the other drooping
    for side in (1, -1):
        cv.multiply((0.55, 0.6, 0.4), cv.ellipse((CX - side * 44, 194), (40, 12), 5) * m, 1.0)
        cv.tint((0.06, 0.07, 0.02), cv.ellipse((CX - side * 44, 176), (40, 10), 6) * m)
    ball, cover = eye(cv, (468, 210), iris=(0.12, 0.08, 0.05), white=(0.82, 0.8, 0.55), lid=0.2, angry=0.6, size=0.9)
    lids(cv, (468, 210), skin * 0.9, ball, cover, 0.9)
    ball, cover = eye(cv, (558, 216), iris=(0.1, 0.06, 0.04), white=(0.78, 0.72, 0.5), lid=0.6, size=0.85)
    lids(cv, (558, 216), skin * 0.85, ball, cover, 0.85)
    cv.multiply((0.5, 0.42, 0.35), cv.ellipse((558, 228), (22, 8), 4) * m, 0.8)
    # flat, wide nose
    nose(cv, skin_dark=(0.45, 0.4, 0.3), tip_y=256, width=28)
    # a crooked grin of yellowed teeth
    lipline = [(462, 290), (486, 296), (512, 298), (540, 294), (566, 284)]
    gap = cv.poly(lipline + [(560, 300), (540, 310), (512, 314), (484, 310), (464, 300)], 0.8)
    cv.over((0.2, 0.06, 0.05), gap)
    for i, x in enumerate(range(470, 562, 12)):
        h = 9 + (i * 7) % 5
        tooth = cv.poly([(x, 292 + (i % 3)), (x + 10, 292 + ((i + 1) % 3)), (x + 9, 292 + h), (x + 1, 292 + h - 1)], 0.6)
        cv.over((0.86, 0.8, 0.55) if i % 4 else (0.7, 0.62, 0.38), tooth * gap)
    cv.over((0.22, 0.24, 0.1), cv.line(lipline, 4, 0.8), 0.9)
    cv.multiply((0.6, 0.62, 0.45), cv.ellipse((CX, 326), (30, 8), 5) * m, 0.7)
    return cv


PAINTERS = {"happy": happy, "kc": kc, "toxie": toxie}


def main():
    import argparse
    ap = argparse.ArgumentParser(description="Paints the secret players' lineup portraits.")
    ap.add_argument("names", nargs="*", help=f"any of {', '.join(PAINTERS)} (default: all)")
    ap.add_argument("--out", default=str(Path(__file__).resolve().parent.parent / "roster" / "secrets"))
    a = ap.parse_args()
    unknown = [n for n in a.names if n not in PAINTERS]
    if unknown:
        ap.error(f"unknown secret player {', '.join(unknown)}")
    out = Path(a.out)
    out.mkdir(parents=True, exist_ok=True)
    for name in a.names or PAINTERS:
        PAINTERS[name]().save(out / f"{name}_portrait.png")
        print("painted", out / f"{name}_portrait.png")


if __name__ == "__main__":
    main()
