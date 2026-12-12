#!/usr/bin/env python3
"""fit_secret_mask.py - puts a 3D mask model (a .glb) on a secret player's head.

The mask is scaled so its eye holes sit over the head's eyes, and moved forward until it is
clear of the face everywhere. Then:

  roster/secrets/<id>_mask_model.bin   the mask's mesh, in the head model's space, with UVs
                                       on the head's face map (see below); the loader adds
                                       it to the head model (roster.json "mask_model")
  roster/secrets/<id>_face.png         the face map with the mask baked into the face under
                                       it: each texel there takes the mask's colour straight
                                       in front of it, or a dark shadow where an eye hole or
                                       slot shows the face

The mask's UVs are the face map's at the point of the face straight behind each vertex, so
the mask shows its own texture through the face map, and through its holes you see the
dark face behind (and the head's own eyes). Nothing in the outputs comes from the game: the
head model (from your data0.big) is only measured.

The mask used for KC is "Casey Jones mask (TMNT)" by jcwiki on Sketchfab, CC BY 4.0
(https://sketchfab.com/3d-models/casey-jones-mask-tmnt-65a664a1f6804809824da99bf81f2911);
its derived mesh and the baked face carry the same licence and credit (THIRD_PARTY.md).

Model file (little-endian): "MSK1", u32 vertex count, u32 triangle count, then per vertex
float3 position, float3 normal, float2 uv; then u32 x 3 per triangle (front faces wound like
the game's: counter-clockwise seen from outside). Every triangle is there twice, once each
way, as the mask is a thin sheet seen from both sides.

Usage: fit_secret_mask.py MASK.glb [--id kc] [--head 1070] [--game DIR]
Needs numpy, Pillow and OpenCV.
"""
from __future__ import annotations

import argparse
import io
import json
import struct
import sys
from pathlib import Path

import cv2
import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import head_preview  # noqa: E402
import paint_secret_clothes  # noqa: E402

REPO = HERE.parent
SECRETS = REPO / "roster" / "secrets"
CLEARANCE = 0.004          # how far in front of the face the mask stays (m)
SHADOW = np.array([0.07, 0.06, 0.06], np.float32)   # the face seen through the holes


def load_glb(path: Path):
    """The first mesh of a glTF binary, in world space: positions, normals, UVs, triangles
    and its base colour texture."""
    d = path.read_bytes()
    if d[:4] != b"glTF":
        raise SystemExit(f"{path} is not a .glb")
    clen = struct.unpack_from("<I", d, 12)[0]
    j = json.loads(d[20:20 + clen])
    at = 20 + clen
    blen = struct.unpack_from("<I", d, at)[0]
    buf = d[at + 8:at + 8 + blen]

    def accessor(i):
        a = j["accessors"][i]
        bv = j["bufferViews"][a["bufferView"]]
        n = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}[a["type"]]
        dt = {5126: np.float32, 5125: np.uint32, 5123: np.uint16, 5121: np.uint8}[a["componentType"]]
        off = bv.get("byteOffset", 0) + a.get("byteOffset", 0)
        size = np.dtype(dt).itemsize * n
        stride = bv.get("byteStride", size)
        raw = np.frombuffer(buf, np.uint8, (a["count"] - 1) * stride + size, off)
        rows = np.lib.stride_tricks.as_strided(raw, (a["count"], size), (stride, 1)).copy()
        return rows.view(dt).reshape(a["count"], n)

    # The node that holds the mesh, and the transforms down to it.
    parent = {c: i for i, node in enumerate(j["nodes"]) for c in node.get("children", [])}
    mesh_node = next(i for i, node in enumerate(j["nodes"]) if "mesh" in node)
    matrix = np.eye(4)
    i = mesh_node
    while i is not None:
        node = j["nodes"][i]
        local = np.eye(4)
        if "matrix" in node:
            local = np.array(node["matrix"], np.float64).reshape(4, 4).T
        else:
            if "scale" in node:
                local = np.diag(list(node["scale"]) + [1.0]) @ local
            if "rotation" in node:
                x, y, z, w = node["rotation"]
                r = np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                              [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                              [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])
                rot = np.eye(4)
                rot[:3, :3] = r
                local = rot @ local
            if "translation" in node:
                tr = np.eye(4)
                tr[:3, 3] = node["translation"]
                local = tr @ local
        matrix = local @ matrix
        i = parent.get(i)
    prim = j["meshes"][j["nodes"][mesh_node]["mesh"]]["primitives"][0]
    attrs = prim["attributes"]
    pos = accessor(attrs["POSITION"]).astype(np.float64)
    nrm = accessor(attrs["NORMAL"]).astype(np.float64)
    uv = accessor(attrs["TEXCOORD_0"]).astype(np.float64)
    tris = accessor(prim["indices"]).reshape(-1, 3).astype(np.int64)
    pos = (np.c_[pos, np.ones(len(pos))] @ matrix.T)[:, :3]
    nrm = nrm @ np.linalg.inv(matrix[:3, :3])
    nrm /= np.linalg.norm(nrm, axis=1, keepdims=True)
    material = j["materials"][prim["material"]]
    image = j["images"][j["textures"][material["pbrMetallicRoughness"]["baseColorTexture"]["index"]]["source"]]
    bv = j["bufferViews"][image["bufferView"]]
    tex = Image.open(io.BytesIO(buf[bv.get("byteOffset", 0):bv.get("byteOffset", 0) + bv["byteLength"]]))
    return pos, nrm, uv, tris, tex.convert("RGB")


def raster(points2d, tris, values, lo, cell, shape, keep_max_of=None):
    """Rasterises triangles given in 2D: per cell the interpolated `values` (n x k) of the
    triangle covering it, the one with the largest `keep_max_of` where several do, and that
    triangle's index (-1 where none)."""
    h, w = shape
    out = np.full((h, w, values.shape[1]), np.nan, np.float64)
    best = np.full((h, w), -np.inf)
    which = np.full((h, w), -1, np.int64)
    q = (points2d - lo) / cell
    for k, t in enumerate(tris):
        x, y = q[t, 0], q[t, 1]
        x0, x1 = int(max(0, np.floor(x.min()))), int(min(w - 1, np.ceil(x.max())))
        y0, y1 = int(max(0, np.floor(y.min()))), int(min(h - 1, np.ceil(y.max())))
        if x0 > x1 or y0 > y1:
            continue
        den = (y[1] - y[2]) * (x[0] - x[2]) + (x[2] - x[1]) * (y[0] - y[2])
        if abs(den) < 1e-12:
            continue
        gy, gx = np.mgrid[y0:y1 + 1, x0:x1 + 1] + 0.5
        w0 = ((y[1] - y[2]) * (gx - x[2]) + (x[2] - x[1]) * (gy - y[2])) / den
        w1 = ((y[2] - y[0]) * (gx - x[2]) + (x[0] - x[2]) * (gy - y[2])) / den
        w2 = 1 - w0 - w1
        inside = (w0 >= -1e-6) & (w1 >= -1e-6) & (w2 >= -1e-6)
        if not inside.any():
            continue
        val = w0[..., None] * values[t[0]] + w1[..., None] * values[t[1]] + w2[..., None] * values[t[2]]
        key = val[..., keep_max_of] if keep_max_of is not None else np.zeros_like(w0)
        sub_best = best[y0:y1 + 1, x0:x1 + 1]
        take = inside & (key > sub_best)
        sub_best[take] = key[take]
        out[y0:y1 + 1, x0:x1 + 1][take] = val[take]
        which[y0:y1 + 1, x0:x1 + 1][take] = k
    return out, which


def mask_eye_holes(pos, tris):
    """The centres of the mask's two eye holes (the largest holes either side of the middle),
    from its outline seen from the front."""
    n = 600
    lo = pos[:, :2].min(0)
    scale = (n - 1) / (pos[:, :2].max(0) - lo).max()
    cover = np.zeros((n, n), np.uint8)
    for t in tris:
        cv2.fillConvexPoly(cover, np.round((pos[t, :2] - lo) * scale).astype(np.int32), 1)
    count, labels, stats, centres = cv2.connectedComponentsWithStats(1 - cover)
    holes = []
    for i in range(1, count):
        x, y, w, h, area = stats[i]
        if x > 0 and y > 0 and x + w < n - 1 and y + h < n - 1:
            holes.append((area, centres[i] / scale + lo))
    holes.sort(key=lambda h: -h[0])
    eyes = [c for _, c in holes[:2]]
    if len(eyes) < 2 or eyes[0][0] * eyes[1][0] >= 0:
        raise SystemExit("couldn't find the mask's eye holes")
    return sorted(eyes, key=lambda c: c[0])


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("glb", type=Path)
    ap.add_argument("--id", default="kc", help="the secret's id: writes <id>_mask_model.bin and <id>_face.png")
    ap.add_argument("--head", default="1070", help="the face id of the head the secret wears")
    ap.add_argument("--face", type=Path, help="the face map to bake into (default: the secret's face PNG)")
    ap.add_argument("--width", type=float, default=1.08, help="extra width, as a share of the fitted size")
    ap.add_argument("--height", type=float, default=1.12,
                    help="extra height (about the eye line, so the eyes stay put), as a share")
    ap.add_argument("--tilt", type=float, default=12.0,
                    help="degrees the top leans back about the eye line, to follow the forehead")
    ap.add_argument("--game", default=str(REPO / "game" / "extracted"))
    a = ap.parse_args()

    pos, nrm, muv, tris, tex = load_glb(a.glb)
    arc = paint_secret_clothes.archive(Path(a.game))
    meshes = {m["name"]: m for m in head_preview.load_meshes(arc.read(f"rendering/player/head_{a.head}.rx2"))}
    head = meshes["head"]
    eyes = sorted((meshes["leye"]["pos"].mean(0), meshes["reye"]["pos"].mean(0)), key=lambda c: c[0])

    # Scale: eye holes over the eyes. Width a little more, to cover the cheeks.
    holes = mask_eye_holes(pos, tris)
    s = (eyes[1][0] - eyes[0][0]) / (holes[1][0] - holes[0][0])
    hole_y = (holes[0][1] + holes[1][1]) / 2
    pos[:, 1] = hole_y + (pos[:, 1] - hole_y) * a.height
    scale = np.array([s * a.width, s, s])
    pos = pos * scale
    nrm = nrm / scale * np.array([1.0, 1.0 / a.height, 1.0])
    nrm /= np.linalg.norm(nrm, axis=1, keepdims=True)
    eye_y = (eyes[0][1] + eyes[1][1]) / 2
    pos += np.array([0.0, eye_y - hole_y * s, 0.0])
    t = np.radians(a.tilt)                      # top back (-z), about the eye line
    rot = np.array([[1, 0, 0], [0, np.cos(t), np.sin(t)], [0, -np.sin(t), np.cos(t)]])
    pivot = np.array([0.0, eye_y, 0.0])
    pos = (pos - pivot) @ rot.T + pivot
    nrm = nrm @ rot.T

    # The face seen from the front: per 1 mm cell, the front-most z of the head (and eyes),
    # and the face map's UV there.
    cell = 0.001
    lo = np.array([-0.16, 1.5])
    shape = (int(0.5 / cell), int(0.32 / cell))
    parts = [head, meshes["leye"], meshes["reye"]]
    front = np.full(shape, -np.inf)
    for m in parts:
        vals = m["pos"][:, 2:3].astype(np.float64)
        z, _ = raster(m["pos"][:, :2].astype(np.float64), m["tris"], vals, lo, cell, shape, keep_max_of=0)
        front = np.fmax(front, np.nan_to_num(z[..., 0], nan=-np.inf))
    huv, _ = raster(head["pos"][:, :2].astype(np.float64), head["tris"],
                    np.c_[head["uv"], head["pos"][:, 2]].astype(np.float64), lo, cell, shape, keep_max_of=2)

    def lookup(grid, xy):
        c = np.clip(((xy - lo) / cell).astype(int), 0, [shape[1] - 1, shape[0] - 1])
        return grid[c[:, 1], c[:, 0]]

    # On the face by its middle: forward until the brow, nose and muzzle clear the face by
    # CLEARANCE. Its sides curve back further than the game's broad, flat faces do, so where
    # they would cut into the cheeks they are bent out instead, smoothly over the mesh.
    behind = lookup(front, pos[:, :2])
    gap = np.where(np.isfinite(behind), behind + CLEARANCE - pos[:, 2], -np.inf)
    half = np.abs(pos[:, 0]).max()
    middle = np.abs(pos[:, 0]) < 0.45 * half
    pos[:, 2] += gap[middle].max()
    need = np.maximum(np.where(np.isfinite(behind), behind + CLEARANCE - pos[:, 2], 0.0), 0.0)
    # Neighbours share a vertex of a triangle, or sit at the same place (UV seams).
    key = np.round(pos / 1e-5).astype(np.int64)
    _, weld = np.unique(key, axis=0, return_inverse=True)
    weld = weld.ravel()
    edges = np.r_[tris[:, [0, 1]], tris[:, [1, 2]], tris[:, [2, 0]]]
    edges = weld[edges]
    count = weld.max() + 1
    lift = np.zeros(count)
    np.maximum.at(lift, weld, need)
    for _ in range(25):                      # spread the lift so the bend is gradual
        spread = np.zeros(count)
        np.maximum.at(spread, edges[:, 0], lift[edges[:, 1]] * 0.85)
        np.maximum.at(spread, edges[:, 1], lift[edges[:, 0]] * 0.85)
        lift = np.maximum(lift, spread)
    pos[:, 2] += lift[weld]
    print(f"scale {s:.3f} (x {s * a.width:.3f}), mask y {pos[:, 1].min():.3f}-{pos[:, 1].max():.3f}, "
          f"z {pos[:, 2].min():.3f}-{pos[:, 2].max():.3f}")

    # Each vertex's UV: the face map's straight behind it.
    uv = lookup(huv, pos[:, :2])[:, :2]
    if np.isnan(uv).any():
        raise SystemExit(f"{int(np.isnan(uv).any(1).sum())} mask vertices are off the face")
    spans = np.ptp(uv[tris], axis=1).max(1)
    if spans.max() > 0.1:
        print(f"warning: {int((spans > 0.1).sum())} mask triangles cross a seam of the face map")

    # The bake: every face map texel whose point of the face is behind the mask takes the
    # mask's colour in front of it (or the shadow, in a hole).
    face_path = a.face or SECRETS / f"{a.id}_face.png"
    face = np.asarray(Image.open(face_path).convert("RGB"), np.float32) / 255
    n = face.shape[0]
    P, _ = raster(head["uv"].astype(np.float64), head["tris"], head["pos"].astype(np.float64),
                  np.zeros(2), 1.0 / n, (n, n))
    on_face = ~np.isnan(P[..., 0])
    # The mask seen from the front: its UV at each cell, and the cells inside its outline.
    mval, which = raster(pos[:, :2], tris, np.c_[muv, pos[:, 2]], lo, cell, shape, keep_max_of=2)
    outline = (which >= 0).astype(np.uint8)
    contours, _ = cv2.findContours(outline, cv2.RETR_EXTERNAL, cv2.CHAIN_APPROX_NONE)
    filled = np.zeros_like(outline)
    cv2.drawContours(filled, contours, -1, 1, -1)
    filled = cv2.erode(filled, np.ones((3, 3), np.uint8))
    fp = P[on_face]
    hit = lookup(mval, fp[:, :2].astype(np.float64))
    inside = lookup(filled, fp[:, :2].astype(np.float64)) > 0
    behind_mask = inside & (fp[:, 2] > lookup(front, fp[:, :2].astype(np.float64)) - 0.03)
    texture = np.asarray(tex.resize((2048, 2048), Image.LANCZOS), np.float32) / 255
    th, tw = texture.shape[:2]
    colour = np.tile(SHADOW, (len(fp), 1))
    got = ~np.isnan(hit[:, 0])
    tu = np.clip((hit[got, 0] * tw).astype(int), 0, tw - 1)
    tv = np.clip((hit[got, 1] * th).astype(int), 0, th - 1)
    colour[got] = texture[tv, tu]
    flat = face[on_face]
    flat[behind_mask] = colour[behind_mask]
    face = face.copy()
    face[on_face] = flat
    Image.fromarray(np.clip(face * 255 + 0.5, 0, 255).astype(np.uint8), "RGB").save(SECRETS / f"{a.id}_face.png")
    print(f"Wrote {SECRETS / f'{a.id}_face.png'} ({int(behind_mask.sum())} texels baked)")

    # Both sides of the sheet: the outside wound counter-clockwise (as the game's heads are,
    # seen from outside), then the inside the other way with its normals turned.
    outward = np.cross(pos[tris[:, 1]] - pos[tris[:, 0]], pos[tris[:, 2]] - pos[tris[:, 0]])
    face_n = nrm[tris].mean(1)
    flip = (outward * face_n).sum(1) < 0
    outer = np.where(flip[:, None], tris[:, [0, 2, 1]], tris)
    nv = len(pos)
    verts = np.r_[np.c_[pos, nrm, uv], np.c_[pos, -nrm, uv]].astype(np.float32)
    all_tris = np.r_[outer, outer[:, [0, 2, 1]] + nv].astype(np.uint32)
    out = SECRETS / f"{a.id}_mask_model.bin"
    with open(out, "wb") as f:
        f.write(b"MSK1" + struct.pack("<II", len(verts), len(all_tris)))
        f.write(verts.astype("<f4").tobytes())
        f.write(all_tris.astype("<u4").tobytes())
    print(f"Wrote {out} ({len(verts)} vertices, {len(all_tris)} triangles)")


if __name__ == "__main__":
    main()
