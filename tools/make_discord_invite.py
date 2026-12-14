#!/usr/bin/env python3
"""Draws docs/images/discord-invite.png: the Rich Presence Invite Image (Cover Image) in Discord's
Developer Portal for the "3 on 3 NHL Arcade" application.

Discord shows it as the banner on chat invites; the portal takes exactly 1024 x 576 (16:9), PNG,
JPG or WEBP, under 10 MB. The logo (docs/images/discord-logo.png) sits in the middle, and its
blue burst of rays and halftone dots is carried out to the sides so the square logo fills the
wide banner. Drawn at 2x and scaled down; no randomness, so the same image every run.
Needs Pillow and NumPy. Run from anywhere: python tools/make_discord_invite.py
"""
import math
import os

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LOGO = os.path.join(ROOT, "docs", "images", "discord-logo.png")
OUT = os.path.join(ROOT, "docs", "images", "discord-invite.png")

W, H = 2048, 1152
CX, CY = 1024, 560          # the burst's centre: where the logo's star sits
LS = 1240                   # the logo's size on the canvas
STAR = (512, 470)           # the star's centre in the 1024 px logo
YY, XX = np.mgrid[0:H, 0:W].astype(np.float32)


def col(rgb):
    return np.array(rgb, np.float32) / 255.0


def smoothstep(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0, 1)
    return t * t * (3 - 2 * t)


def background():
    # the logo's blues: bright behind the star, deep navy at the edges
    d = np.sqrt(((XX - CX) / 1250) ** 2 + ((YY - CY) / 900) ** 2)
    stops = [(0.0, (110, 190, 252)), (0.35, (35, 125, 228)), (0.7, (8, 62, 165)), (1.2, (2, 20, 84))]
    img = np.zeros((H, W, 3), np.float32)
    for c in range(3):
        img[..., c] = np.interp(d, [s[0] for s in stops], [s[1][c] / 255 for s in stops])

    # rays: alternating light wedges turning around the centre
    ang = np.arctan2(YY - CY, XX - CX)
    rays = (np.sin(ang * 14 + 0.35) > 0.25).astype(np.float32)
    rays = np.asarray(Image.fromarray((rays * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(3)),
                      np.float32) / 255
    img += rays[..., None] * col((140, 205, 255)) * (0.16 * np.clip(1.1 - d * 0.6, 0.3, 1))[..., None]

    # halftone dots, biggest in a ring around the star
    dots = Image.new("L", (W, H), 0)
    dd = ImageDraw.Draw(dots)
    step = 26
    for y in range(step // 2, H, step):
        for x in range(step // 2 + (step // 2 if (y // step) % 2 else 0), W, step):
            r = math.hypot((x - CX) / 1250, (y - CY) / 900)
            size = 7.5 * math.exp(-((r - 0.55) / 0.32) ** 2)
            if size > 0.8:
                dd.ellipse((x - size, y - size, x + size, y + size), fill=255)
    img += (np.asarray(dots, np.float32) / 255)[..., None] * col((150, 210, 255)) * 0.22

    # a soft white glow behind the logo
    glow = np.clip(1 - np.sqrt(((XX - CX) / 520) ** 2 + ((YY - CY) / 420) ** 2), 0, 1) ** 2
    img += glow[..., None] * col((200, 235, 255)) * 0.35
    return img


def star_shape(cx, cy, r_out, r_in, rot=-math.pi / 2):
    pts = []
    for i in range(10):
        r = r_out if i % 2 == 0 else r_in
        a = rot + i * math.pi / 5
        pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    return pts


def side_stars(img):
    # small stars low on each side, like the ones in the logo's corners
    for cx, cy, r in ((250, 900, 120), (1798, 900, 120), (150, 330, 60), (1898, 330, 60)):
        m = Image.new("L", (W, H), 0)
        ImageDraw.Draw(m).polygon(star_shape(cx, cy, r, r * 0.45), fill=255)
        edge = np.asarray(m.filter(ImageFilter.GaussianBlur(10)), np.float32) / 255
        fill = np.asarray(m.filter(ImageFilter.GaussianBlur(1)), np.float32) / 255
        img = img + edge[..., None] * col((120, 200, 255)) * 0.5
        img = img * (1 - fill[..., None]) + fill[..., None] * col((150, 215, 255))
    return img


def logo(img):
    k = LS / 1024
    x0, y0 = int(CX - STAR[0] * k), int(CY - STAR[1] * k)
    src = Image.open(LOGO).convert("RGB").resize((LS, LS), Image.Resampling.LANCZOS)
    fg = np.zeros_like(img)
    sx0, sy0 = max(0, -x0), max(0, -y0)
    dx0, dy0 = max(0, x0), max(0, y0)
    w, h = min(LS - sx0, W - dx0), min(LS - sy0, H - dy0)
    fg[dy0:dy0 + h, dx0:dx0 + w] = np.asarray(src, np.float32)[sy0:sy0 + h, sx0:sx0 + w] / 255
    # solid over the star and title, fading out before the square's own edges
    r = 615
    d = np.sqrt(((XX - CX) / r) ** 2 + ((YY - CY) / r) ** 2)
    a = (1 - smoothstep(0.78, 1.0, d))[..., None]
    return img * (1 - a) + fg * a


def finish(img):
    v = np.clip(1 - np.sqrt(((XX - CX) / 1500) ** 2 + ((YY - CY) / 1000) ** 2), 0, 1)
    img = img * (0.55 + 0.45 * v ** 0.6)[..., None]
    return Image.fromarray((np.clip(img, 0, 1) * 255 + 0.5).astype(np.uint8))


def main():
    img = background()
    img = side_stars(img)
    img = logo(img)
    finish(img).resize((1024, 576), Image.Resampling.LANCZOS).save(OUT, optimize=True)
    print("wrote", OUT, os.path.getsize(OUT), "bytes")


if __name__ == "__main__":
    main()
