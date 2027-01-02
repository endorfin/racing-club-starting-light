"""Draws the letters of the screens into src/fonts.cpp and src/fonts.h: column by column, since the panel lies on its side.
A byte is a run of up to 16 equal pixels: its length minus one, then the shade from 0 to 15.
Needs Helvetica Neue of macOS, so the result is committed.
Run: uv run --no-project --with pillow tools/fonts.py"""
import os
from PIL import Image, ImageDraw, ImageFont

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'firmware', 'starting-light', 'src', 'fonts')
TTC = '/System/Library/Fonts/HelveticaNeue.ttc'
FACE = next(i for i in range(20) if ImageFont.truetype(TTC, 20, index=i).getname()[1] == 'Condensed Bold')
DIGITS = '0123456789'
SIZES = {
    'small': (22, 'ABCDEFGHIJKLMNOPQRSTUVWXYZÄÖÜ.,%/' + DIGITS),
    'label': (25, 'ABCDEFGHIJKLMNOPQRSTUVWXYZÄÖÜ.,:+/' + DIGITS),
    'large': (50, 'ADEFHLNPRSTU.,:' + DIGITS),
    'long': (86, '.,:' + DIGITS),
    'huge': (96, '%' + DIGITS),
    'time': (106, ',' + DIGITS),
    'place': (150, DIGITS),
}

lines, names = ['#include "fonts.h"', ''], []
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
        pixels = [image.getpixel((x, y)) // 16 for x in range(width) for y in range(image.height)]
        while pixels:
            run = 1
            while run < min(16, len(pixels)) and pixels[run] == pixels[0]:
                run += 1
            data.append(run - 1 << 4 | pixels[0])
            pixels = pixels[run:]
    lines += [f'static const uint8_t {name}_runs[] = {{{",".join(map(str, data))}}};',
              f'static const Glyph {name}_glyphs[] = {{{", ".join(glyphs)}}};',
              f'const Font FONT_{name} = {{{height + height % 2}, {len(glyphs)}, {name}_glyphs, {name}_runs}};', '']
    names.append(f'extern const Font FONT_{name};')
    print(name, height, len(data), 'bytes')
open(OUT + '.cpp', 'w').write('\n'.join(lines))
open(OUT + '.h', 'w').write('\n'.join(['#pragma once', '#include "text.h"', '', *names, '']))
