#!/usr/bin/env python3
"""paint_secret_clothes.py - paints the secret players' street clothes.

Toxie: a dirty ripped shirt and torn dirty jeans. KC: a white T-shirt under a frayed,
sun-faded denim vest, and black jeans.

Writes into roster/secrets/:
  toxie_jersey.png, toxie_jersey_spec.png, toxie_jersey_height.png
                     1024x1024 on the game's jersey layout: a dingy off-white shirt with
                     grime, sweat stains and rips that show his green skin
  toxie_pants.png    512x512 on the skater pant layout: dirty faded blue jeans, the
                     seams stitched, the thighs torn; a pink patch off the model for the tutu
  toxie_socks.png    512x512 on the sock layout (a wrap round the shin): the jeans' legs,
                     torn at the knee, dirtier toward the skate
  kc_jersey.png, kc_jersey_spec.png, kc_jersey_height.png
                     the tee (short sleeves, bare forearms) under an open denim vest with
                     frayed armholes, chest pockets and seams; the colours of his bag of
                     bats (roster.json "gear": "bag") in the layout's unused top-left corner
  kc_pants.png, kc_socks.png
                     worn black jeans

Every texture is painted in 3D: the model (from your data0.big) is baked into its UV
layout, so rips, dirt and seams sit on the body and cross the layout's seams cleanly. Only
the models' shapes are read; the PNGs hold no pixels from the game.

References: the Toxic Avenger's torn, filthy clothes (1984 film), over which he wears the
tutu (roster.json "gear"); Casey Jones' street clothes in the 1990 film and in cosplay
photos on Wikimedia Commons (looked at only; nothing copied).

Usage: paint_secret_clothes.py [toxie] [kc] [--out DIR] [--game DIR]
Needs numpy, Pillow and OpenCV.
"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path

import cv2
import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import head_preview  # noqa: E402
import roster_apply  # noqa: E402

REPO = HERE.parent
JERSEY = "rendering/jersey/jersey_1_0_0_0_0_0_0_0_0.rx2"
PANTS = "rendering/pant/pant_0_0_0_0_0_0.rx2"
SOCK = "rendering/sock/sock_0_0_0_0_0_0.rx2"

SHIRT = np.array([0.80, 0.77, 0.67], np.float32)
SWEAT = np.array([0.72, 0.62, 0.36], np.float32)
DIRT = np.array([0.36, 0.28, 0.18], np.float32)
DENIM = np.array([0.20, 0.31, 0.50], np.float32)
DENIM_FADED = np.array([0.42, 0.52, 0.66], np.float32)
THREAD = np.array([0.90, 0.88, 0.80], np.float32)
SKIN = np.array([0.42, 0.62, 0.17], np.float32)
SKIN_DARK = np.array([0.24, 0.38, 0.09], np.float32)
TUTU_PINK = np.array([0.95, 0.56, 0.75], np.float32)


# --- baking and noise -----------------------------------------------------------------------

def archive(game: Path):
    big = game / "data0.big.orig"
    if not big.exists():
        big = game / "data0.big"
    return roster_apply.Archive(bytearray(big.read_bytes()), Path(str(big).replace(".big", ".bh")).read_bytes())


def bake(arc, model: str, n: int):
    """Per texel of an n x n map: the model position there (NaN off the model) and normal."""
    mesh = head_preview.load_meshes(arc.read(model))[0]
    pos, uv, tris = mesh["pos"], mesh["uv"], mesh["tris"]
    P = np.full((n, n, 3), np.nan, np.float32)
    NRM = np.zeros((n, n, 3), np.float32)
    for t in tris:
        q = uv[t] * n
        x, y = q[:, 0], q[:, 1]
        nn = np.cross(pos[t[1]] - pos[t[0]], pos[t[2]] - pos[t[0]])
        nn = nn / (np.linalg.norm(nn) + 1e-12)
        x0, x1 = int(max(0, np.floor(x.min()) - 1)), int(min(n - 1, np.ceil(x.max()) + 1))
        y0, y1 = int(max(0, np.floor(y.min()) - 1)), int(min(n - 1, np.ceil(y.max()) + 1))
        den = (y[1] - y[2]) * (x[0] - x[2]) + (x[2] - x[1]) * (y[0] - y[2])
        if abs(den) < 1e-12:
            continue
        gy, gx = np.mgrid[y0:y1 + 1, x0:x1 + 1] + 0.5
        w0 = ((y[1] - y[2]) * (gx - x[2]) + (x[2] - x[1]) * (gy - y[2])) / den
        w1 = ((y[2] - y[0]) * (gx - x[2]) + (x[0] - x[2]) * (gy - y[2])) / den
        w2 = 1 - w0 - w1
        inside = (w0 >= -0.03) & (w1 >= -0.03) & (w2 >= -0.03)
        p = w0[..., None] * pos[t[0]] + w1[..., None] * pos[t[1]] + w2[..., None] * pos[t[2]]
        P[y0:y1 + 1, x0:x1 + 1][inside] = p[inside]
        NRM[y0:y1 + 1, x0:x1 + 1][inside] = nn
    return P, NRM, mesh


class Noise3:
    """Smooth value noise in 3D (trilinear over a random lattice), deterministic."""

    def __init__(self, seed: int, size: int = 48):
        self.g = np.random.default_rng(seed).random((size, size, size)).astype(np.float32)
        self.size = size

    def __call__(self, p, freq):
        q = np.nan_to_num(p) * freq
        i = np.floor(q).astype(np.int64)
        f = q - i
        f = f * f * (3 - 2 * f)
        s = self.size
        out = 0
        for dx in (0, 1):
            for dy in (0, 1):
                for dz in (0, 1):
                    w = (f[..., 0] if dx else 1 - f[..., 0]) * (f[..., 1] if dy else 1 - f[..., 1]) * \
                        (f[..., 2] if dz else 1 - f[..., 2])
                    out = out + w * self.g[(i[..., 0] + dx) % s, (i[..., 1] + dy) % s, (i[..., 2] + dz) % s]
        return out

    def fbm(self, p, freq, octaves=4):
        total, amp, norm = 0, 1.0, 0
        for o in range(octaves):
            total = total + amp * self(p + 17.3 * o, freq * 2 ** o)
            norm += amp
            amp *= 0.5
        return total / norm


def smooth_step(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0, 1)
    return t * t * (3 - 2 * t)


def mix(a, b, t):
    t = np.asarray(t, np.float32)[..., None]
    return a * (1 - t) + b * t


def rip_field(P, rips, noise, ragged=0.35):
    """For each texel: >0 inside a rip (how deep), the distance to its edge (negative
    outside), and the rip's local 'across' coordinate (for threads)."""
    inside = np.full(P.shape[:2], -1.0, np.float32)
    across = np.zeros(P.shape[:2], np.float32)
    for centre, (rx, ry), tilt in rips:
        d = np.nan_to_num(P) - np.array(centre, np.float32)
        c, s = np.cos(tilt), np.sin(tilt)
        lx = d[..., 0] * c + d[..., 1] * s
        ly = -d[..., 0] * s + d[..., 1] * c
        lz = d[..., 2]
        r = np.sqrt((lx / rx) ** 2 + (ly / ry) ** 2 + (lz / max(rx, ry) * 0.6) ** 2)
        jag = (noise.fbm(P, 60.0, 3) - 0.5) * 2 * ragged
        edge = 1 - r + jag
        take = edge > inside
        inside[take] = edge[take]
        across[take] = (ly / ry)[take]
    return inside, across


def dilate_gutter(img, valid, rounds=12):
    out = img.copy()
    mask = valid.astype(np.uint8)
    k = np.ones((3, 3), np.uint8)
    for _ in range(rounds):
        grown = cv2.dilate(mask, k)
        ring = (grown == 1) & (mask == 0)
        if not ring.any():
            break
        m = mask.astype(np.float32)
        if out.ndim == 3:
            blurred = cv2.blur(out * m[..., None], (3, 3)) / np.maximum(cv2.blur(m, (3, 3)), 1e-6)[..., None]
        else:
            blurred = cv2.blur(out * m, (3, 3)) / np.maximum(cv2.blur(m, (3, 3)), 1e-6)
        out[ring] = blurred[ring]
        mask = grown
    return out


def save(img, path, size, mode):
    small = cv2.resize(np.nan_to_num(img).astype(np.float32), (size, size), interpolation=cv2.INTER_AREA)
    a = np.clip(small * 255 + 0.5, 0, 255).astype(np.uint8)
    Image.fromarray(a, mode).save(path)
    print(f"Wrote {path}")


def skin(P, noise):
    m = noise.fbm(P, 30.0, 3)
    return mix(SKIN_DARK, SKIN, smooth_step(0.25, 0.75, m))


def tear(col, P, inside, across, noise, threads):
    """Rips into `col`: green skin inside, a dark frayed rim, and (for denim) white weft
    threads across the hole."""
    hole = smooth_step(0.0, 0.06, inside)
    rim = smooth_step(-0.10, 0.0, inside) * (1 - hole)
    fray = noise.fbm(P, 150.0, 2)
    col = mix(col, col * 0.55 + THREAD * 0.25, rim * smooth_step(0.35, 0.7, fray))
    inner = skin(P, noise) * (0.55 + 0.45 * smooth_step(0.0, 0.35, inside))[..., None]
    if threads:
        line = 0.5 + 0.5 * np.cos(across * 2 * np.pi * 7 + (noise(P, 40.0) - 0.5) * 3)
        strand = smooth_step(0.82, 0.95, line) * smooth_step(0.05, 0.2, inside) * \
            smooth_step(0.3, 0.6, noise(P, 25.0))
        inner = mix(inner, THREAD, strand)
    return mix(col, inner, hole), hole


# --- the shirt ------------------------------------------------------------------------------

def paint_shirt(arc, n=2048):
    P, NRM, _ = bake(arc, JERSEY, n)
    valid = ~np.isnan(P[..., 0])
    nz = Noise3(11)
    y = P[..., 1]
    col = np.broadcast_to(SHIRT, P.shape).astype(np.float32).copy()
    # Old yellowed cotton: blotchy tone, sweat at the armpits and collar, grime low and
    # down the front, smears.
    col *= (0.88 + 0.16 * nz.fbm(P, 9.0))[..., None]
    arm = np.exp(-(((np.abs(np.nan_to_num(P[..., 0])) - 0.22) / 0.07) ** 2 + ((y - 1.45) / 0.09) ** 2))
    neck = np.exp(-((np.sqrt(np.nan_to_num(P[..., 0]) ** 2 + (np.nan_to_num(P[..., 2]) - 0.02) ** 2) - 0.08) / 0.05) ** 2
                  - ((y - 1.58) / 0.07) ** 2)
    col = mix(col, SWEAT, np.clip(arm + neck, 0, 1) * 0.65 * nz.fbm(P + 3, 14.0))
    grime = smooth_step(1.25, 0.93, y) * 0.55 + 0.45 * smooth_step(0.55, 0.8, nz.fbm(P + 9, 6.0))
    col = mix(col, DIRT, np.clip(grime, 0, 1) * 0.6 * nz.fbm(P + 5, 22.0, 3))
    smear = smooth_step(0.62, 0.72, nz.fbm(P * np.array([1, 3, 1], np.float32) + 21, 7.0))
    col = mix(col, DIRT * 0.8, smear * 0.7)
    # Rips (centre, half size, tilt): chest, belly, back, shoulders, sleeves, the hem.
    rips = [((0.10, 1.38, 0.14), (0.055, 0.035), 0.4), ((-0.08, 1.12, 0.15), (0.07, 0.04), -0.3),
            ((0.02, 0.97, 0.14), (0.09, 0.05), 0.1), ((-0.12, 1.30, -0.12), (0.07, 0.05), 0.6),
            ((0.09, 1.05, -0.13), (0.06, 0.06), -0.2), ((0.20, 1.55, 0.0), (0.05, 0.04), 0.0),
            ((-0.36, 1.48, 0.02), (0.05, 0.035), 1.2), ((0.40, 1.42, -0.02), (0.045, 0.04), 0.9),
            ((-0.18, 0.96, -0.10), (0.08, 0.04), 0.0)]
    rips = [(c, (rx * 1.6, ry * 1.6), t) for c, (rx, ry), t in rips]
    inside, across = rip_field(P, rips, Noise3(12), ragged=0.45)
    col, hole = tear(col, P, inside, across, Noise3(13), threads=False)
    # Undershirt collar corner and the neck trim: just more dirty shirt.
    col = np.clip(col, 0, 1)
    spec = np.full(P.shape[:2], 0.12, np.float32) * (1 - hole) + 0.25 * hole
    rim = smooth_step(-0.12, 0.0, inside) * (1 - smooth_step(0.0, 0.05, inside))
    height = -0.6 * smooth_step(0.0, 0.08, inside) + 0.5 * rim + 0.15 * (nz.fbm(P, 40.0) - 0.5)
    col = dilate_gutter(col, valid)
    spec = dilate_gutter(spec, valid)
    height = dilate_gutter(height.astype(np.float32), valid)
    return col, spec, height


# --- the jeans ------------------------------------------------------------------------------

def denim(P, nz, uv_n, n, dark=DENIM, faded=DENIM_FADED):
    """Faded, dirty denim with a twill weave (diagonal in texture space)."""
    gy, gx = np.mgrid[0:n, 0:n].astype(np.float32)
    twill = 0.5 + 0.5 * np.sin((gx + gy) * 2 * np.pi / (n / 140))
    fade = smooth_step(0.4, 0.75, nz.fbm(P, 5.0))
    col = mix(dark, faded, fade * 0.7)
    col = col * (0.9 + 0.12 * twill)[..., None] * (0.9 + 0.15 * nz.fbm(P, 25.0, 3))[..., None]
    return col


def paint_pants(arc, n=1024):
    P, NRM, mesh = bake(arc, PANTS, n)
    valid = ~np.isnan(P[..., 0])
    nz = Noise3(21)
    col = denim(P, nz, None, n)
    y = P[..., 1]
    # Dirt: thicker toward the legs' bottom and the seat; patches.
    dirt = smooth_step(0.95, 0.72, y) * 0.5 + 0.5 * smooth_step(0.55, 0.85, nz.fbm(P + 4, 8.0))
    col = mix(col, DIRT, np.clip(dirt, 0, 1) * 0.75 * nz.fbm(P + 7, 18.0, 3))
    # The waistband, darker.
    band = smooth_step(1.08, 1.10, y)
    col = mix(col, col * 0.8, band)
    # Torn thighs.
    rips = [((0.12, 0.83, 0.15), (0.06, 0.035), 0.1), ((-0.14, 0.78, 0.16), (0.05, 0.03), -0.2),
            ((0.16, 0.90, -0.10), (0.05, 0.03), 0.3), ((-0.20, 0.88, 0.05), (0.04, 0.03), 0.0)]
    rips = [(c, (rx * 1.5, ry * 1.6), t) for c, (rx, ry), t in rips]
    inside, across = rip_field(P, rips, Noise3(22), ragged=0.3)
    col, _ = tear(col, P, inside, across, Noise3(23), threads=True)
    col = dilate_gutter(np.clip(col, 0, 1), valid)
    # The tutu's colour, on a spot no pant triangle uses (TutuOnPants samples it).
    gy, gx = np.mgrid[0:n, 0:n].astype(np.float32) / n
    spot = (np.abs(gx - 0.5) < 0.04) & (np.abs(gy - 0.93) < 0.04) & ~valid
    col[spot] = TUTU_PINK
    return col


def paint_socks(arc, n=1024):
    P, NRM, mesh = bake(arc, SOCK, n)
    valid = ~np.isnan(P[..., 0])
    nz = Noise3(31)
    col = denim(P, nz, None, n)
    y = P[..., 1]
    dirt = smooth_step(0.6, 0.2, y) * 0.8 + 0.3 * smooth_step(0.55, 0.85, nz.fbm(P + 4, 8.0))
    col = mix(col, DIRT, np.clip(dirt, 0, 1) * 0.85 * nz.fbm(P + 9, 16.0, 3))
    # The knee (front, about two thirds up the sock) torn open; a smaller tear on the shin.
    lo, hi = np.nanmin(P, axis=(0, 1)), np.nanmax(P, axis=(0, 1))
    cx = float((lo[0] + hi[0]) / 2)
    knee = float(lo[1] + 0.72 * (hi[1] - lo[1]))
    front = float(hi[2]) - 0.02
    rips = [((cx, knee, front), (0.085, 0.06), 0.0), ((cx + 0.02, knee - 0.22, front - 0.01), (0.05, 0.03), 0.3)]
    inside, across = rip_field(P, rips, Noise3(32), ragged=0.3)
    col, _ = tear(col, P, inside, across, Noise3(33), threads=True)
    col = np.clip(col, 0, 1)
    # The sock map is a wrap: fill what the model doesn't cover from its neighbours.
    return dilate_gutter(col, valid, rounds=40)


# --- KC: tee, denim vest, black jeans ------------------------------------------------------

TEE = np.array([0.92, 0.91, 0.88], np.float32)
KC_SKIN = np.array([0.80, 0.62, 0.52], np.float32)
VEST_DARK = np.array([0.36, 0.47, 0.62], np.float32)
VEST_FADED = np.array([0.62, 0.70, 0.80], np.float32)
STITCH = np.array([0.78, 0.60, 0.32], np.float32)
BLACK_DENIM = np.array([0.07, 0.07, 0.08], np.float32)
BLACK_FADED = np.array([0.22, 0.22, 0.24], np.float32)


def paint_kc_shirt(arc, n=2048):
    P, NRM, _ = bake(arc, JERSEY, n)
    valid = ~np.isnan(P[..., 0])
    nz = Noise3(41)
    x, y, z = (np.nan_to_num(P[..., i]) for i in range(3))
    ax = np.abs(x)
    height = np.zeros(P.shape[:2], np.float32)
    # The layout's sleeves are its left and right arms (u < 0.235, mirrored), the shoulder at
    # u 0.235 and the cuff at u ~0.02; the arms hang down and out, so |x| can't tell them apart.
    u = (np.arange(n, dtype=np.float32) + 0.5) / n
    su = np.broadcast_to(np.minimum(u, 1 - u)[None, :], ax.shape)       # 0 at the cuffs
    along = np.clip((0.235 - su) / 0.215, 0, 1)                          # 0 shoulder .. 1 cuff

    # The tee: short sleeves to about a third of the way down the arm, bare arms below.
    col = np.broadcast_to(TEE, P.shape).astype(np.float32).copy()
    col *= (0.93 + 0.08 * nz.fbm(P, 8.0))[..., None]
    col = mix(col, DIRT, 0.25 * smooth_step(0.6, 0.85, nz.fbm(P + 3, 10.0)))
    sleeve_end = 0.36 + 0.02 * (nz(P, 40.0) - 0.5)
    arm = smooth_step(sleeve_end - 0.01, sleeve_end + 0.01, along)
    skin = KC_SKIN * (0.9 + 0.12 * nz.fbm(P + 7, 20.0))[..., None]
    col = mix(col, skin, arm)
    hem = np.exp(-((along - sleeve_end + 0.03) / 0.015) ** 2) * (1 - arm)
    col = mix(col, col * 0.82, hem)
    height += 0.25 * hem

    # The vest: on the torso and over the shoulders, open down the front, closed down the
    # sides, with armholes cut (and frayed) down to just below the armpit. The layout's torso
    # starts at su 0.235 (the shoulder seam); its sides run su 0.235-0.3.
    armhole = 0.24 + 0.05 * smooth_step(1.22, 1.34, y)
    cut = armhole + 0.006 * (nz.fbm(P, 30.0) - 0.5)
    torso = smooth_step(cut - 0.002, cut + 0.002, su)
    gap = 0.03 + 0.05 * smooth_step(1.25, 1.62, y)               # the open front, wider at the neck
    front_open = smooth_step(0.0, 0.04, z) * (1 - smooth_step(gap - 0.004, gap + 0.004, ax))
    ring = np.hypot(x, z + 0.01)                                # the tee's crew neck shows above it
    collar = smooth_step(1.55, 1.58, y) * (1 - smooth_step(0.115, 0.125, ring))
    vest = np.clip(torso * (1 - front_open) * (1 - collar), 0, 1)
    jean = denim(P, nz, None, n, VEST_DARK, VEST_FADED)
    jean = mix(jean, VEST_FADED * 1.05, 0.35 * smooth_step(1.3, 1.6, y))     # sun-bleached up top
    # Seams: down the front and back panels and across the yoke, double-stitched in tan.
    seams = np.exp(-((ax - 0.13) / 0.004) ** 2) * smooth_step(1.47, 1.44, y)
    seams = np.maximum(seams, np.exp(-((y - 1.47) / 0.004) ** 2))
    jean = mix(jean, jean * 0.7, seams)
    stitch = np.maximum(np.exp(-((ax - 0.138) / 0.0018) ** 2) * smooth_step(1.47, 1.44, y),
                        np.exp(-((y - 1.462) / 0.0018) ** 2))
    dash = 0.5 + 0.5 * np.sign(np.sin((y + ax) * 2 * np.pi / 0.01))
    jean = mix(jean, STITCH, 0.8 * stitch * dash)
    height += 0.3 * seams * vest
    # Chest pockets with button flaps (front), clear of the open front.
    for side in (-1, 1):
        px = side * 0.125
        pocket = ((np.abs(x - px) < 0.04) & (y > 1.31) & (y < 1.41) & (z > 0.02)).astype(np.float32)
        flap = ((np.abs(x - px) < 0.043) & (y > 1.385) & (y < 1.425) & (z > 0.02)).astype(np.float32)
        edge = cv2.dilate(pocket, np.ones((7, 7), np.uint8)) - pocket
        fedge = cv2.dilate(flap, np.ones((7, 7), np.uint8)) - flap
        jean = mix(jean, jean * 0.55, np.clip(edge + fedge, 0, 1))
        jean = mix(jean, jean * 0.85, flap)
        jean = mix(jean, STITCH, 0.7 * np.clip(edge + fedge, 0, 1) * dash)
        button = np.exp(-((x - px) ** 2 + (y - 1.398) ** 2) / 0.007 ** 2) * (z > 0.02)
        jean = mix(jean, np.array([0.70, 0.62, 0.45], np.float32), button)
        height += 0.4 * flap + 0.3 * button
    # Fraying: pale threads hang off the armholes and the front edges.
    fray_edge = np.maximum(np.exp(-((su - cut) / 0.006) ** 2),
                           np.exp(-((ax - gap) / 0.01) ** 2) * smooth_step(0.0, 0.04, z))
    threads = smooth_step(0.55, 0.8, 0.5 + 0.5 * np.sin((y + z) * 2 * np.pi / 0.006 + 5 * nz(P, 60.0)))
    fray = fray_edge * threads * vest
    jean = mix(jean, THREAD * 0.95, 0.8 * fray)
    col = mix(col, jean, vest)
    vest_edge = np.exp(-((su - cut) / 0.002) ** 2) + np.exp(-((ax - gap) / 0.004) ** 2) * smooth_step(0.0, 0.04, z)
    height += 0.5 * vest + 0.3 * np.clip(vest_edge, 0, 1)

    col = np.clip(col, 0, 1)
    spec = (0.10 + 0.05 * (1 - vest) * (1 - arm) + 0.2 * arm).astype(np.float32)
    height = height - 0.25 + 0.1 * (nz.fbm(P, 40.0) - 0.5)
    return dilate_gutter(col, valid), dilate_gutter(spec, valid), dilate_gutter(height.astype(np.float32), valid)


def paint_kc_pants(arc, n=1024, model=PANTS, rounds=12):
    P, NRM, _ = bake(arc, model, n)
    valid = ~np.isnan(P[..., 0])
    nz = Noise3(51)
    col = denim(P, nz, None, n, BLACK_DENIM, BLACK_FADED)
    col = mix(col, BLACK_FADED * 1.2, 0.35 * smooth_step(0.6, 0.85, nz.fbm(P + 2, 9.0)))  # worn
    return dilate_gutter(np.clip(col, 0, 1), valid, rounds=rounds)


def toxie(arc, out):
    col, spec, height = paint_shirt(arc)
    save(col, out / "toxie_jersey.png", 1024, "RGB")
    save(spec, out / "toxie_jersey_spec.png", 1024, "L")
    save(np.clip(0.5 + height * 0.35, 0, 1), out / "toxie_jersey_height.png", 1024, "L")
    save(paint_pants(arc), out / "toxie_pants.png", 512, "RGB")
    save(paint_socks(arc), out / "toxie_socks.png", 512, "RGB")


# KC's bag of bats (roster.json "gear": "bag") takes its colours from flat swatches in the
# jersey layout's top-left corner, which no jersey triangle uses; src/nhl3on3_roster.cpp
# points each part at its swatch's centre (u, v).
BAG_SWATCHES = {  # (u, v): colour
    (0.035, 0.035): (0.40, 0.25, 0.14),   # the bag: worn brown leather
    (0.100, 0.035): (0.20, 0.12, 0.07),   # its bands and rim: dark leather
    (0.165, 0.035): (0.05, 0.04, 0.04),   # inside the mouth
    (0.035, 0.100): (0.16, 0.11, 0.08),   # the strap
    (0.100, 0.100): (0.70, 0.48, 0.26),   # the baseball bat: varnished wood
    (0.165, 0.100): (0.88, 0.78, 0.58),   # the cricket bat: pale willow
    (0.035, 0.165): (0.09, 0.09, 0.09),   # grips: black tape and rubber
    (0.100, 0.165): (0.72, 0.74, 0.77),   # golf club heads: steel
    (0.165, 0.165): (0.32, 0.32, 0.34),   # golf club shafts
}


def bag_swatches(col, spec, height):
    n = col.shape[0]
    for (u, v), rgb in BAG_SWATCHES.items():
        x0, x1 = int((u - 0.032) * n), int((u + 0.032) * n)
        y0, y1 = int((v - 0.032) * n), int((v + 0.032) * n)
        col[y0:y1, x0:x1] = rgb
        spec[y0:y1, x0:x1] = 0.3 if v > 0.15 else 0.15
        height[y0:y1, x0:x1] = 0.0


def kc(arc, out):
    col, spec, height = paint_kc_shirt(arc)
    bag_swatches(col, spec, height)
    save(col, out / "kc_jersey.png", 1024, "RGB")
    save(spec, out / "kc_jersey_spec.png", 1024, "L")
    save(np.clip(0.5 + height * 0.35, 0, 1), out / "kc_jersey_height.png", 1024, "L")
    save(paint_kc_pants(arc), out / "kc_pants.png", 512, "RGB")
    save(paint_kc_pants(arc, model=SOCK, rounds=40), out / "kc_socks.png", 512, "RGB")


PAINTERS = {"toxie": toxie, "kc": kc}


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("who", nargs="*", choices=[[]] + list(PAINTERS), help="default: all")
    ap.add_argument("--out", default=str(REPO / "roster" / "secrets"))
    ap.add_argument("--game", default=str(REPO / "game" / "extracted"))
    a = ap.parse_args()
    out = Path(a.out)
    arc = archive(Path(a.game))
    for who in a.who or PAINTERS:
        PAINTERS[who](arc, out)


if __name__ == "__main__":
    main()
