#!/usr/bin/env python3
"""Builds the web app's pedal picture from images/pedal_webapp.png (needs Pillow and numpy).

The page draws the moving parts itself, so they're removed from the photo:
  - each knob's pointer line (the page draws it at the knob's angle)
  - the toggle levers (the page draws them up, middle or down)
  - the lit right LED, replaced by a copy of the unlit left one (the page draws the glow)

Writes img/pedal.png and img/geometry.json (where each part is, in image pixels). Run it again only if
the photo changes.
"""
import json
import os

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, '..', '..', '..', 'images', 'pedal_webapp.png')

im = np.asarray(Image.open(SRC).convert('RGB')).astype(float)
H, W, _ = im.shape
rng = np.random.default_rng(1)

Y, X = np.mgrid[0:H, 0:W]


def body_stats(cx, cy, r0, r1):
    """Colour and grain of the bare enclosure in a ring around (cx, cy), skipping anything not teal."""
    d = np.hypot(X - cx, Y - cy)
    ring = im[(d >= r0) & (d < r1)]
    teal = ring[(ring[:, 1] > ring[:, 0] + 40) & (np.abs(ring[:, 1] - ring[:, 2]) < 30)]
    return teal.mean(axis=0), teal.std(axis=0)


# Real enclosure grain from a clean area, tiled over the whole picture, with its average removed
_tile = im[380:460, 170:290]
_tile = _tile - _tile.mean(axis=0, keepdims=True) - _tile.mean(axis=1, keepdims=True) + _tile.mean(axis=(0, 1))
GRAIN = np.tile(_tile - _tile.mean(axis=(0, 1)), (H // _tile.shape[0] + 1, W // _tile.shape[1] + 1, 1))[:H, :W]


def paint_body(alpha, mean, std=None):
    """Blends bare enclosure (local colour + real grain) into the photo with weight alpha (H x W, 0..1)."""
    a = alpha[..., None]
    im[:] = im * (1 - a) + (mean + GRAIN) * a


# ---- Knobs: find each pointer, erase it by interpolating across it ----
knob_guess = [(122, 85), (277, 85), (430, 85), (122, 276), (277, 276), (430, 276)]
knobs = []
v = im.max(axis=2)
for gx, gy in knob_guess:
    window = v[gy - 38:gy - 8, gx - 12:gx + 12] < 100
    cols = np.nonzero(window.any(axis=0))[0]
    px = gx - 12 + (cols.min() + cols.max()) / 2.0  # Pointer centre column = cap centre x
    rows = np.nonzero((v[gy - 50:gy + 5, int(px)] < 100))[0]
    top, bottom = gy - 50 + rows.min(), gy - 50 + rows.max()
    x0, x1 = int(px) - 6, int(px) + 7
    for yy in range(top - 1, bottom + 3):
        left, right = im[yy, x0 - 1].copy(), im[yy, x1 + 1].copy()
        for xx in range(x0, x1 + 1):
            t = (xx - (x0 - 1)) / (x1 - x0 + 2)
            im[yy, xx] = left * (1 - t) + right * t
    cy = gy + 0.5
    knobs.append({'x': round(px, 1), 'y': cy, 'r': 44, 'pointer': [round(cy - bottom, 1), round(cy - top, 1)]})

# ---- Toggles: erase the lever above the nut ----
toggles = []
for nut_x, lever_x in [(203, 204), (354, 355)]:
    mean, std = body_stats(lever_x, 167, 11, 22)
    box = ((np.abs(X - lever_x) <= 9) & (Y >= 157) & (Y <= 176)).astype(float)
    soft = np.clip(1.0 - np.maximum(np.abs(X - lever_x) - 8, 0) / 2.0, 0, 1) * box
    paint_body(soft, mean, std)
    toggles.append({'x': nut_x, 'y': 195, 'nut': 21, 'lever': 29})

# ---- LEDs: replace the lit right LED by the unlit left one ----
leds = [{'x': 126, 'y': 524, 'r': 28}, {'x': 430, 'y': 523, 'r': 28}]
left, right = leds
# The glow tints the enclosure blue: repaint each pixel in proportion to how blue it is
mean, std = body_stats(right['x'], right['y'], 95, 115)
d = np.hypot(X - right['x'], Y - right['y'])
blueness = np.clip((im[..., 2] - im[..., 1] - 5) / 40.0, 0, 1)
paint_body(np.where(d < 95, np.maximum(blueness, (d < 40).astype(float)), 0), mean, std)
patch = im[left['y'] - 32:left['y'] + 33, left['x'] - 32:left['x'] + 33].copy()
yy, xx = np.mgrid[-32:33, -32:33]
alpha = np.clip((31 - np.hypot(xx, yy)) / 3.0, 0, 1)[..., None]
region = im[right['y'] - 32:right['y'] + 33, right['x'] - 32:right['x'] + 33]
region[:] = region * (1 - alpha) + patch * alpha

# On the pedal FS1 and LED1 are the right ones, FS2 and LED2 the left (leds: reversed below)
footswitches = [{'x': 422, 'y': 657.5, 'r': 56}, {'x': 134.5, 'y': 658, 'r': 56}]

# ---- Background: the white around the enclosure becomes transparent (flood fill from the edges) ----
light = np.asarray(Image.open(SRC).convert('RGB')).min(axis=2) > 232
outside = np.zeros_like(light)
stack = [(y, x) for y in range(H) for x in (0, W - 1) if light[y, x]] + \
        [(y, x) for x in range(W) for y in (0, H - 1) if light[y, x]]
while stack:
    y, x = stack.pop()
    if outside[y, x] or not light[y, x]:
        continue
    outside[y, x] = True
    for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1)):
        ny, nx = y + dy, x + dx
        if 0 <= ny < H and 0 <= nx < W and not outside[ny, nx] and light[ny, nx]:
            stack.append((ny, nx))
alpha_channel = np.where(outside, 0, 255).astype(np.uint8)

out = os.path.join(HERE, 'img')
os.makedirs(out, exist_ok=True)
rgba = np.dstack([np.clip(im, 0, 255).astype(np.uint8), alpha_channel])
Image.fromarray(rgba, 'RGBA').save(os.path.join(out, 'pedal.png'), optimize=True)
with open(os.path.join(out, 'geometry.json'), 'w') as f:
    json.dump({'width': W, 'height': H, 'knobs': knobs, 'toggles': toggles, 'leds': leds[::-1],
               'footswitches': footswitches}, f, indent=1)
print('wrote img/pedal.png and img/geometry.json')
