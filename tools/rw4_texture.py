#!/usr/bin/env python3
"""rw4_texture.py - read and write the game's RenderWare 4 (RW4) textures:
player faces (rendering/player/head_<id>_0_0_0_cm.rx2), hair
(hair_<id>_cm.rx2) and the shared player_common maps.

  info    FILE.rx2                    format, size and mip layout
  decode  FILE.rx2 OUT.png [--level N] [--sheet]
  encode  FILE.rx2 IN.png OUT.rx2     IN.png replaces the image; every mip
                                      level is rebuilt from it
  get     NAME OUT.rx2 [--big PATH]   copy an entry out of data0.big
  put     NAME IN.rx2 [--game DIR]    replace an entry in the game's data0.big
                                      (backup: data0.big.faces / .bh.faces)

NAME is an archive path such as rendering/player/head_1082_0_0_0_cm.rx2.

Layout (worked out from the files, matches every player texture): a 4 KB
RW4 header holding a Xenos texture fetch constant, then the base level,
then the mips at the fetch constant's mip address. Data is tiled in 32x32
block macro tiles with every 16-bit word byte-swapped (endian mode 1).
Mips 1.. each get their own 32x32-block aligned, 4 KB aligned slot until
the shorter side reaches 16 texels; that level and all smaller ones share
one "packed" tile.

Needs numpy and Pillow (pip install numpy pillow).
"""
from __future__ import annotations

import argparse
import os
import shutil
import struct
import sys
from dataclasses import dataclass

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
DEFAULT_GAME = os.path.join(REPO, "game", "extracted")

DXT1, DXT3, DXT5 = 0x12, 0x13, 0x14
BLOCK_BYTES = {DXT1: 8, DXT3: 16, DXT5: 16}
FORMAT_NAMES = {DXT1: "DXT1", DXT3: "DXT3", DXT5: "DXT5"}
HEADER = 0x1000


def log2_ceil(v):
    return max(0, (v - 1).bit_length())


@dataclass
class Texture:
    data: bytes
    fetch: int  # file offset of the 6-dword fetch constant
    fmt: int
    width: int
    height: int
    mip_max: int
    packed: bool
    mip_address: int  # bytes, relative to the base level

    @property
    def bpb(self):
        return BLOCK_BYTES[self.fmt]

    def level_size(self, level):
        return (max(1, (1 << log2_ceil(self.width)) >> level) if level else self.width,
                max(1, (1 << log2_ceil(self.height)) >> level) if level else self.height)

    def packed_base(self):
        log2_size = min(log2_ceil(self.width), log2_ceil(self.height))
        return max(0, log2_size - 4)

    def storage(self, level):
        """Bytes reserved for a level's own slot (blocks aligned to 32, then 4 KB)."""
        w, h = self.level_size(level)
        wb, hb = (w + 3) // 4, (h + 3) // 4
        size = ((wb + 31) & ~31) * ((hb + 31) & ~31) * self.bpb
        return (size + 4095) & ~4095

    def layout(self):
        """[(level, width, height, byte offset of its slot, block x, block y, slot pitch in blocks)]"""
        out = []
        offset = 0
        pb = self.packed_base() if self.packed else 99
        tail = None
        for level in range(self.mip_max + 1):
            w, h = self.level_size(level)
            if level == 0:
                out.append((0, w, h, 0, 0, 0, ((w + 3) // 4 + 31) & ~31))
                offset = self.mip_address
                continue
            if level < pb or not self.packed:
                out.append((level, w, h, offset, 0, 0, (((w + 3) // 4) + 31) & ~31))
                offset += self.storage(level)
                continue
            if tail is None:
                tail = offset
                lw, lh = self.level_size(pb)
                tail_pitch = (((lw + 3) // 4) + 31) & ~31
            x, y = packed_offset(self.width, self.height, level - pb, pb)
            out.append((level, w, h, tail, x // 4, y // 4, tail_pitch))
        return out

    def total_bytes(self):
        """Bytes after the header: the base level, then every mip slot."""
        lay = self.layout()
        if len(lay) == 1:
            return self.storage(0)
        last_slot = max(e[3] for e in lay)
        last_level = min(e[0] for e in lay if e[3] == last_slot)
        return last_slot + self.storage(last_level)


def packed_offset(width, height, packed_mip, packed_base):
    """Texel offset of a level inside the packed mip tile (as Xenia computes it)."""
    lw, lh = log2_ceil(width), log2_ceil(height)
    if packed_mip < 3:
        return (0, 16 >> packed_mip) if lw > lh else (16 >> packed_mip, 0)
    if lw > lh:
        return ((1 << (lw - packed_base)) >> (packed_mip - 2), 0)
    return (0, (1 << (lh - packed_base)) >> (packed_mip - 2))


def parse(data: bytes) -> Texture:
    for o in range(0, min(len(data), HEADER) - 24, 4):
        w = struct.unpack_from(">6I", data, o)
        fmt = w[1] & 0x3F
        if (w[0] & 3) != 2 or fmt not in BLOCK_BYTES or not (w[0] >> 31):
            continue
        width, height = (w[2] & 0x1FFF) + 1, ((w[2] >> 13) & 0x1FFF) + 1
        if width < 4 or height < 4 or (w[1] >> 6) & 3 != 1:
            continue
        tex = Texture(data, o, fmt, width, height, (w[4] >> 6) & 0xF, bool((w[5] >> 11) & 1),
                      (w[5] >> 12) * 4096)
        if HEADER + tex.total_bytes() == len(data):
            return tex
    raise ValueError("no Xenos DXT texture with a matching size found in this RW4 file")


# --- tiling ------------------------------------------------------------------

def tiled_index(x, y, pitch_blocks, bpb):
    """Block index (in units of bpb bytes) of block (x, y); numpy arrays welcome."""
    log_bpp = 3 if bpb == 8 else 4
    aligned = (pitch_blocks + 31) & ~31
    macro = ((x >> 5) + (y >> 5) * (aligned >> 5)) << (log_bpp + 7)
    micro = ((x & 7) + ((y & 0xE) << 2)) << log_bpp
    off = macro + ((micro & ~0xF) << 1) + (micro & 0xF) + ((y & 1) << 4)
    return (((off & ~0x1FF) << 3) + ((y & 16) << 7) + ((off & 0x1C0) << 2)
            + (((((y & 8) >> 2) + (x >> 3)) & 3) << 6) + (off & 0x3F)) >> log_bpp


def _swap16(a):
    return a.reshape(-1, 2)[:, ::-1].reshape(a.shape)


# --- DXT decode ----------------------------------------------------------------

def _565(c):
    c = c.astype(np.int32)
    return np.stack([(c >> 11) * 255 // 31, ((c >> 5) & 63) * 255 // 63, (c & 31) * 255 // 31], -1)


def decode_blocks(blocks, fmt):
    """blocks: (N, bpb) uint8 little-endian -> (N, 16, 4) uint8."""
    n = len(blocks)
    color = blocks[:, -8:]
    c0 = color[:, 0].astype(np.int32) | (color[:, 1].astype(np.int32) << 8)
    c1 = color[:, 2].astype(np.int32) | (color[:, 3].astype(np.int32) << 8)
    p0, p1 = _565(c0), _565(c1)
    four = (c0 > c1) | (fmt != DXT1)
    pal = np.empty((n, 4, 3), np.int32)
    pal[:, 0], pal[:, 1] = p0, p1
    pal[:, 2] = np.where(four[:, None], (2 * p0 + p1) // 3, (p0 + p1) // 2)
    pal[:, 3] = np.where(four[:, None], (p0 + 2 * p1) // 3, 0)
    bits = color[:, 4:8].astype(np.uint32)
    bits = bits[:, 0] | (bits[:, 1] << 8) | (bits[:, 2] << 16) | (bits[:, 3] << 24)
    idx = (bits[:, None] >> (2 * np.arange(16, dtype=np.uint32))) & 3
    rgb = np.take_along_axis(pal, idx[:, :, None].astype(np.int64).repeat(3, 2), 1)
    alpha = np.full((n, 16), 255, np.int32)
    if fmt == DXT1:
        alpha = np.where((~four)[:, None] & (idx == 3), 0, 255)
    elif fmt == DXT3:
        a = blocks[:, :8]
        nib = np.stack([a & 0xF, a >> 4], -1).reshape(n, 16).astype(np.int32)
        alpha = nib * 17
    elif fmt == DXT5:
        a0, a1 = blocks[:, 0].astype(np.int32), blocks[:, 1].astype(np.int32)
        k = np.arange(1, 7)
        eight = a0 > a1
        apal = np.zeros((n, 8), np.int32)
        apal[:, 0], apal[:, 1] = a0, a1
        apal[:, 2:8] = np.where(eight[:, None], ((7 - k) * a0[:, None] + k * a1[:, None]) // 7, 0)
        k5 = np.arange(1, 5)
        five = ((5 - k5) * a0[:, None] + k5 * a1[:, None]) // 5
        apal[:, 2:6] = np.where(eight[:, None], apal[:, 2:6], five)
        apal[:, 6:8] = np.where(eight[:, None], apal[:, 6:8], np.array([0, 255]))
        ab = np.zeros(n, np.uint64)
        for j in range(6):
            ab |= blocks[:, 2 + j].astype(np.uint64) << np.uint64(8 * j)
        aidx = (ab[:, None] >> (3 * np.arange(16, dtype=np.uint64))) & np.uint64(7)
        alpha = np.take_along_axis(apal, aidx.astype(np.int64), 1)
    return np.concatenate([rgb, alpha[:, :, None]], -1).astype(np.uint8)


def decode_level(tex: Texture, entry):
    level, w, h, offset, bx0, by0, pitch = entry
    wb, hb = (w + 3) // 4, (h + 3) // 4
    by, bx = np.mgrid[0:hb, 0:wb]
    idx = tiled_index(bx + bx0, by + by0, pitch, tex.bpb).ravel()
    raw = np.frombuffer(tex.data, np.uint8, offset=HEADER + offset,
                        count=len(tex.data) - HEADER - offset)
    blocks = np.stack([raw[i * tex.bpb:(i + 1) * tex.bpb] for i in idx]) if False else \
        raw[(idx[:, None] * tex.bpb + np.arange(tex.bpb))]
    blocks = _swap16(blocks.copy())
    px = decode_blocks(blocks, tex.fmt).reshape(hb, wb, 4, 4, 4)
    img = px.transpose(0, 2, 1, 3, 4).reshape(hb * 4, wb * 4, 4)
    return img[:h, :w]


# --- DXT encode ----------------------------------------------------------------

def _to565(rgb):
    rgb = rgb.astype(np.int32)
    return (((rgb[..., 0] * 31 + 127) // 255) << 11) | (((rgb[..., 1] * 63 + 127) // 255) << 5) \
        | ((rgb[..., 2] * 31 + 127) // 255)


def encode_blocks(px, fmt):
    """px: (N, 16, 4) uint8 -> (N, bpb) uint8 little-endian."""
    n = len(px)
    rgb = px[:, :, :3].astype(np.float32)
    alpha = px[:, :, 3].astype(np.int32)
    # Principal axis per block (a few power iterations), endpoints from projections.
    mean = rgb.mean(1, keepdims=True)
    centered = rgb - mean
    cov = np.einsum("nki,nkj->nij", centered, centered)
    axis = np.ones((n, 3), np.float32)
    for _ in range(6):
        axis = np.einsum("nij,nj->ni", cov, axis)
        norm = np.linalg.norm(axis, axis=1, keepdims=True)
        axis = np.where(norm > 1e-6, axis / np.maximum(norm, 1e-6), np.array([0.577, 0.577, 0.577]))
    proj = np.einsum("nki,ni->nk", centered, axis)
    lo = mean[:, 0] + axis * proj.min(1, keepdims=True)
    hi = mean[:, 0] + axis * proj.max(1, keepdims=True)
    lo, hi = np.clip(np.rint(lo), 0, 255), np.clip(np.rint(hi), 0, 255)
    c0, c1 = _to565(hi), _to565(lo)
    swap = c0 < c1
    c0, c1 = np.where(swap, c1, c0), np.where(swap, c0, c1)
    # DXT1 with c0 == c1 is 3-colour mode; nudge so 4-colour mode is used.
    same = c0 == c1
    c0 = np.where(same & (c0 < 0xFFFF), c0 + 1, c0)
    c1 = np.where(same & (c0 == 0xFFFF) & (c1 == 0xFFFF), 0xFFFE, c1)
    p0, p1 = _565(c0), _565(c1)
    pal = np.stack([p0, p1, (2 * p0 + p1) // 3, (p0 + 2 * p1) // 3], 1).astype(np.float32)
    dist = ((rgb[:, :, None, :] - pal[:, None, :, :]) ** 2).sum(-1)
    idx = dist.argmin(-1).astype(np.uint32)
    if fmt == DXT1:
        # Transparent texels: 3-colour mode with index 3 (only if the block has any).
        clear = alpha < 128
        has = clear.any(1)
        if has.any():
            c0h, c1h = np.minimum(c0, c1), np.maximum(c0, c1)
            pp0, pp1 = _565(c0h), _565(c1h)
            pal3 = np.stack([pp0, pp1, (pp0 + pp1) // 2], 1).astype(np.float32)
            d3 = ((rgb[:, :, None, :] - pal3[:, None, :, :]) ** 2).sum(-1).argmin(-1).astype(np.uint32)
            d3 = np.where(clear, 3, d3)
            c0 = np.where(has, c0h, c0)
            c1 = np.where(has, c1h, c1)
            idx = np.where(has[:, None], d3, idx)
    bits = (idx << (2 * np.arange(16, dtype=np.uint32))).sum(1, dtype=np.uint64).astype(np.uint32)
    color = np.stack([c0 & 0xFF, c0 >> 8, c1 & 0xFF, c1 >> 8,
                      bits & 0xFF, (bits >> 8) & 0xFF, (bits >> 16) & 0xFF, bits >> 24], 1)
    color = color.astype(np.uint8)
    if fmt == DXT1:
        return color
    if fmt == DXT3:
        nib = np.clip((alpha + 8) // 17, 0, 15).astype(np.uint8).reshape(n, 8, 2)
        return np.concatenate([nib[:, :, 0] | (nib[:, :, 1] << 4), color], 1)
    # DXT5: 8-value ramp between min and max alpha.
    a0, a1 = alpha.max(1), alpha.min(1)
    k = np.arange(1, 7)
    ramp = np.concatenate([a0[:, None], a1[:, None],
                           ((7 - k) * a0[:, None] + k * a1[:, None]) // 7], 1)
    aidx = np.abs(alpha[:, :, None] - ramp[:, None, :]).argmin(-1).astype(np.uint64)
    aidx = np.where((a0 == a1)[:, None], 0, aidx).astype(np.uint64)
    ab = (aidx << (3 * np.arange(16, dtype=np.uint64))).sum(1, dtype=np.uint64)
    abytes = np.stack([(ab >> np.uint64(8 * j)) & np.uint64(0xFF) for j in range(6)], 1).astype(np.uint8)
    return np.concatenate([a0[:, None].astype(np.uint8), a1[:, None].astype(np.uint8), abytes, color], 1)


def downsample(img):
    h, w = img.shape[:2]
    nh, nw = max(1, h // 2), max(1, w // 2)
    f = img.astype(np.float32)
    if h > 1 and w > 1:
        f = (f[0::2, 0::2] + f[1::2, 0::2] + f[0::2, 1::2] + f[1::2, 1::2]) / 4
    elif h > 1:
        f = (f[0::2] + f[1::2]) / 2
    elif w > 1:
        f = (f[:, 0::2] + f[:, 1::2]) / 2
    return np.clip(np.rint(f), 0, 255).astype(np.uint8).reshape(nh, nw, 4)


def encode(tex: Texture, rgba: np.ndarray) -> bytes:
    """Replace every level of tex with rgba (H x W x 4, any size; resized to fit)."""
    if rgba.shape[:2] != (tex.height, tex.width):
        rgba = np.asarray(Image.fromarray(rgba, "RGBA").resize((tex.width, tex.height),
                                                                 Image.LANCZOS))
    out = bytearray(tex.data)
    level_img = rgba
    for entry in tex.layout():
        level, w, h, offset, bx0, by0, pitch = entry
        if level:
            level_img = downsample(level_img)
        wb, hb = (w + 3) // 4, (h + 3) // 4
        pad = np.zeros((hb * 4, wb * 4, 4), np.uint8)
        pad[:h, :w] = level_img[:h, :w]
        if h < hb * 4:
            pad[h:, :w] = level_img[h - 1:h, :w]
        if w < wb * 4:
            pad[:, w:] = pad[:, w - 1:w]
        px = pad.reshape(hb, 4, wb, 4, 4).transpose(0, 2, 1, 3, 4).reshape(-1, 16, 4)
        blocks = _swap16(encode_blocks(px, tex.fmt))
        by, bx = np.mgrid[0:hb, 0:wb]
        idx = tiled_index(bx + bx0, by + by0, pitch, tex.bpb).ravel()
        base = HEADER + offset
        view = np.frombuffer(out, np.uint8)
        dest = base + idx[:, None] * tex.bpb + np.arange(tex.bpb)
        view[dest] = blocks
    return bytes(out)


# --- archive helpers -------------------------------------------------------------

def _archive_mod():
    sys.path.insert(0, HERE)
    import roster_apply  # noqa: E402
    return roster_apply


def get_entry(big_path, name):
    ra = _archive_mod()
    head, tail = os.path.split(big_path)
    bh_path = os.path.join(head, tail.replace("data0.big", "data0.bh"))
    archive = ra.Archive(bytearray(open(big_path, "rb").read()), open(bh_path, "rb").read())
    return archive.read(name)


def put_entries(game_dir, items):
    """items: {archive name: bytes}. Writes data0.big/.bh; first run keeps a backup."""
    ra = _archive_mod()
    big_path, bh_path = os.path.join(game_dir, "data0.big"), os.path.join(game_dir, "data0.bh")
    for p in (big_path, bh_path):
        if not os.path.exists(p + ".faces"):
            shutil.copy2(p, p + ".faces")
    archive = ra.Archive(bytearray(open(big_path, "rb").read()), open(bh_path, "rb").read())
    for name, data in items.items():
        if name not in archive.index:
            raise SystemExit(f"{name} is not in data0.big")
        archive.put(name, data, unpacked=0)
    big, bh = archive.save()
    open(big_path, "wb").write(big)
    open(bh_path, "wb").write(bh)


# --- CLI ---------------------------------------------------------------------------

def load(path):
    return parse(open(path, "rb").read())


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("info"); p.add_argument("file")
    p = sub.add_parser("decode"); p.add_argument("file"); p.add_argument("out")
    p.add_argument("--level", type=int, default=0); p.add_argument("--sheet", action="store_true")
    p = sub.add_parser("encode"); p.add_argument("file"); p.add_argument("image"); p.add_argument("out")
    p = sub.add_parser("get"); p.add_argument("name"); p.add_argument("out")
    p.add_argument("--big", default=os.path.join(DEFAULT_GAME, "data0.big.orig"))
    p = sub.add_parser("put"); p.add_argument("name"); p.add_argument("file")
    p.add_argument("--game", default=DEFAULT_GAME)
    a = ap.parse_args()

    if a.cmd == "info":
        t = load(a.file)
        print(f"{FORMAT_NAMES[t.fmt]} {t.width}x{t.height}, mips 0-{t.mip_max}, "
              f"packed={t.packed}, mip address {t.mip_address:#x}")
        for e in t.layout():
            print(f"  level {e[0]:2} {e[1]:4}x{e[2]:<4} slot {e[3]:#08x} block ({e[4]},{e[5]})")
    elif a.cmd == "decode":
        t = load(a.file)
        lay = t.layout()
        if a.sheet:
            imgs = [decode_level(t, e) for e in lay]
            w = sum(i.shape[1] for i in imgs)
            sheet = np.zeros((imgs[0].shape[0], w, 4), np.uint8)
            x = 0
            for i in imgs:
                sheet[:i.shape[0], x:x + i.shape[1]] = i
                x += i.shape[1]
            Image.fromarray(sheet, "RGBA").save(a.out)
        else:
            Image.fromarray(decode_level(t, lay[a.level]), "RGBA").save(a.out)
    elif a.cmd == "encode":
        t = load(a.file)
        rgba = np.asarray(Image.open(a.image).convert("RGBA"))
        open(a.out, "wb").write(encode(t, rgba))
    elif a.cmd == "get":
        open(a.out, "wb").write(get_entry(a.big, a.name))
    elif a.cmd == "put":
        data = open(a.file, "rb").read()
        parse(data)
        put_entries(a.game, {a.name: data})
        print(f"replaced {a.name}")


if __name__ == "__main__":
    main()
