#!/usr/bin/env python3
"""Render mahjong tiles from Riichi-Mahjong-Colorful.otf COLR/CPAL layers,
   then convert to a C++ RGB565 header for M5Stack.

   Dependencies: pip3 install fonttools freetype-py Pillow numpy
   Font: https://github.com/rutopio/Japanese-Mahjong-Font-with-OpenType (SIL OFL 1.1)
"""

import freetype
from fontTools.ttLib import TTFont
from PIL import Image
import numpy as np
import os

FONT_PATH = "assets/mahjong_font/Riichi-Mahjong-Colorful.otf"
OUTPUT_DIR = "assets/SD_card/M5Stack-Tab-5-Adventure/tiles"

# Target tile size on screen
FACE_W = 99
FACE_H = 120

# Render at high resolution then downscale for anti-aliasing quality
RENDER_SIZE = 800

# Tile index → Unicode codepoint mapping
# 0-8:   1m-9m (Characters/萬子) → U+1F007-U+1F00F
# 9-17:  1p-9p (Circles/筒子)   → U+1F019-U+1F021
# 18-26: 1s-9s (Bamboo/索子)    → U+1F010-U+1F018
# 27-30: East,South,West,North  → U+1F000-U+1F003
# 31:    白 Haku                → U+1F006
# 32:    發 Hatsu               → U+1F005
# 33:    中 Chun                → U+1F004
TILE_CODEPOINTS = []
for i in range(9):  # 1m-9m
    TILE_CODEPOINTS.append(0x1F007 + i)
for i in range(9):  # 1p-9p
    TILE_CODEPOINTS.append(0x1F019 + i)
for i in range(9):  # 1s-9s
    TILE_CODEPOINTS.append(0x1F010 + i)
TILE_CODEPOINTS += [0x1F000, 0x1F001, 0x1F002, 0x1F003]  # Winds
TILE_CODEPOINTS += [0x1F006, 0x1F005, 0x1F004]  # Haku, Hatsu, Chun

TILE_NAMES = (
    [f"{i}m" for i in range(1, 10)] +
    [f"{i}p" for i in range(1, 10)] +
    [f"{i}s" for i in range(1, 10)] +
    ["East", "South", "West", "North", "Haku", "Hatsu", "Chun"]
)

assert len(TILE_CODEPOINTS) == 34


def rgb888_to_rgb565(r, g, b):
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


def render_colr_tile(face, ttFont, colr, cpal_palette, name_to_idx, codepoint):
    """Render a single tile by compositing its COLR v0 layers with freetype-py."""
    # Get glyph name from cmap
    cmap = ttFont.getBestCmap()
    glyph_name = cmap.get(codepoint)
    if not glyph_name:
        raise ValueError(f"No glyph for U+{codepoint:04X}")

    # Get COLR layers
    layers = colr[glyph_name]

    # Render ALL layers (full tile: white body + brown border + face design)
    # This produces a complete tile image matching traditional mahjong tiles

    # Canvas for compositing (transparent)
    canvas_size = RENDER_SIZE + 100
    canvas = np.zeros((canvas_size, canvas_size, 4), dtype=np.float64)

    baseline_y = int(canvas_size * 0.85)

    for layer in layers:
        glyph_idx = name_to_idx[layer.name]
        r, g, b, a = cpal_palette[layer.colorID]

        face.load_glyph(glyph_idx, freetype.FT_LOAD_RENDER | freetype.FT_LOAD_NO_HINTING)
        bitmap = face.glyph.bitmap

        if bitmap.width == 0 or bitmap.rows == 0:
            continue

        buf = np.array(bitmap.buffer, dtype=np.uint8).reshape(bitmap.rows, bitmap.width)
        left = face.glyph.bitmap_left
        top = baseline_y - face.glyph.bitmap_top

        # Alpha-composite this layer onto canvas
        for y in range(bitmap.rows):
            cy = top + y
            if cy < 0 or cy >= canvas_size:
                continue
            for x in range(bitmap.width):
                cx = left + x
                if cx < 0 or cx >= canvas_size:
                    continue
                src_a = (buf[y, x] / 255.0) * (a / 255.0)
                if src_a < 0.001:
                    continue
                dst_a = canvas[cy, cx, 3]
                out_a = src_a + dst_a * (1 - src_a)
                if out_a > 0:
                    canvas[cy, cx, 0] = (r * src_a + canvas[cy, cx, 0] * dst_a * (1 - src_a)) / out_a
                    canvas[cy, cx, 1] = (g * src_a + canvas[cy, cx, 1] * dst_a * (1 - src_a)) / out_a
                    canvas[cy, cx, 2] = (b * src_a + canvas[cy, cx, 2] * dst_a * (1 - src_a)) / out_a
                    canvas[cy, cx, 3] = out_a

    # Convert to uint8 RGBA image
    rgba = np.zeros((canvas_size, canvas_size, 4), dtype=np.uint8)
    rgba[:, :, 0] = np.clip(canvas[:, :, 0], 0, 255).astype(np.uint8)
    rgba[:, :, 1] = np.clip(canvas[:, :, 1], 0, 255).astype(np.uint8)
    rgba[:, :, 2] = np.clip(canvas[:, :, 2], 0, 255).astype(np.uint8)
    rgba[:, :, 3] = np.clip(canvas[:, :, 3] * 255, 0, 255).astype(np.uint8)

    img = Image.fromarray(rgba, 'RGBA')
    bbox = img.getbbox()
    if bbox:
        img = img.crop(bbox)

    # Composite onto white background
    bg = Image.new('RGBA', img.size, (255, 255, 255, 255))
    bg.paste(img, mask=img)
    final = bg.convert('RGB')

    # Resize to target with aspect-fit
    w, h = final.size
    ratio = min(FACE_W / w, FACE_H / h)
    new_w = max(1, int(w * ratio))
    new_h = max(1, int(h * ratio))
    final = final.resize((new_w, new_h), Image.Resampling.LANCZOS)

    # Center on white canvas of exact target size
    out = Image.new('RGB', (FACE_W, FACE_H), (255, 255, 255))
    ox = (FACE_W - new_w) // 2
    oy = (FACE_H - new_h) // 2
    out.paste(final, (ox, oy))

    return out


def image_to_rgb565(img):
    pixels = []
    for y in range(img.height):
        for x in range(img.width):
            r, g, b = img.getpixel((x, y))
            pixels.append(rgb888_to_rgb565(r, g, b))
    return pixels


def main():
    print(f"Rendering 34 mahjong tiles from: {FONT_PATH}")
    print(f"Render size: {RENDER_SIZE}px → target: {FACE_W}x{FACE_H}")

    ttFont = TTFont(FONT_PATH)
    colr = ttFont['COLR']
    cpal = ttFont['CPAL']
    palette = [(c.red, c.green, c.blue, c.alpha) for c in cpal.palettes[0]]
    glyph_order = ttFont.getGlyphOrder()
    name_to_idx = {name: i for i, name in enumerate(glyph_order)}

    face = freetype.Face(FONT_PATH)
    face.set_pixel_sizes(0, RENDER_SIZE)

    print(f"CPAL palette: {palette}")

    os.makedirs(OUTPUT_DIR, exist_ok=True)
    os.makedirs('/tmp/mj_tiles', exist_ok=True)

    for idx in range(34):
        cp = TILE_CODEPOINTS[idx]
        name = TILE_NAMES[idx]
        img = render_colr_tile(face, ttFont, colr, palette, name_to_idx, cp)
        # Save PNG to SD card assets directory (named by index for easy loading)
        out_path = os.path.join(OUTPUT_DIR, f"{idx:02d}.png")
        img.save(out_path)
        img.save(f'/tmp/mj_tiles/tile_{idx:02d}_{name}.png')
        print(f"  [{idx:2d}] {name:6s} (U+{cp:04X}) → {img.size} → {out_path}")

    print(f"\n34 PNG tiles saved to: {OUTPUT_DIR}")
    print(f"Copy the tiles/ folder to SD card under M5Stack-Tab-5-Adventure/")
    print(f"Preview tiles also saved to /tmp/mj_tiles/")


if __name__ == "__main__":
    main()
