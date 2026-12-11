#!/usr/bin/env python3
"""head_preview.py - renders a player head with a face texture, without starting the game.

Draws the head, eye, mouth and hair meshes from your own data0.big with a face PNG and the
head's own hair texture (or a hair PNG), from a few angles side by side. Use it to check a
painted face (tools/paint_secret_faces.py) on its 3D head before the loader applies it.

Usage:
  head_preview.py kc                         a secret player from roster/roster.json: its
                                             "head", "face" and "hair"
  head_preview.py "Vincent Lecavalier" --face my_face.png
  head_preview.py 513 --face my_face.png --hair my_hair.png --out preview.png

Options: --views 0,30,75 (degrees, 90 = profile), --pitch DEG (camera above the head, as in
a match), --size PX, --game DIR (default game/extracted).

Lighting is flat and the eyes are a stand-in; the game adds its own normal and specular maps.
Needs numpy and Pillow; reads the archive with roster_apply.py, the player table with
ea_tdb.py and textures with rw4_texture.py from this folder.
"""
from __future__ import annotations

import argparse
import json
import re
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import ea_tdb  # noqa: E402
import roster_apply  # noqa: E402
import rw4_texture  # noqa: E402

REPO = HERE.parent
FLOAT3, USHORT2N = 0x2A23B9, 0x2C2059
SECTION_VERTEX_DESC, SECTION_MESH, SECTION_BLOB = 0x20004, 0x20009, 0x10031


# --- RW4 models ---------------------------------------------------------------------------

def sections(d: bytes):
    count = struct.unpack_from(">I", d, 0x20)[0]
    table = struct.unpack_from(">I", d, 0x30)[0]
    body = struct.unpack_from(">I", d, 0x44)[0]
    out = []
    for i in range(count):
        off, _, size, _, _, typ = struct.unpack_from(">6I", d, table + 24 * i)
        out.append((typ, off + (body if typ == SECTION_BLOB else 0), size))
    return out


def load_meshes(d: bytes):
    """The meshes of an RW4 model: name, positions, UVs and triangles (from strips)."""
    secs = sections(d)
    vdesc = next(s for s in secs if s[0] == SECTION_VERTEX_DESC)
    words = struct.unpack_from(">%dI" % (vdesc[2] // 4), d, vdesc[1])
    elems = [(words[i], words[i + 1], words[i + 2] >> 16) for i in range(4, len(words) - 2, 3)]
    pos_off = next(o for o, t, u in elems if t == FLOAT3 and u == 0)
    uv_off = next(o for o, t, u in elems if t == USHORT2N and u == 5)
    names = [m.decode() for m in re.findall(rb"geo_(\w+?)Shape\.VertexBuffer", d)]
    meshes = []
    for typ, off, _ in secs:
        if typ != SECTION_MESH:
            continue
        _, vcount, _, icount, ib_sec, vb_sec = struct.unpack_from(">6I", d, off)
        stride = struct.unpack_from(">I", d, secs[vb_sec][1] + 32)[0] >> 16
        vblob = secs[vb_sec - 1]
        iblob = secs[struct.unpack_from(">I", d, secs[ib_sec][1] + 24)[0]]
        raw = np.frombuffer(d, np.uint8, vcount * stride, vblob[1]).reshape(vcount, stride)
        pos = raw[:, pos_off:pos_off + 12].copy().view(">f4").astype(np.float32).reshape(-1, 3)
        uv = raw[:, uv_off:uv_off + 4].copy().view(">u2").astype(np.float32).reshape(-1, 2) / 65535
        tris, run = [], []
        for i in np.frombuffer(d, ">u2", icount, iblob[1]).astype(np.int64):
            if i == 0xFFFF:
                run = []
                continue
            run.append(i)
            if len(run) >= 3:
                a, b, c = run[-3:]
                if a != b and b != c and a != c:
                    tris.append((a, b, c) if len(run) % 2 else (b, a, c))
        name = names[len(meshes)] if len(meshes) < len(names) else f"mesh{len(meshes)}"
        meshes.append({"name": name, "pos": pos, "uv": uv, "tris": np.array(tris, np.int64)})
    return meshes


# --- rendering ----------------------------------------------------------------------------

def stand_in_eye():
    s = 128
    y, x = np.mgrid[0:s, 0:s] / (s - 1)
    r = np.hypot(x - 0.5, y - 0.5)
    img = np.ones((s, s, 4), np.float32) * [0.93, 0.92, 0.9, 1]
    img[r < 0.22] = [0.35, 0.22, 0.12, 1]
    img[r < 0.09] = [0.03, 0.03, 0.03, 1]
    return img


def render(parts, yaw, pitch=0.0, size=420):
    """parts: [(mesh, RGBA float texture or an RGB tuple)]; a software z-buffer render."""
    allpos = np.concatenate([m["pos"] for m, _ in parts])
    centre = (allpos.max(0) + allpos.min(0)) / 2
    extent = (allpos.max(0) - allpos.min(0)).max() * 0.56
    a, b = np.radians(yaw), np.radians(pitch)
    ry = np.array([[np.cos(a), 0, np.sin(a)], [0, 1, 0], [-np.sin(a), 0, np.cos(a)]])
    rx = np.array([[1, 0, 0], [0, np.cos(b), -np.sin(b)], [0, np.sin(b), np.cos(b)]])
    rot = rx @ ry
    light = np.array([0.3, 0.4, 1.0]) / np.linalg.norm([0.3, 0.4, 1.0])
    zbuf = np.full((size, size), -np.inf)
    img = np.zeros((size, size, 3), np.float32) + 0.16
    for mesh, texture in parts:
        p = (mesh["pos"] - centre) @ rot.T
        sx = (p[:, 0] / extent * 0.5 + 0.5) * size
        sy = (0.5 - p[:, 1] / extent * 0.5) * size
        uv = mesh["uv"]
        for i0, i1, i2 in mesh["tris"]:
            x, y = sx[[i0, i1, i2]], sy[[i0, i1, i2]]
            n = np.cross(p[i1] - p[i0], p[i2] - p[i0])
            nn = np.linalg.norm(n)
            x0, x1 = int(max(0, np.floor(x.min()))), int(min(size - 1, np.ceil(x.max())))
            y0, y1 = int(max(0, np.floor(y.min()))), int(min(size - 1, np.ceil(y.max())))
            den = (y[1] - y[2]) * (x[0] - x[2]) + (x[2] - x[1]) * (y[0] - y[2])
            if nn == 0 or x0 > x1 or y0 > y1 or abs(den) < 1e-9:
                continue
            gy, gx = np.mgrid[y0:y1 + 1, x0:x1 + 1] + 0.5
            w0 = ((y[1] - y[2]) * (gx - x[2]) + (x[2] - x[1]) * (gy - y[2])) / den
            w1 = ((y[2] - y[0]) * (gx - x[2]) + (x[0] - x[2]) * (gy - y[2])) / den
            w2 = 1 - w0 - w1
            inside = (w0 >= -1e-4) & (w1 >= -1e-4) & (w2 >= -1e-4)
            z = w0 * p[i0, 2] + w1 * p[i1, 2] + w2 * p[i2, 2]
            sub = zbuf[y0:y1 + 1, x0:x1 + 1]
            vis = inside & (z > sub)
            if not vis.any():
                continue
            shade = 0.35 + 0.65 * abs(float(n / nn @ light))
            if isinstance(texture, np.ndarray):
                u = w0 * uv[i0, 0] + w1 * uv[i1, 0] + w2 * uv[i2, 0]
                v = w0 * uv[i0, 1] + w1 * uv[i1, 1] + w2 * uv[i2, 1]
                th, tw = texture.shape[:2]
                col = texture[np.clip((v * th).astype(int), 0, th - 1),
                              np.clip((u * tw).astype(int), 0, tw - 1)]
                vis &= col[..., 3] > 0.5
                rgb = col[..., :3]
            else:
                rgb = np.broadcast_to(np.array(texture, np.float32), sub.shape + (3,))
            sub[vis] = z[vis]
            img[y0:y1 + 1, x0:x1 + 1][vis] = rgb[vis] * shade
    return np.clip(img * 255, 0, 255).astype(np.uint8)


# --- inputs -------------------------------------------------------------------------------

def norm(name):
    return re.sub(r"[^a-z]", "", name.lower())


def face_id(head, game: Path):
    """A face id from a number or an arcade star's name."""
    if str(head).isdigit():
        return int(head)
    db_path = game / "db" / "nhlng.db.orig"
    if not db_path.exists():
        db_path = game / "db" / "nhlng.db"
    table = ea_tdb.Database.load(str(db_path))["cPbu"]
    want = norm(str(head))
    for row in table.rows():
        if norm(f"{row['PedH']} {row['RMbQ']}") == want:
            return int(row["DaPp"])
    raise SystemExit(f"no player named {head} in {db_path}")


def secret(sid, roster: Path):
    data = json.loads(roster.read_text(encoding="utf-8"))
    for s in data.get("secret_players", []):
        if s.get("id") == sid:
            return s
    return None


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("head", help="a secret player's id, an arcade star's name or a face id")
    ap.add_argument("--face", help="face texture PNG (default: the head's own)")
    ap.add_argument("--hair", help="hair texture PNG (default: the head's own)")
    ap.add_argument("--out", default="head_preview.png")
    ap.add_argument("--views", default="0,30,75")
    ap.add_argument("--pitch", type=float, default=0.0)
    ap.add_argument("--size", type=int, default=420)
    ap.add_argument("--game", default=str(REPO / "game" / "extracted"))
    ap.add_argument("--roster", default=str(REPO / "roster" / "roster.json"))
    a = ap.parse_args()

    game, roster = Path(a.game), Path(a.roster)
    head, face, hair = a.head, a.face, a.hair
    s = secret(a.head, roster)
    if s is not None:
        head = s.get("head") or s.get("swaps_with_original")
        face = face or (str(roster.parent / s["face"]) if s.get("face") else None)
        hair = hair or (str(roster.parent / s["hair"]) if s.get("hair") else None)
        face = face if face and Path(face).exists() else None
        hair = hair if hair and Path(hair).exists() else None
    fid = face_id(head, game)

    big = game / "data0.big.orig"
    if not big.exists():
        big = game / "data0.big"
    bh = big.with_suffix(".bh") if big.suffix == ".big" else Path(str(big).replace(".big", ".bh"))
    archive = roster_apply.Archive(bytearray(big.read_bytes()), bh.read_bytes())

    def entry(name):
        return archive.read(name) if name in archive.index else None

    def texture(name, png):
        if png:
            return np.asarray(Image.open(png).convert("RGBA"), np.float32) / 255
        data = entry(name)
        if data is None:
            return None
        t = rw4_texture.parse(data)
        return rw4_texture.decode_level(t, t.layout()[0]).astype(np.float32) / 255

    model = entry(f"rendering/player/head_{fid}.rx2")
    if model is None:
        raise SystemExit(f"face id {fid} has no head of its own (it uses a generic head)")
    face_tex = texture(f"rendering/player/head_{fid}_0_0_0_cm.rx2", face)
    eye = stand_in_eye()
    parts = []
    for m in load_meshes(model):
        if "eye" in m["name"]:
            parts.append((m, eye))
        elif "mouth" in m["name"]:
            parts.append((m, (0.35, 0.08, 0.08)))
        else:
            parts.append((m, face_tex))
    hair_model = entry(f"rendering/player/hair_{fid}_0_0_0.rx2")
    hair_tex = texture(f"rendering/player/hair_{fid}_cm.rx2", hair)
    if hair_model is not None:
        for m in load_meshes(hair_model):
            parts.append((m, hair_tex if hair_tex is not None else (0.15, 0.1, 0.07)))

    views = [render(parts, float(v), a.pitch, a.size) for v in a.views.split(",")]
    Image.fromarray(np.concatenate(views, 1)).save(a.out)
    print(f"head {fid}{' with ' + Path(face).name if face else ''} -> {a.out}")


if __name__ == "__main__":
    main()
