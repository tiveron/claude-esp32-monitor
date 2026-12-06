#!/usr/bin/env python3
"""Gera fonte LVGL 8 (bpp 4, formato plain) a partir de TTF/OTF, com Latin-1 para o português.
Uso: gen_font.py <ttf> <px> <nome> <fallback|NULL> <saida.c>"""
import sys
from PIL import ImageFont, Image, ImageDraw

ttf, px, name, fallback, out = sys.argv[1], int(sys.argv[2]), sys.argv[3], sys.argv[4], sys.argv[5]
font = ImageFont.truetype(ttf, px)
ranges = [(0x20, 0x7E), (0xA0, 0xFF), (0x2022, 0x2022), (0x2026, 0x2026), (0x25CF, 0x25CF), (0x2192, 0x2192)]
ascent, descent = font.getmetrics()

bitmap = bytearray()
glyphs = [(0, 0, 0, 0, 0, 0)]  # id 0 reservado
cmaps = []
for a, b in ranges:
    start_id = len(glyphs)
    for cp in range(a, b + 1):
        ch = chr(cp)
        adv = font.getlength(ch)
        x0, y0, x1, y1 = font.getbbox(ch, anchor='ls')
        w, h = max(0, x1 - x0), max(0, y1 - y0)
        idx = len(bitmap)
        if w and h:
            img = Image.new('L', (w, h), 0)
            ImageDraw.Draw(img).text((-x0, -y0), ch, font=font, fill=255, anchor='ls')
            px4 = [v >> 4 for v in img.get_flattened_data()]
            if len(px4) % 2: px4.append(0)
            bitmap += bytes((px4[i] << 4) | px4[i + 1] for i in range(0, len(px4), 2))
        glyphs.append((idx, round(adv * 16), w, h, x0, -y1))
    cmaps.append((a, b - a + 1, start_id))

L = []
L.append(f'// Gerado por tools/gen_font.py a partir de {ttf.split("/")[-1]} ({px}px, bpp 4). Licença da fonte: SIL OFL 1.1.')
L.append('#include "lvgl.h"\n')
L.append('static LV_ATTRIBUTE_LARGE_CONST const uint8_t glyph_bitmap[] = {')
for i in range(0, len(bitmap), 24):
    L.append('    ' + ', '.join(f'0x{v:02x}' for v in bitmap[i:i + 24]) + ',')
L.append('};\n')
L.append('static const lv_font_fmt_txt_glyph_dsc_t glyph_dsc[] = {')
for g in glyphs:
    L.append('    {.bitmap_index = %d, .adv_w = %d, .box_w = %d, .box_h = %d, .ofs_x = %d, .ofs_y = %d},' % g)
L.append('};\n')
L.append('static const lv_font_fmt_txt_cmap_t cmaps[] = {')
for a, n, s in cmaps:
    L.append(f'    {{.range_start = {a}, .range_length = {n}, .glyph_id_start = {s}, .unicode_list = NULL, '
             f'.glyph_id_ofs_list = NULL, .list_length = 0, .type = LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY}},')
L.append('};\n')
L.append('static lv_font_fmt_txt_glyph_cache_t cache;')
L.append(f'''static const lv_font_fmt_txt_dsc_t font_dsc = {{
    .glyph_bitmap = glyph_bitmap, .glyph_dsc = glyph_dsc, .cmaps = cmaps,
    .kern_dsc = NULL, .kern_scale = 0, .cmap_num = {len(cmaps)}, .bpp = 4, .kern_classes = 0,
    .bitmap_format = 0, .cache = &cache,
}};
''')
if fallback != 'NULL':
    L.append(f'LV_FONT_DECLARE({fallback});')
L.append(f'''const lv_font_t {name} = {{
    .get_glyph_dsc = lv_font_get_glyph_dsc_fmt_txt,
    .get_glyph_bitmap = lv_font_get_bitmap_fmt_txt,
    .line_height = {ascent + descent},
    .base_line = {descent},
    .subpx = LV_FONT_SUBPX_NONE,
    .underline_position = -2,
    .underline_thickness = 1,
    .dsc = &font_dsc,
    .fallback = {'&' + fallback if fallback != 'NULL' else 'NULL'},
    .user_data = NULL,
}};''')
open(out, 'w').write('\n'.join(L) + '\n')
print(out, len(bitmap), 'bytes de bitmap,', len(glyphs) - 1, 'glifos')
