#!/usr/bin/env python3
"""paint_secret_clothes.py - paints Toxie's clothes: a dirty ripped shirt and torn dirty jeans.

Writes into roster/secrets/:
  toxie_jersey.png, toxie_jersey_spec.png, toxie_jersey_height.png
                     1024x1024 on the game's jersey layout: a dingy off-white shirt with
                     grime, sweat stains and rips that show his green skin
  toxie_pants.png    512x512 on the skater pant layout: dirty faded blue jeans, the
                     seams stitched, the thighs torn; a pink patch off the model for the tutu
  toxie_socks.png    512x512 on the sock layout (a wrap round the shin): the jeans' legs,
                     torn at the knee, dirtier toward the skate

Every texture is painted in 3D: the model (from your data0.big) is baked into its UV
layout, so rips, dirt and seams sit on the body and cross the layout's seams cleanly. Only
the models' shapes are read; the PNGs hold no pixels from the game.

Reference: the Toxic Avenger's torn, filthy clothes (1984 film), over which he wears the
tutu (roster.json "gear").

Usage: paint_secret_clothes.py [--out DIR] [--game DIR]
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

def denim(P, nz, uv_n, n):
    """Faded, dirty denim with a twill weave (diagonal in texture space)."""
    gy, gx = np.mgrid[0:n, 0:n].astype(np.float32)
    twill = 0.5 + 0.5 * np.sin((gx + gy) * 2 * np.pi / (n / 140))
    fade = smooth_step(0.4, 0.75, nz.fbm(P, 5.0))
    col = mix(DENIM, DENIM_FADED, fade * 0.7)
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


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--out", default=str(REPO / "roster" / "secrets"))
    ap.add_argument("--game", default=str(REPO / "game" / "extracted"))
    a = ap.parse_args()
    out = Path(a.out)
    arc = archive(Path(a.game))
    col, spec, height = paint_shirt(arc)
    save(col, out / "toxie_jersey.png", 1024, "RGB")
    save(spec, out / "toxie_jersey_spec.png", 1024, "L")
    save(np.clip(0.5 + height * 0.35, 0, 1), out / "toxie_jersey_height.png", 1024, "L")
    save(paint_pants(arc), out / "toxie_pants.png", 512, "RGB")
    save(paint_socks(arc), out / "toxie_socks.png", 512, "RGB")


if __name__ == "__main__":
    main()
