"""Compile the original HOME art into row runs; no image files needed."""
from itertools import groupby
from pathlib import Path
import sys

from PIL import Image, ImageDraw
from art import FONT, courtyard, rgb565, tabla
import instruments

ink, plum, wine, red, coral, wood, rust, gold, honey, ivory, blue, teal, mint = map(
    rgb565, '151329 342039 74243e c73651 ff8074 632933 b9582c f89438 ffd06a fff4ca 254365 28959c 98f2d6'.split())


def decorate(room):
    d = ImageDraw.Draw(room)
    # Distant cupolas and pierced window screens.
    shade = rgb565('19162e')
    for x, y, r in [(178, 91, 8), (210, 87, 11), (194, 98, 6), (132, 100, 6)]:
        d.line((x,y-r-6,x,y), shade)
        d.ellipse((x-r,y-r,x+r,y+r),shade)
        d.rectangle((x-r,y,x+r,115),shade)
        d.line((x-r-2,y,x+r+2,y),rust)
        d.line((x-r,y+2,x+r,y+2),wood)
        for u in range(x-r+2, x+r-1, 5):
            d.rectangle((u,y+6,u+2,y+12),gold)
            d.line((u+1,y+5,u+1,y+10),ivory)
            d.line((u,y+10,u+2,y+10),wood)
    for x in (87, 229):
        for y in range(88, 114, 7):
            d.polygon([(x-2,y),(x,y-2),(x+2,y),(x,y+2)],honey)
    for x in (90, 234):
        for y in (41, 58):
            d.polygon([(x-4,y),(x,y-6),(x+4,y),(x,y+6)],wood)
            d.line((x,y-2,x,y+2),gold)
            d.line((x-1,y,x+1,y),honey)
    for x in (96,228):
        d.ellipse((x-6,124,x+6,130),ink)
        d.polygon([(x-6,123),(x+6,123),(x+3,127),(x-3,127)],rust)
        d.line((x-5,123,x+5,123),honey)
        d.polygon([(x,115),(x-2,120),(x,122),(x+2,120)],gold)
        d.line((x,119,x,121),ivory)


def reeds(d, small=False):
    x, w, top = (105, 61, 97) if small else (108, 107, 78)
    end = x+w
    inset = 4 if small else 17
    d.rectangle((x+inset,top-5,end-inset,120), ink)
    d.rectangle((x+inset+2,top-3,end-inset-2,116), wood)
    d.rectangle((x+inset+5,top,end-inset-5,113), plum)
    for u in range(x+inset+7,end-inset-6,6):
        d.line((u,top+2,u,top+10),red,3)
        d.line((u-1,top+2,u-1,top+10),coral)
    y = top+10
    d.rectangle((x,y,end,133),ink)
    d.rectangle((x+2,y+2,end-2,130),wood)
    d.rectangle((x+4,y+3,end-4,128),rust)
    for u in (x+3,end-6):
        d.rectangle((u,y+3,u+3,129),gold)
        d.line((u,y+3,u,129),ivory)
        d.rectangle((u,132,u+3,135),ink)
    if not small:
        d.rectangle((116,92,207,112),ink)
        for u in range(120,205,6):
            d.rectangle((u,94,u+4,109),honey)
            d.rectangle((u,94,u+4,106),ivory)
        for i in (0,1,3,4,5,7,8,10,11,12):
            u = 124+i*6
            d.rectangle((u,94,u+3,102),ink)
            d.line((u+1,94,u+1,99),blue)
    d.rectangle((x+8,114,end-8,127),wood)
    d.line((x+8,114,end-8,114),honey)
    for u in range(x+12,end-9,10):
        d.ellipse((u-3,118,u+3,124),ink)
        d.ellipse((u-2,117,u+2,121),gold)
        d.line((u-1,118,u+1,118),ivory)
    d.line((x+2,130,end-2,130),gold)


def flute(d):
    for x,y in ((124,103),(190,82)):
        d.rectangle((x-3,y,x+3,130),ink)
        d.line((x-1,y,x-1,128),rust,3)
        d.rectangle((x-8,127,x+8,132),ink)
        d.rectangle((x-6,128,x+6,130),gold)
        d.rectangle((x-3,117,x+3,119),honey)
    for x in range(102,222):
        y = 110-(x-102)//3
        d.line((x,y-6,x,y+6),ink)
        if not 103 < x < 220:
            continue
        band = x in (108,114,139,145,204,210) or x%96 in (13,14,15,16)
        for k,c in enumerate((wine,red,coral,red,wine) if band else (rust,honey,ivory,gold,rust)):
            d.line((x,y-5+k*2,x,y-4+k*2),c)
    for x in (124,153,161,169,177,185,193):
        y = 108-(x-102)//3
        d.ellipse((x-2,y-2,x+2,y+2),ink)
    d.line((208,72,212,100),ivory,2)
    for y,c in ((95,red),(99,honey),(103,teal)):
        d.ellipse((209,y-2,215,y+3),ink)
        d.ellipse((210,y-2,214,y+1),c)
    d.polygon([(212,103),(205,117),(217,117)],wine)
    for x in (207,210,213,216):
        d.line((212,104,x,116),coral)


def lute(d, drone=False):
    # Fan the strings along a stepped diagonal. The runtime traces this same bridge.
    x = 172 if drone else 132
    for dx,dy,r,c in [(0,0,24,ink),(0,0,22,wood),(-1,-2,20,rust),(-1,-3,19,gold),(-1,-3,17,wine),(-2,-4,15,red),(-6,-8,8,coral)]:
        d.ellipse((x+dx-r,111+dy-r,x+dx+r,111+dy+r),c)
    for i in range(64):
        u, y = x+(i*2//3 if drone else i*5//4), 111-i
        d.line((u-10,y,u+10,y),ink)
        d.line((u-8,y,u+8,y),gold)
        d.line((u-7,y,u+7,y),wood)
        if not drone and i%4 == 2 and 15 < i < 53:
            d.line((u-8,y,u+8,y),ivory)
    for i in (35,41,47,53,59):
        u, y = x+(i*2//3 if drone else i*5//4), 111-i
        s = 1 if i%4 == 1 else -1
        d.line((u+s*9,y,u+s*14,y),ink,3)
        u += s*14
        d.ellipse((u-3,y-3,u+3,y+3),ink)
        d.ellipse((u-2,y-2,u+2,y+1),gold)
        d.point((u-1,y-1),ivory)
    u = x+(42 if drone else 78)
    d.ellipse((u-8,39,u+10,56),ink)
    d.ellipse((u-6,41,u+8,54),rust)
    d.ellipse((u-3,42,u+5,49),gold)
    d.ellipse((u,43,u+3,46),ivory)
    d.line((u-6,48,u+6,48),ink,2)
    for i in range(64):
        u, y = x+(i*2//3 if drone else i*5//4), 111-i
        for off in (-5,-2,1,4):
            d.point((u+off,y),honey if off in (-5,4) else rust)
    d.rectangle((x-9,111,x+8,115),ink)
    d.line((x-8,112,x+7,112),ivory,2)
    d.polygon([(x-5,119),(x,123),(x+5,119),(x,126)],honey)


def microphone(d):
    d.ellipse((139,121,185,134),ink)
    d.ellipse((142,122,182,130),gold)
    d.ellipse((145,122,179,128),wood)
    d.rectangle((157,107,167,126),ink)
    d.rectangle((159,107,164,125),rust)
    d.line((160,107,160,124),honey)
    for r,c in ((26,ink),(24,gold),(22,wood)):
        d.arc((162-r,91-r,162+r,91+r),0,180,c,3)
    for r,c in ((19,ink),(17,rust),(15,honey),(13,ivory)):
        d.rounded_rectangle((162-r,77-r,162+r,91+r),r,c)
    for y in range(66,104,5):
        w = 9 if y in (66,101) else 13
        d.rounded_rectangle((162-w,y,162+w,y+2),1,ink)
    d.rectangle((159,62,165,104),gold)
    d.line((160,63,160,104),ivory)
    for u in (140,184):
        d.ellipse((u-5,86,u+5,96),ink)
        d.ellipse((u-3,88,u+3,94),teal)
        d.line((u-1,89,u+1,89),mint)


def lotus(d):
    for s in (-1,1):
        for points,c in [([(0,108),(29,65),(32,85),(22,110)],teal),
                         ([(0,110),(24,94),(53,89),(46,104),(27,115)],red),
                         ([(0,110),(14,80),(38,76),(32,96),(20,110)],coral)]:
            pts = [(162+s*x,y) for x,y in points]
            d.polygon(pts,c)
            d.line(pts+[pts[0]],ink,3)
            d.line([(x-s*2,y+2) for x,y in pts[:3]],honey)
    for r,c in ((18,ink),(16,wine),(13,red),(9,coral),(4,ivory)):
        d.polygon([(162,86-r*2),(162-r,89),(162,114),(162+r,89)],c)
    d.rounded_rectangle((117,110,207,134),6,ink)
    d.rounded_rectangle((119,112,205,131),4,blue)
    for i in range(10):
        u = 123+i*8
        d.rectangle((u,115,u+5,128),ink)
        d.rectangle((u,116,u+4,125),teal)
        d.line((u,116,u+4,116),mint)


def native(rgb):
    r, g, b = rgb[:3]
    return (r >> 3) << 11 | (g >> 2) << 5 | b >> 3


def picture(name, image):
    palette = {}
    runs = []
    for y in range(image.height):
        row = (image.getpixel((x, y)) for x in range(image.width))
        for pixel, group in groupby(row):
            color = native(pixel) if len(pixel) == 3 or pixel[3] else 0
            index = palette.setdefault(color, len(palette))
            n = sum(1 for _ in group)
            assert index < 32 and 1 <= n <= 262
            runs.append(min(n - 1, 7) * 32 + index)
            if n >= 8:
                runs.append(n - 8)
    lines = [f'static const uint16_t {name}_colors[] = {{',
             '    ' + ','.join(map(str, palette)), '};',
             f'static const uint8_t {name}[] = {{']
    for i in range(0, len(runs), 24):
        lines.append('    ' + ','.join(map(str, runs[i:i+24])) + ',')
    print(name, len(runs) + 2 * len(palette), 'bytes')
    return lines + ['};']


def generate():
    font = dict(FONT, **{'#': '0a0a1f0a1f0a0a', '-': '0000001f000000',
                         '?': '0e110102040004', '!': '04040404040004'})
    lines = ['/* Generated by art/pack.py. Do not edit. */',
             'static const uint8_t letters[59][7] = {']
    for ch, rows in font.items():
        lines.append(f"    ['{ch}'-' '] = {{" + ','.join(map(str, bytes.fromhex(rows))) + '},')
    lines.append('};')
    room = Image.new('RGB', (240, 240), rgb565('7d3931'))
    courtyard(ImageDraw.Draw(room), rain=False)
    decorate(room)
    lines.extend(picture('midnight', room.crop((84, 32, 240, 144))))
    for name, paint in [('harmonium', reeds), ('bansuri', flute), ('sitar', lute),
                        ('vowel', microphone), ('pad', lotus),
                        ('tanpura', lambda d: lute(d, True)), ('shruti', lambda d: reeds(d, True)),
                        *((paint.__name__, paint) for paint in instruments.instruments)]:
        canvas = Image.new('RGBA', (240,240))
        paint(ImageDraw.Draw(canvas))
        x,y,r,b = canvas.getbbox()
        assert 84 <= x < r <= 240 and 32 <= y < b <= 144
        lines.extend(picture(name, canvas.crop((x,y,r,b))))
        lines.append(f'static const Sprite {name}_art = {{{x},{y},{r-x},{b-y},{name},{name}_colors}};')
    pair = tabla()
    assert pair.size == (104, 77)
    lines.extend(picture('drums', pair))
    lines.extend(picture('night_concert', instruments.title()))
    lines.append('static const Sprite concert_art = {0,0,240,240,night_concert,night_concert_colors};')
    return ('\n'.join(lines) + '\n').encode('ascii')


if __name__ == '__main__':
    header = Path(__file__).resolve().parents[1] / 'src' / 'screen_assets.h'
    data = generate()
    if sys.argv[1:] == ['--check']:
        if header.read_bytes().replace(b'\r\n', b'\n') != data:
            sys.exit('Stale screen_assets.h')
    elif not sys.argv[1:]:
        header.write_bytes(data)
    else:
        sys.exit('usage: pack.py [--check]')
