#!/usr/bin/env python3
"""paint_secret_jersey.py - paints Happy's Boston Bruins jersey on the game's jersey layout.

Writes three 1024x1024 PNGs into roster/secrets/:
  happy_jersey.png         colour: black body, gold V-neck, gold/white/gold sleeve and hem
                           stripes with black between, the spoked-B crest, the bear-head
                           patch on the left shoulder, the back's centre and yoke seams
  happy_jersey_spec.png    shine (grey): satin stitching shines, chenille and knit don't
  happy_jersey_height.png  relief (grey, 128 = flat): the crest patch, its embroidery and the
                           ribbed collar; the loader adds it to the jersey's own cloth folds

The design is drawn in 3D: the skater jersey model (rendering/jersey/jersey_1_0_0_0_0_0_0_0_0
in your data0.big) is baked into its UV layout, so every texel knows where it sits on the
body. Hem stripes follow height, sleeve stripes go round the arm, the crest is laid flat on
the chest and the collar follows the neck opening. Only the model's shape is read; the PNGs
hold no pixels from the game. The layout is one piece shaped like a cross: back at the top,
front at the bottom, sleeves left and right, the neck hole in the middle; the black corner
bottom-left is the undershirt collar.

Reference: the screen-worn jersey from Happy Gilmore (1996), a vintage Bruins home black.

Usage: paint_secret_jersey.py [--out DIR] [--game DIR] [--preview]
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
MODEL = "rendering/jersey/jersey_1_0_0_0_0_0_0_0_0.rx2"
OUT = 1024
SS = 2                      # supersampling
N = OUT * SS

# Colours (sRGB). The stripes and collar are knitted gold; the crest is a brighter chenille.
BLACK = np.array([0.045, 0.045, 0.05], np.float32)
GOLD = np.array([0.99, 0.70, 0.05], np.float32)
CREST_GOLD = np.array([0.99, 0.82, 0.09], np.float32)
WHITE = np.array([0.93, 0.92, 0.88], np.float32)
STITCH_BLACK = np.array([0.03, 0.03, 0.035], np.float32)

# Layout constants measured from the model (metres; y up, +z forward).
HEM_Y, SHOULDER_Y = 0.927, 1.64
SLEEVE_U = (0.22, 0.215)    # armpit column and sleeve length in u (left sleeve; right mirrors)
CREST_Y, CREST_R = 1.322, 0.128
V_TIP_Y, V_SLOPE, COLLAR_W = 1.505, 1.6, 0.03


# --- geometry -------------------------------------------------------------------------------

def bake(game: Path):
    big = game / "data0.big.orig"
    if not big.exists():
        big = game / "data0.big"
    archive = roster_apply.Archive(bytearray(big.read_bytes()),
                                   Path(str(big).replace(".big", ".bh")).read_bytes())
    mesh = head_preview.load_meshes(archive.read(MODEL))[0]
    pos, uv, tris = mesh["pos"], mesh["uv"], mesh["tris"]
    P = np.full((N, N, 3), np.nan, np.float32)
    NRM = np.zeros((N, N, 3), np.float32)
    for t in tris:
        q = uv[t] * N
        x, y = q[:, 0], q[:, 1]
        n = np.cross(pos[t[1]] - pos[t[0]], pos[t[2]] - pos[t[0]])
        n = n / (np.linalg.norm(n) + 1e-12)
        x0, x1 = int(max(0, np.floor(x.min()) - 1)), int(min(N - 1, np.ceil(x.max()) + 1))
        y0, y1 = int(max(0, np.floor(y.min()) - 1)), int(min(N - 1, np.ceil(y.max()) + 1))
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
        NRM[y0:y1 + 1, x0:x1 + 1][inside] = n
    return P, NRM


def smooth_step(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0, 1)
    return t * t * (3 - 2 * t)


def band(x, lo, hi, aa):
    """1 inside [lo, hi], antialiased over aa."""
    return smooth_step(lo - aa, lo + aa, x) * (1 - smooth_step(hi - aa, hi + aa, x))


# --- noise ------------------------------------------------------------------------------------

class Noise:
    def __init__(self, seed):
        self.rng = np.random.default_rng(seed)

    def value(self, cell, octaves=3, persistence=0.5):
        total = np.zeros((N, N), np.float32)
        amp, norm = 1.0, 0.0
        for _ in range(octaves):
            k = max(2, int(N / cell) + 3)
            g = self.rng.random((k, k)).astype(np.float32)
            total += cv2.resize(g, (N, N), interpolation=cv2.INTER_CUBIC) * amp
            norm += amp
            amp *= persistence
            cell /= 2
        return total / norm

    def grain(self, sigma=0.8):
        g = self.rng.standard_normal((N, N)).astype(np.float32)
        return cv2.GaussianBlur(g, (0, 0), sigma) if sigma else g


# --- the spoked B --------------------------------------------------------------------------------
# Measured from the screen-worn jersey, in units of the crest radius (x right, y down).

# B_OUTER includes the black outline; the holes are the white counters inside it.
B_OUTER = [(-0.474, -0.629), (0.25, -0.629), (0.457, -0.44), (0.457, -0.09), (0.34, 0.0),
           (0.457, 0.09), (0.457, 0.44), (0.27, 0.629), (-0.474, 0.629)]
B_HOLE_TOP = [(-0.167, -0.367), (0.105, -0.367), (0.145, -0.327), (0.145, -0.176),
              (0.105, -0.136), (-0.167, -0.136)]
B_HOLE_BOTTOM = [(-0.154, 0.1), (0.124, 0.1), (0.164, 0.14), (0.164, 0.292), (0.124, 0.332),
                 (-0.154, 0.332)]
RING_IN = 0.865             # gold ring's inner edge
OUTLINE = 0.062             # the B's black embroidered outline
SPOKE = 0.042               # half width of the black spokes


def poly_sdf(lx, ly, pts):
    """Signed distance to a polygon (negative inside), in the polygon's units."""
    pts = np.asarray(pts, np.float32)
    d = np.full(lx.shape, np.inf, np.float32)
    sign = np.ones(lx.shape, np.float32)
    for i in range(len(pts)):
        ax, ay = pts[i]
        bx, by = pts[(i + 1) % len(pts)]
        ex, ey = bx - ax, by - ay
        wx, wy = lx - ax, ly - ay
        t = np.clip((wx * ex + wy * ey) / (ex * ex + ey * ey), 0, 1)
        dx, dy = wx - ex * t, wy - ey * t
        d = np.minimum(d, dx * dx + dy * dy)
        c1 = ly >= ay
        c2 = ly < by
        c3 = ex * wy > ey * wx
        flip = (c1 & c2 & c3) | (~c1 & ~c2 & ~c3)
        sign = np.where(flip, -sign, sign)
    return sign * np.sqrt(d)


def crest_layers(lx, ly, aa):
    """Coverage masks of the crest's parts at local coords (units of the crest radius)."""
    r = np.hypot(lx, ly)
    disc = 1 - smooth_step(1 - aa, 1 + aa, r)
    ring = disc * smooth_step(RING_IN - aa, RING_IN + aa, r)
    b_out = poly_sdf(lx, ly, B_OUTER)
    holes = np.minimum(poly_sdf(lx, ly, B_HOLE_TOP), poly_sdf(lx, ly, B_HOLE_BOTTOM))
    b_shape = np.maximum(b_out, -holes)                          # the B with its counters cut
    b_all = 1 - smooth_step(-aa, aa, b_shape)                    # B incl. outline
    b_fill = 1 - smooth_step(-aa, aa, b_shape + OUTLINE)         # gold inside the outline
    ang = np.arctan2(ly, lx)
    spoke_d = np.full(lx.shape, np.inf, np.float32)
    for k in range(8):
        a = k * np.pi / 4
        # distance to the ray from the centre at angle a
        along = lx * np.cos(a) + ly * np.sin(a)
        across = np.abs(-lx * np.sin(a) + ly * np.cos(a))
        spoke_d = np.minimum(spoke_d, np.where(along > 0, across, np.inf))
    b_solid = 1 - smooth_step(-aa, aa, b_out)                    # spokes run behind the B
    spokes = ((1 - smooth_step(SPOKE - aa, SPOKE + aa, spoke_d))
              * (1 - smooth_step(RING_IN - aa, RING_IN + aa, r)) * (1 - b_solid))
    return dict(r=r, ang=ang, disc=disc, ring=ring, b_all=b_all, b_fill=b_fill, b_shape=b_shape,
                spokes=spokes)


# --- painting -------------------------------------------------------------------------------------

def paint(P, NRM):
    noise = Noise(7)
    valid = ~np.isnan(P[..., 0])
    X, Y, Z = (np.nan_to_num(P[..., i]) for i in range(3))
    vv, uu = (np.mgrid[0:N, 0:N].astype(np.float32) + 0.5) / N
    # texel size in metres, for antialiasing in 3D units
    gy, gx = np.gradient(np.nan_to_num(P), axis=(0, 1))
    tex_m = np.maximum(np.linalg.norm(gx, axis=-1), np.linalg.norm(gy, axis=-1))
    tex_m = np.where(valid, np.clip(tex_m, 1e-5, 0.003), 0.0)
    w = cv2.GaussianBlur(valid.astype(np.float32), (0, 0), 6)
    tex_m = cv2.GaussianBlur(tex_m, (0, 0), 6) / np.maximum(w, 1e-6)
    tex_m = np.where(w > 1e-3, tex_m, 0.0007).astype(np.float32)

    col = np.empty((N, N, 3), np.float32)
    col[:] = BLACK
    spec = np.full((N, N), 0.085, np.float32)
    height = np.zeros((N, N), np.float32)

    # Sleeve parameter: 0 at the armpit, 1 at the cuff.
    in_band = (vv > 0.2) & (vv < 0.8)
    t_left = (SLEEVE_U[0] - uu) / SLEEVE_U[1]
    t_right = (uu - (1 - SLEEVE_U[0])) / SLEEVE_U[1]
    sleeve_t = np.where(uu < 0.5, t_left, t_right)
    sleeve = in_band & (sleeve_t > 0) & valid
    sleeve_aa = 1.0 / (SLEEVE_U[1] * N) * 1.2

    def stripes(param, edges, aa, region):
        """edges: (lo, hi, colour) bands along param; paints them and returns their mask."""
        total = np.zeros((N, N), np.float32)
        for lo, hi, c in edges:
            m = band(param, lo, hi, aa) * region
            col[:] = col * (1 - m[..., None]) + c * m[..., None]
            total += m
        return total

    # Hem: from the bottom, gold 95, black 30, white 58, black 30, gold 70 (of 283), over
    # 21% of the shoulder-to-hem height.
    hem_h = 0.21 * (SHOULDER_Y - HEM_Y)
    parts = np.cumsum([0, 95, 30, 58, 30, 70]) / 283 * hem_h + HEM_Y - 0.01
    parts[0] = HEM_Y - 0.05
    hem_aa = tex_m * 0.8
    hem = stripes(Y, [(parts[0], parts[1], GOLD), (parts[2], parts[3], WHITE),
                      (parts[4], parts[5], GOLD)], hem_aa, (valid & ~sleeve).astype(np.float32))

    # Sleeves: gold 40, black 15, white 30, black 15, gold 40 (of 140) between 20% and 64% of
    # the way from armpit to cuff, leaving black at the cuff as on the real one.
    s = np.cumsum([0, 40, 15, 30, 15, 40]) / 140 * 0.44 + 0.2
    slv = stripes(sleeve_t, [(s[0], s[1], GOLD), (s[2], s[3], WHITE), (s[4], s[5], GOLD)],
                  sleeve_aa, sleeve.astype(np.float32))
    spec += 0.02 * (hem + slv)

    # Collar: the neck hole (no texels, enclosed) plus a V on the front.
    hole = (~valid).astype(np.uint8)
    nlab, lab = cv2.connectedComponents(hole)
    centre = lab[int(0.5 * N), int(0.5 * N)]
    neck = (lab == centre).astype(np.uint8)
    vee = valid & (Z > 0.04) & (Y > V_TIP_Y + V_SLOPE * np.abs(X)) & (Y < 1.62) & (np.abs(X) < 0.12)
    opening = (neck.astype(bool) | vee).astype(np.uint8)
    dist_m = neckline_distance(P, valid, neck, X, Y, Z)
    collar = band(dist_m, -1, COLLAR_W, tex_m) * valid * (1 - opening)
    # knitted rib across the band, two stitch lines along it
    rib = 0.5 + 0.5 * np.sin(np.arctan2(X, Z) * 140)                 # ribs across the band
    along = dist_m / COLLAR_W
    stitch = band(along, 0.15, 0.21, 0.03) + band(along, 0.82, 0.88, 0.03)
    collar_col = GOLD * (0.92 + 0.08 * rib[..., None]) * (1 - 0.18 * stitch[..., None])
    collar_col *= (0.86 + 0.14 * np.sin(np.clip(along, 0, 1) * np.pi))[..., None]   # rolled edge
    col[:] = col * (1 - collar[..., None]) + collar_col * collar[..., None]
    inside_v = (vee & ~neck.astype(bool)).astype(np.float32)
    col[:] = col * (1 - inside_v[..., None]) + np.array([0.02, 0.02, 0.022]) * inside_v[..., None]
    height += collar * (0.35 + 0.15 * np.sin(np.clip(along, 0, 1) * np.pi)) + collar * 0.05 * rib
    spec += collar * 0.03

    # Crest: laid flat on the chest.
    front = valid & (Z > 0.08) & (NRM[..., 2] > 0.25)
    lx = X / CREST_R
    ly = (CREST_Y - Y) / CREST_R
    aa = np.maximum(tex_m / CREST_R, 1e-4) * 0.9
    L = crest_layers(lx, ly, aa)
    fm = front.astype(np.float32)
    disc, ring, b_all, b_fill, spokes = (L[k] * fm for k in ("disc", "ring", "b_all", "b_fill", "spokes"))
    r, ang = L["r"], L["ang"]

    # white twill field
    twill = 0.5 + 0.5 * np.sin((lx + ly) * CREST_R * 2600)
    field = WHITE * (0.95 + 0.05 * twill[..., None]) * (0.97 + 0.03 * noise.value(6)[..., None])
    # satin-stitched gold ring: stitches run across the ring (radial lines)
    sat = 0.5 + 0.5 * np.sin(ang * 260 + noise.value(40) * 3)
    ring_shade = 0.82 + 0.18 * np.sin(np.clip((r - RING_IN) / (1 - RING_IN), 0, 1) * np.pi)
    ring_col = CREST_GOLD * ((0.9 + 0.1 * sat) * ring_shade)[..., None]
    edge_stitch = band(r, 0.955, 0.975, 0.006)
    ring_col *= (1 - 0.25 * edge_stitch)[..., None]
    # black spokes (satin, stitched along their length)
    spoke_col = STITCH_BLACK * 1.4
    # chenille B: fuzzy loops, domed so the middle catches more light
    inner = np.clip(-(L["b_shape"] + OUTLINE) / 0.12, 0, 1)
    fuzz = noise.grain(0.9) * 0.06 + (noise.value(3) - 0.5) * 0.12
    b_col = CREST_GOLD * ((0.80 + 0.2 * np.sqrt(inner)) * (1 + fuzz))[..., None]
    # embroidered outline: diagonal satin stitches with a soft sheen
    out_sat = 0.5 + 0.5 * np.sin((lx - ly) * CREST_R * 3200)
    outline_col = STITCH_BLACK + np.array([0.05, 0.05, 0.05]) * out_sat[..., None]

    crest = disc
    c = field
    c = c * (1 - spokes[..., None]) + spoke_col * spokes[..., None]
    c = c * (1 - b_all[..., None]) + outline_col * b_all[..., None]
    c = c * (1 - b_fill[..., None]) + b_col * b_fill[..., None]
    c = c * (1 - ring[..., None]) + ring_col * ring[..., None]
    # a faint shadow where the patch sits on the knit
    shadow = band(L["r"], 1.0, 1.06, 0.03) * fm
    col[:] = col * (1 - 0.5 * shadow[..., None])
    col[:] = col * (1 - crest[..., None]) + c * crest[..., None]
    spec = spec * (1 - crest) + crest * (0.16 * (1 - b_all) + 0.06 * b_fill + 0.3 * (b_all - b_fill)
                                         + 0.22 * ring)
    dome = np.sqrt(inner)
    height += crest * 0.35 + ring * 0.25 + b_all * 0.2 + b_fill * (0.25 + 0.45 * dome) + spokes * 0.08
    height -= (b_all - b_fill) * 0.12 * (1 - out_sat)

    # Back seams: down the middle from the collar to the yoke, and the yoke curving across.
    back = valid & (Z < -0.03)
    yoke_y = 1.52 - 0.9 * X * X
    yoke = band(Y - yoke_y, -0.0025, 0.0025, tex_m) * back * (np.abs(X) < 0.3)
    centre = band(X, -0.0022, 0.0022, tex_m) * back * (Y > yoke_y)
    seam = np.clip(yoke + centre, 0, 1)
    col[:] = col * (1 - 0.55 * seam[..., None])
    height -= seam * 0.25
    height += band(Y - yoke_y, 0.0025, 0.012, tex_m) * back * (np.abs(X) < 0.3) * 0.08

    # The bear-head patch on the left shoulder (the wearer's left is +x).
    patch, p_col, p_spec, p_h = bear_patch(P, NRM, valid, sleeve, sleeve_t, uu, tex_m, noise)
    col[:] = col * (1 - patch[..., None]) + p_col * patch[..., None]
    spec = spec * (1 - patch) + p_spec * patch
    height = height * (1 - patch) + p_h * patch
    crest = np.maximum(crest, patch)

    # Knit: fine grain everywhere and wales running down the body and along the sleeves.
    wale_torso = 0.5 + 0.5 * np.sin(uu * N * 1.9)
    wale_sleeve = 0.5 + 0.5 * np.sin(vv * N * 1.9)
    wale = np.where(sleeve, wale_sleeve, wale_torso)
    knit = (1 - crest) * (0.96 + 0.04 * wale + noise.grain(0.6) * 0.025)
    col *= np.where(crest > 0.5, 1.0, knit)[..., None]
    height += (1 - crest) * (wale - 0.5) * 0.06

    col = np.clip(col, 0, 1)
    # Gutter: spread the edge texels outward so mips and seams don't pick up stray colour.
    filled = valid.astype(np.uint8)
    for img in (col, spec, height):
        pass
    col, spec, height = dilate_gutter(col, filled), dilate_gutter(spec, filled), dilate_gutter(height, filled)
    # the black corner (undershirt collar) and anything outside the layout: plain knit black
    return col, spec, height


def neckline_distance(P, valid, neck, X, Y, Z):
    """Distance in metres from each texel to the neckline: the neck hole's edge (smoothed in
    3D) and, on the front, the two sides of the V."""
    edge = cv2.dilate(neck, np.ones((3, 3), np.uint8)).astype(bool) & valid
    pts = P[edge]
    c = pts.mean(0)
    ang = np.arctan2(pts[:, 0] - c[0], pts[:, 2] - c[2])
    bins = 360
    idx = ((ang + np.pi) / (2 * np.pi) * bins).astype(int) % bins
    curve = np.array([pts[idx == b].mean(0) for b in range(bins) if (idx == b).any()])
    k = 9                                                       # circular moving average
    pad = np.concatenate([curve[-k:], curve, curve[:k]])
    ker = np.ones(2 * k + 1) / (2 * k + 1)
    curve = np.stack([np.convolve(pad[:, i], ker, "valid") for i in range(3)], 1)
    dist = np.full(X.shape, 1.0, np.float32)
    near = valid & (np.abs(X) < 0.25) & (Y > 1.3)
    q = np.stack([X[near], Y[near], Z[near]], 1)
    best = np.full(len(q), np.inf, np.float32)
    for i in range(0, len(curve), 32):
        d = np.linalg.norm(q[:, None, :] - curve[None, i:i + 32, :], axis=-1).min(1)
        best = np.minimum(best, d)
    # the V's two sides, front only, measured across the chest (x, y)
    x0 = 0.11
    for sgn in (-1, 1):
        ax, ay = 0.0, V_TIP_Y
        bx, by = sgn * x0, V_TIP_Y + V_SLOPE * x0
        ex, ey = bx - ax, by - ay
        wx, wy = q[:, 0] - ax, q[:, 1] - ay
        t = np.clip((wx * ex + wy * ey) / (ex * ex + ey * ey), 0, 1)
        dv = np.hypot(wx - ex * t, wy - ey * t)
        best = np.where(q[:, 2] > 0.04, np.minimum(best, dv), best)
    dist[near] = best
    return dist


def bear_patch(P, NRM, valid, sleeve, sleeve_t, uu, tex_m, noise):
    """A stitched bear head (the Bruins shoulder patch) on the outside of the left shoulder."""
    want = np.array([1.0, 0.35, 0.3], np.float32)
    want /= np.linalg.norm(want)
    cand = valid & sleeve & (uu > 0.5) & (sleeve_t > 0.02) & (sleeve_t < 0.22)
    score = np.where(cand, NRM @ want, -9)
    flat = np.argsort(score.ravel())[-400:]
    p0 = np.nan_to_num(P).reshape(-1, 3)[flat].mean(0)
    n0 = NRM.reshape(-1, 3)[flat].mean(0)
    n0 /= np.linalg.norm(n0)
    up = np.array([0, 1, 0], np.float32)
    e_up = up - up.dot(n0) * n0
    e_up /= np.linalg.norm(e_up)
    right = np.cross(-n0, e_up)
    size = 0.058                                    # half the patch's height, metres
    d = np.nan_to_num(P) - p0
    lx = (d @ right) / size
    ly = -(d @ e_up) / size
    near = valid & (np.linalg.norm(d, axis=-1) < 2.2 * size) & ((NRM @ n0) > 0.2)
    aa = np.maximum(tex_m / size, 1e-4)

    def ell(cx, cy, rx, ry):
        return np.hypot((lx - cx) / rx, (ly - cy) / ry) - 1

    # head silhouette: skull, two ears, a snout reaching down-left, the jaw
    head = np.minimum.reduce([ell(0.08, -0.05, 0.78, 0.8), ell(-0.5, -0.72, 0.27, 0.25),
                              ell(0.62, -0.7, 0.27, 0.25), ell(-0.38, 0.55, 0.5, 0.36),
                              ell(0.05, 0.62, 0.42, 0.3)])
    border = 1 - smooth_step(0.16 - aa, 0.16 + aa, head)        # white edge, beyond the face
    face = 1 - smooth_step(-aa, aa, head)
    wx = lx + 0.25 * (noise.value(60) - 0.5)
    wy = ly + 0.25 * (noise.value(60) - 0.5)
    # tiger-like stripes contouring round the eyes and down the muzzle
    eye_l, eye_r = (-0.28, -0.12), (0.34, -0.14)
    r_eye = np.minimum(np.hypot(wx - eye_l[0], wy - eye_l[1]), np.hypot(wx - eye_r[0], wy - eye_r[1]))
    stripes = smooth_step(0.35, 0.55, np.sin(r_eye * 13 + wy * 2.5))
    stripes *= smooth_step(0.18, 0.3, r_eye)
    stripes = np.maximum(stripes, smooth_step(0.6, 0.8, np.sin(wx * 9 - wy * 4)) * (wy > 0.25) * 0.8)
    brown = smooth_step(-0.35, -0.05, head) * (1 - smooth_step(-0.05, 0, head))
    eye_ring = np.minimum(ell(*eye_l, 0.2, 0.15), ell(*eye_r, 0.2, 0.15))
    eye_white = np.minimum(ell(*eye_l, 0.1, 0.07), ell(*eye_r, 0.1, 0.07))
    pupil = np.minimum(ell(eye_l[0] + 0.02, eye_l[1], 0.045, 0.05), ell(eye_r[0] + 0.02, eye_r[1], 0.045, 0.05))
    nose = ell(-0.66, 0.42, 0.2, 0.15)
    mouth = ell(-0.3, 0.78, 0.26, 0.16)
    teeth = (1 - smooth_step(-aa, aa, mouth)) * (smooth_step(0.5, 0.8, np.sin(lx * 40)) * (ly < 0.72))
    c = np.empty(P.shape, np.float32)
    c[:] = np.array([0.94, 0.93, 0.9])
    thread = 0.9 + 0.1 * (0.5 + 0.5 * np.sin((lx * 0.4 + ly) * 70))
    gold = np.array([1.0, 0.8, 0.08]) * thread[..., None]
    c = np.where(face[..., None] > 0.5, gold, c)
    c = c * (1 - 0.6 * brown[..., None]) + np.array([0.55, 0.28, 0.05]) * 0.6 * brown[..., None]
    sm = (stripes * face)[..., None]
    c = c * (1 - sm) + np.array([0.04, 0.035, 0.03]) * sm
    for mask, colour in ((eye_ring, (0.03, 0.03, 0.03)), (eye_white, (0.95, 0.95, 0.92)),
                         (pupil, (0.02, 0.02, 0.02)), (nose, (0.03, 0.03, 0.03)),
                         (mouth, (0.85, 0.1, 0.12))):
        m = (1 - smooth_step(-aa, aa, mask))[..., None]
        c = c * (1 - m) + np.array(colour) * m
    c = c * (1 - teeth[..., None]) + np.array([0.95, 0.95, 0.92]) * teeth[..., None]
    patch = border * near
    spec = 0.12 + 0.12 * face
    height = 0.3 + 0.15 * face - 0.1 * stripes * face
    return patch.astype(np.float32), c.astype(np.float32), spec.astype(np.float32), height.astype(np.float32)


def dilate_gutter(img, valid):
    out = img.copy()
    mask = valid.copy()
    k = np.ones((3, 3), np.uint8)
    for _ in range(12):
        grown = cv2.dilate(mask, k)
        ring = (grown == 1) & (mask == 0)
        if not ring.any():
            break
        if out.ndim == 3:
            blurred = cv2.blur(out * mask[..., None], (3, 3)) / np.maximum(cv2.blur(mask.astype(np.float32), (3, 3)), 1e-6)[..., None]
            out[ring] = blurred[ring]
        else:
            blurred = cv2.blur(out * mask, (3, 3)) / np.maximum(cv2.blur(mask.astype(np.float32), (3, 3)), 1e-6)
            out[ring] = blurred[ring]
        mask = grown
    return out


def save(img, path, mode):
    small = cv2.resize(img, (OUT, OUT), interpolation=cv2.INTER_AREA)
    a = np.clip(small * 255 + 0.5, 0, 255).astype(np.uint8)
    Image.fromarray(a, mode).save(path)
    print(f"Wrote {path}")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--out", default=str(REPO / "roster" / "secrets"))
    ap.add_argument("--game", default=str(REPO / "game" / "extracted"))
    a = ap.parse_args()
    P, NRM = bake(Path(a.game))
    col, spec, height = paint(P, NRM)
    out = Path(a.out)
    save(col, out / "happy_jersey.png", "RGB")
    save(spec, out / "happy_jersey_spec.png", "L")
    save(np.clip(0.5 + height * 0.35, 0, 1), out / "happy_jersey_height.png", "L")


if __name__ == "__main__":
    main()
