"""Draws the letters of the update screens into src/fonts.h: four bits per pixel, column by column, since the panel lies on its side.
Needs Helvetica Neue of macOS, so the result is committed.
Run: uv run --no-project --with pillow tools/fonts.py"""
import os
from PIL import Image, ImageDraw, ImageFont

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'firmware', 'starting-light', 'src', 'fonts.h')
TTC = '/System/Library/Fonts/HelveticaNeue.ttc'
FACE = next(i for i in range(20) if ImageFont.truetype(TTC, 20, index=i).getname()[1] == 'Condensed Bold')
DIGITS = '0123456789'
SIZES = {'small': (22, 'ABCDEFGHIJKLMNOPQRSTUVWXYZÄÖÜ.,%/' + DIGITS), 'large': (50, 'ADEFHLNPRSTU.' + DIGITS), 'huge': (96, '%' + DIGITS)}

lines = ['#pragma once', '#include "text.h"', '']
for name, (size, chars) in SIZES.items():
    font = ImageFont.truetype(TTC, size, index=FACE)
    top = min(font.getbbox(c)[1] for c in chars)
    height = max(font.getbbox(c)[3] for c in chars) - top
    data, glyphs = [], []
    for c in sorted(chars):
        left, _, right, _ = font.getbbox(c)
        left = min(left, 0)
        width = max(right, round(font.getlength(c))) - left
        image = Image.new('L', (width, height + height % 2))
        ImageDraw.Draw(image).text((-left, -top), c, 255, font=font)
        glyphs.append(f'{{{ord(c)}, {width}, {len(data)}}}')
        for x in range(width):
            column = [image.getpixel((x, y)) // 16 for y in range(image.height)]
            data += [column[i] << 4 | column[i + 1] for i in range(0, len(column), 2)]
    lines += [f'static const uint8_t {name}_bits[] = {{{",".join(map(str, data))}}};',
              f'static const Glyph {name}_glyphs[] = {{{", ".join(glyphs)}}};',
              f'static const Font FONT_{name} = {{{height + height % 2}, {len(glyphs)}, {name}_glyphs, {name}_bits}};', '']
    print(name, height, len(data), 'bytes')
open(OUT, 'w').write('\n'.join(lines))
