#!/usr/bin/env python3
"""Gera a fonte de ícones LVGL 8 (bpp 4) a partir do lucide.ttf (pacote npm lucide-static, licença ISC)
e o cabeçalho icons.h com as macros UTF-8.
Uso: gen_icon_font.py <lucide.ttf> <lucide.css> <pasta do sketch> <px> [<px> ...]"""
import re
import sys
from PIL import ImageFont, Image, ImageDraw

ttf, css_path, out_dir = sys.argv[1], sys.argv[2], sys.argv[3]
sizes = [int(s) for s in sys.argv[4:]]

# nome no Lucide -> nome da macro
ICONS = [
    ('layers', 'LAYERS'), ('users', 'USERS'), ('clock', 'CLOCK'), ('box', 'BOX'), ('code', 'CODE'),
    ('triangle-alert', 'ALERT'), ('house', 'HOME'), ('list', 'LIST'), ('info', 'INFO'),
    ('chevron-left', 'BACK'), ('bell', 'BELL'), ('circle-check', 'CHECK'), ('circle-x', 'ERROR'),
    ('moon', 'IDLE'), ('activity', 'ACTIVITY'), ('refresh-cw', 'REFRESH'), ('wifi', 'WIFI'),
    ('settings', 'SETTINGS'), ('sun', 'SUN'), ('sun-dim', 'SUN_DIM'), ('monitor-off', 'SCREEN_OFF'),
    ('wifi-off', 'WIFI_OFF'), ('smartphone', 'PHONE'), ('timer', 'TIMER'), ('cpu', 'CHIP'), ('lock', 'LOCK'),
    ('check', 'OK'), ('chart-column', 'CHART'), ('laptop', 'LAPTOP'),
]

css = open(css_path).read()
cps = []
for name, macro in ICONS:
    m = re.search(r'\.icon-' + re.escape(name) + r':+before\s*\{\s*content:\s*"\\([0-9a-f]+)"', css)
    if not m:
        sys.exit(f'ícone não encontrado: {name}')
    cps.append((int(m.group(1), 16), name, macro))
cps.sort()


def gen(px):
    font = ImageFont.truetype(ttf, px)
    ascent, descent = font.getmetrics()
    bitmap = bytearray()
    glyphs = [(0, 0, 0, 0, 0, 0)]
    for cp, _, _ in cps:
        ch = chr(cp)
        adv = font.getlength(ch)
        x0, y0, x1, y1 = font.getbbox(ch, anchor='ls')
        w, h = max(0, x1 - x0), max(0, y1 - y0)
        idx = len(bitmap)
        if w and h:
            img = Image.new('L', (w, h), 0)
            ImageDraw.Draw(img).text((-x0, -y0), ch, font=font, fill=255, anchor='ls')
            px4 = [v >> 4 for v in (img.get_flattened_data() if hasattr(img, "get_flattened_data") else img.getdata())]
            if len(px4) % 2:
                px4.append(0)
            bitmap += bytes((px4[i] << 4) | px4[i + 1] for i in range(0, len(px4), 2))
        glyphs.append((idx, round(adv * 16), w, h, x0, -y1))

    name = f'font_icon_{px}'
    first = cps[0][0]
    L = [f'// Gerado por tools/gen_icon_font.py a partir do lucide.ttf ({px}px, bpp 4).',
         '// Ícones Lucide (https://lucide.dev), licença ISC.',
         '#include "lvgl.h"\n',
         'static LV_ATTRIBUTE_LARGE_CONST const uint8_t glyph_bitmap[] = {']
    for i in range(0, len(bitmap), 24):
        L.append('    ' + ', '.join(f'0x{v:02x}' for v in bitmap[i:i + 24]) + ',')
    L.append('};\n')
    L.append('static const lv_font_fmt_txt_glyph_dsc_t glyph_dsc[] = {')
    for g in glyphs:
        L.append('    {.bitmap_index = %d, .adv_w = %d, .box_w = %d, .box_h = %d, .ofs_x = %d, .ofs_y = %d},' % g)
    L.append('};\n')
    L.append('static const uint16_t unicode_list[] = {' + ', '.join(str(cp - first) for cp, _, _ in cps) + '};\n')
    L.append('static const lv_font_fmt_txt_cmap_t cmaps[] = {')
    L.append(f'    {{.range_start = {first}, .range_length = {cps[-1][0] - first + 1}, .glyph_id_start = 1, '
             f'.unicode_list = unicode_list, .glyph_id_ofs_list = NULL, .list_length = {len(cps)}, '
             f'.type = LV_FONT_FMT_TXT_CMAP_SPARSE_TINY}},')
    L.append('};\n')
    L.append('static lv_font_fmt_txt_glyph_cache_t cache;')
    L.append(f'''static const lv_font_fmt_txt_dsc_t font_dsc = {{
    .glyph_bitmap = glyph_bitmap, .glyph_dsc = glyph_dsc, .cmaps = cmaps,
    .kern_dsc = NULL, .kern_scale = 0, .cmap_num = 1, .bpp = 4, .kern_classes = 0,
    .bitmap_format = 0, .cache = &cache,
}};

const lv_font_t {name} = {{
    .get_glyph_dsc = lv_font_get_glyph_dsc_fmt_txt,
    .get_glyph_bitmap = lv_font_get_bitmap_fmt_txt,
    .line_height = {ascent + descent},
    .base_line = {descent},
    .subpx = LV_FONT_SUBPX_NONE,
    .underline_position = -2,
    .underline_thickness = 1,
    .dsc = &font_dsc,
    .fallback = NULL,
    .user_data = NULL,
}};''')
    path = f'{out_dir}/{name}.c'
    open(path, 'w').write('\n'.join(L) + '\n')
    print(path, len(bitmap), 'bytes de bitmap,', len(cps), 'ícones')


for px in sizes:
    gen(px)

H = ['#pragma once', '// Gerado por tools/gen_icon_font.py. Ícones Lucide (https://lucide.dev), licença ISC.',
     '#include "lvgl.h"', '']
H += [f'LV_FONT_DECLARE(font_icon_{px});' for px in sizes]
H.append('')
for cp, name, macro in sorted(cps, key=lambda c: c[2]):
    utf8 = ''.join(f'\\x{b:02X}' for b in chr(cp).encode('utf-8'))
    H.append(f'#define ICON_{macro:<9} "{utf8}"  // {name}')
open(f'{out_dir}/icons.h', 'w').write('\n'.join(H) + '\n')
