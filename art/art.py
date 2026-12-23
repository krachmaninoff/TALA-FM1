"""Pixel font, tabla and courtyard for the FM-1 display."""
from PIL import Image, ImageDraw


def rgb565(code):
    raw = bytes.fromhex(code)
    return tuple(round(round(v * m / 255) * 255 / m) for v, m in zip(raw, (31, 63, 31)))


# Seven rows of five bits, penned on an eight-pixel advance.
FONT = dict(zip('ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:%+/* ', [
    '0e11111f111111','1e11111e11111e','0f10101010100f','1e11111111111e',
    '1f10101e10101f','1f10101e101010','0f10101311110f','1111111f111111',
    '0e04040404040e','0702020212120c','11121418141211','1010101010101f',
    '111b1515111111','11191915131311','0e11111111110e','1e11111e101010',
    '0e11111115120d','1e11111e141211','0f10100e01011e','1f040404040404',
    '1111111111110e','111111110a0a04','11111115151b11','11110a040a1111',
    '11110a04040404','1f01020408101f','0e11131519110e','040c040404040e',
    '1e01010e10101f','1e01010e01011e','02060a121f0202','1f10101e01011e',
    '0e10101e11110e','1f010204080808','0e11110e11110e','0e11110f01010e',
    '00040400040400','19190204081313','0004041f040400','01010204081010',
    '000a041f040a00','00000000000000'], strict=True))


def tabla():
    # Broad hammered-metal bass and stave-built treble.
    a = Image.new('RGBA', (69, 51))
    d = ImageDraw.Draw(a)
    ink, shadow, steel, sky, shine, wood, rust, gold, skin, white, red, pink = map(
        rgb565, '13172c 293451 376285 64adc1 b6f3de 753444 b95a30 f79842 ffd183 fff0c3 aa3153 ff6972'.split())

    def oval(x, y, w, h, c):
        d.ellipse((x-w, y-h, x+w, y+h), c)

    def pad(x, y, w):
        oval(x, y, w, 5, ink)
        oval(x, y, w-1, 4, red)
        oval(x, y-1, w-2, 3, pink)
        for i in range(-w+5, w-4, 5):
            d.line((x+i, y-1, x+i+2, y+2), wood, 2)
            d.point((x+i+1,y+1),skin)

    def head(x, y, w, h, offset):
        for dy, inset, c in [(2,0,ink),(1,1,rust),(0,1,gold),(0,2,skin),(0,3,wood),(0,4,white)]:
            oval(x, y+dy, w-inset, h-inset//2, c)
        oval(x+offset, y, w//2-1, h//2, skin)
        oval(x+offset, y, w//2-2, h//2, ink)
        oval(x+offset-1, y-1, w//2-4, h//2-2, shadow)
        for i in range(-w+4, w-2, 4):
            v = y + round(h*(1-(i/w)**2)**.5)
            d.line((x+i,v-1,x+i,v+1), rust)

    pad(52, 40, 15)
    d.polygon([(38,10),(66,10),(64,37),(59,40),(47,40),(40,37)], ink)
    d.polygon([(39,11),(65,11),(63,36),(58,39),(47,39),(41,36)], wood)
    d.rectangle((44,15,57,37), rust)
    for i in range(-12, 13, 4):
        end = 39-abs(i)//4
        x = 52+i
        d.line((x,13,x-i//5,end), ink, 2)
        d.line((x,13,x-i//5,end), skin if i<6 else gold)
        if abs(i)<10:
            v = 25+i//4
            d.rectangle((x-1,v,x+1,v+6), wood)
            d.line((x-1,v,x-1,v+5), gold)
    head(52,10,16,8,0)
    pad(22,45,19)
    oval(22,29,21,17,ink)
    oval(22,29,20,16,shadow)
    oval(20,28,18,15,steel)
    oval(16,28,13,13,sky)
    oval(12,28,6,10,shine)
    for i in range(-18,19,6):
        x = 22+i
        points = [(x,19),(x,32-abs(i)//6),(22+i*2//3,44-abs(i)//6)]
        d.line(points,ink,3)
        d.line(points,gold,2)
        d.line(points,skin)
    head(22,18,22,10,4)
    return a.resize((104,77), Image.Resampling.NEAREST)


THEKA = 'DHĀ DHIN DHIN DHĀ DHĀ DHIN DHIN DHĀ DHĀ TIN TIN TĀ TĀ DHIN DHIN DHĀ'.split()
SECTIONS = [('X', 'SAM'), ('2', 'TĀLĪ'), ('0', 'KHĀLĪ'), ('3', 'TĀLĪ')]


def courtyard(d, rain):
    # Cut the opening into sandstone in nested courses, from outer lip to sky.
    ink, teak, clay, brass, honey, light, rug = map(rgb565,
        '281627 602937 a74e32 dd8942 ffc45c fff3bf 92293e'.split())
    sky, haze, far, near, glint = map(rgb565, (
        '506077 839498 485368 343148 c3d4c6' if rain else
        '221d40 39305a 29213e 19162e ffe7aa').split())
    edge = [(0,0),(6,4),(17,6),(24,10),(28,15),(29,19),(38,17),
            (46,18),(52,22),(55,29),(55,34),(61,34),(65,37),(68,43),(68,88)]
    for y, c in [(32,teak),(33,brass),(35,clay),(38,ink),(40,sky)]:
        d.polygon([(159+s*x,y+h) for s in (-1,1) for x,h in (edge if s==1 else edge[::-1])], c)
    d.rectangle((92,87,226,122),haze)
    if rain:
        for x,y,w in [(136,63,22),(128,67,39),(158,77,18),(99,82,27)]:
            d.rectangle((x,y,x+w,y+2),haze)
        for x,y in [(101,84),(124,85),(136,58),(141,73),(151,51),(160,62),(171,53),(180,70),(210,64)]:
            d.line((x,y,x-4,y+9),glint)
    else:
        d.ellipse((141,53,156,68),glint)
        d.ellipse((145,50,159,64),sky)
        for x,y in [(124,61),(134,73),(163,51),(175,62),(202,64)]:
            d.point((x,y),glint)
    d.rectangle((93,106,225,119),near)
    for x,y,c in [(117,99,far),(104,104,near)]:
        d.line((x,y-12,x,y),c)
        d.ellipse((x-8,y-7,x+8,y+7),c)
        d.rectangle((x-10,y,x+10,y+2),c)
        d.rectangle((x-7,y,x+7,116),c)
        for k in (-4,0,4):
            d.line((x+k,y+4,x+k,y+8),haze if rain else brass)
    d.rectangle((93,116,225,119),teak)
    d.line((93,116,225,116),clay)
    for x in (88,230):
        for w,y,h,c in [(4,74,49,teak),(2,78,42,clay),(5,76,3,brass),(4,81,1,honey),(5,116,4,brass)]:
            d.rectangle((x-w,y,x+w,y+h-1),c)
        d.line((x-1,84,x-1,115),brass)
    # Brass pendant, glass facets and a stepped pool of lamplight.
    for r,c in [(14,teak),(10,clay),(7,brass)]:
        d.ellipse((112-r,71-r,112+r,71+r),c)
    d.line((112,49,112,65),ink,2)
    for y in (51,55,59,81):
        d.rectangle((111,y,113,y+1),honey)
    d.polygon([(112,60),(119,66),(117,77),(112,81),(107,77),(105,66)],ink)
    d.rectangle((107,67,117,75),brass)
    d.rectangle((109,67,115,75),honey)
    d.rectangle((111,67,113,75),light)
    for y in (65,77):
        d.line((106,y,118,y),honey)
    d.rectangle((84,120,239,143),rug)
    d.line((84,120,239,120),brass)
    d.ellipse((92,124,231,141),ink)
    for x in range(89,240,10):
        d.polygon([(x-3,140),(x,138),(x+3,140),(x,142)],brass)
