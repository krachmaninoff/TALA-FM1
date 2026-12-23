"""Night concert and instrument miniatures. All coordinates in panel pixels."""
from PIL import Image, ImageDraw, ImageFilter
from art import rgb565, tabla

ink, dusk, sky, haze, lake, jade, mint, plum, claret, wood, rust, copper, gold, honey, cream, wine, red, coral = map(
    rgb565, '110f22 1b1836 272451 493361 296081 28959c 98f2d6 311931 532035 802e36 b94b29 e16c2b ffa13a ffd16b fff5ce 851a40 c73351 ff7663'.split())


def oval(d,x,y,w,h,c):
    d.ellipse((x-w,y-h,x+w,y+h),c)


def jewel(d,x,y,w,h,c):
    d.polygon([(x-w,y),(x,y-h),(x+w,y),(x,y+h)],c)


def peg(d,x,y):
    for r,c in [(4,ink),(3,rust),(2,gold)]:
        oval(d,x,y,r,r,c)
    d.line((x-1,y-1,x,y-1),cream)


def wordmark(im):
    # Wedge serifs, split feet, and an independent macron. Extrude down into shadow.
    face = Image.new('L',im.size)
    d = ImageDraw.Draw(face)
    d.polygon([(43,44),(81,44),(81,56),(78,56),(74,50),(67,50),(67,78),
               (73,81),(73,84),(51,84),(51,81),(57,78),(57,50),(50,50),(46,56),(43,56)],255)
    for x in (97,176):
        d.polygon([(x-19,84),(x-19,81),(x-16,78),(x-4,44),(x+4,44),(x+16,78),
                   (x+19,81),(x+19,84),(x+1,84),(x+1,81),(x+6,79),(x+4,72),
                   (x-8,72),(x-10,79),(x-6,81),(x-6,84)],255)
        d.polygon([(x-2,55),(x-6,66),(x+2,66)],0)
    d.polygon([(119,44),(140,44),(140,47),(134,50),(134,78),(143,78),(149,70),
               (152,70),(151,84),(120,84),(120,81),(124,78),(124,50),(119,47)],255)
    d.polygon([(85,36),(109,36),(107,40),(83,40)],255)
    edge = face.filter(ImageFilter.MaxFilter(3))
    for y,c in [(5,ink),(4,claret),(3,wood),(2,rust),(0,copper)]:
        im.paste(c,(0,y,240,240+y),edge)
    metal = Image.new('RGB',im.size,cream)
    m = ImageDraw.Draw(metal)
    for y,c in [(52,rgb565('ffe79c')),(65,honey),(77,gold),(82,honey)]:
        m.rectangle((0,y,239,90),c)
    im.paste(cream,(0,-1,240,239),face)
    im.paste(metal,(0,0),face)


def haveli(d):
    for y,c in [(93,sky),(107,haze),(126,wood),(145,sky),(158,plum)]:
        d.rectangle((0,y,239,239),c)
    oval(d,122,25,9,9,honey)
    oval(d,126,22,9,9,dusk)
    for x,y in [(67,35),(77,30),(109,18),(153,25),(163,37),(188,36),(57,96),
                (72,110),(92,95),(150,106),(171,99),(197,110),(141,33),(62,104)]:
        d.point((x,y),cream)
    for x,y in [(52,102),(148,28),(178,108),(81,100)]:
        jewel(d,x,y,2,3,honey)
        d.point((x,y),cream)
    # Across the water: two depths of pavilions, stepped reflections.
    for x,y,r,c in [(80,128,10,sky),(156,122,9,sky),(40,120,14,dusk),(62,134,7,dusk),
                    (97,134,8,dusk),(186,128,11,dusk),(209,119,8,dusk)]:
        d.line((x,y-r-6,x,y),c)
        jewel(d,x,y-r,2,4,c)
        oval(d,x,y,r,r-2,c)
        d.rectangle((x-r,y,x+r,145),c)
        d.line((x-r-2,y,x+r+2,y),wood)
        for u in range(x-r+3,x+r-1,5):
            d.line((u,y+4,u,y+9),rust,3)
            d.line((u,y+3,u,y+8),gold)
            d.line((u-1,148,u+2,148),rust)
            d.line((u+1,151,u+2,151),copper)
    for y in (146,153,155):
        for x in range(16+y%9,222,21):
            d.line((x,y,x+12,y),haze)
    # Mirror the stepped lobes of the arch, with a second recessed lip.
    path = [(0,91),(12,91),(13,79),(17,70),(23,63),(30,60),(30,52),(33,46),
            (40,40),(48,38),(53,38),(55,32),(62,26),(70,23),(79,23),(85,17),
            (94,14),(107,12),(115,9),(120,5)]
    for s,a in [(1,0),(-1,239)]:
        for off,c in [(9,ink),(6,claret),(4,copper),(3,wood),(0,plum),(-4,rust),(-6,claret),(-13,plum)]:
            d.polygon([(a,0),(120,0)]+[(a+s*x,y+off) for x,y in reversed(path)],c)
        for x,y,r in [(14,16,11),(39,11,6),(11,43,7),(28,29,4),(60,8,4)]:
            u = a+s*x
            for h,col in [(r+2,claret),(r,wood),(r-2,plum)]:
                oval(d,u,y,h,h,col)
            jewel(d,u,y,r-2,r-2,rust)
            jewel(d,u,y,2,2,gold)
        u = a+s*7
        d.rectangle((u-7,83,u+7,166),ink)
        for dx,c in [(-5,claret),(-2,wood),(2,rust),(4,copper)]:
            d.line((u+s*dx,86,u+s*dx,163),c,2)
        for y in (82,92,151,161):
            d.rectangle((u-9,y,u+9,y+6),plum)
            d.line((u-9,y,u+9,y),gold)
            d.line((u-9,y+2,u+9,y+2),rust,2)
        for y in range(104,150,10):
            jewel(d,u,y,4,5,claret)
            jewel(d,u,y,2,3,gold)


def lantern(d,x):
    for r,c in [(22,plum),(18,claret),(15,wood),(12,rust)]:
        oval(d,x,90,r,r+4,c)
    d.line((x,53,x,76),rust)
    for y in (58,63,68,73,109,114):
        jewel(d,x,y,2,3,gold)
        d.point((x,y-1),cream)
    for r,c in [(13,ink),(11,rust),(9,gold)]:
        d.polygon([(x,71),(x-r,82),(x-r+2,100),(x,109),(x+r-2,100),(x+r,82)],c)
    d.rectangle((x-5,82,x+5,99),honey)
    for i in (-6,6):
        d.line((x+i,82,x+i,100),wood,2)
    for y in (80,99):
        d.rectangle((x-12,y,x+12,y+3),plum)
        d.line((x-10,y+1,x+10,y+1),copper)
        d.line((x-5,y+1,x+3,y+1),cream)
    jewel(d,x,77,2,3,cream)
    jewel(d,x,93,3,4,cream)


def rug(d):
    for y,c in [(163,rust),(165,wood),(168,claret),(174,wine),(192,claret),(204,plum),(211,ink),(232,plum)]:
        d.rectangle((0,y,239,239),c)
    for x in range(0,241,16):
        for y in (183,201,238):
            jewel(d,x,y,8,5,rust)
            jewel(d,x,y,6,4,plum)
            jewel(d,x,y,4,2,red)
            d.line((x-1,y,x+1,y),honey)
    for y in (175,190,195,207,234):
        d.line((0,y,239,y),rust)
        for x in range(0,240,6):
            d.line((x,y,x+2,y),gold)
    for x,s in [(64,-1),(175,1)]:
        jewel(d,x,221,4,4,copper)
        jewel(d,x,221,2,2,honey)
        d.line((x+s*8,221,x+s*34,221),wood)
        jewel(d,x+s*34,221,3,2,rust)
    for x in (65,140,183):
        oval(d,x,191,41,6,plum)
        oval(d,x,190,35,5,ink)


def tanpura(d):
    for x,y,r,c in [(66,165,30,ink),(66,165,28,wood),(65,163,26,rust),(63,161,24,honey),
                    (63,161,23,wine),(62,160,20,red),(58,156,15,coral),(58,157,12,copper)]:
        oval(d,x,y,r,r,c)
    for x,y in [(45,157),(47,150),(51,145),(57,141),(64,140),(82,158),(81,165),(78,171),(73,176),(66,179)]:
        jewel(d,x,y,1,2,honey)
    d.arc((39,137,93,191),12,83,copper,2)
    d.arc((39,137,93,191),120,161,coral,2)
    d.arc((48,146,78,176),180,255,honey,2)
    for x,y in [(56,150),(73,167)]:
        jewel(d,x,y,3,4,wine)
        jewel(d,x,y,1,2,honey)
    for w,c in [(23,ink),(19,gold),(15,wood),(12,claret)]:
        d.line((73,155,130,98),c,w)
    for x,y,s in [(105,123,-1),(111,117,1),(117,111,-1),(123,105,1)]:
        d.line((x,y,x+s*12,y+s*12),ink,5)
        d.line((x,y,x+s*12,y+s*12),rust,2)
        peg(d,x+s*12,y+s*12)
    for i in (-6,-2,2,6):
        d.line((57+i,171,128+i,100),honey if abs(i)==6 else copper)
    for x,y in [(58,170),(120,108),(130,98)]:
        d.line((x-7,y-7,x+7,y+7),ink,5)
        d.line((x-6,y-7,x+7,y+6),cream,2)
    jewel(d,50,178,4,4,gold)


def title():
    im = Image.new('RGB',(240,240),dusk)
    d = ImageDraw.Draw(im)
    haveli(d)
    rug(d)
    for x in (26,213):
        lantern(d,x)
    tanpura(d)
    pair = tabla()
    im.paste(pair,(107,118),pair)
    wordmark(im)
    return im


def bridge(d,x,y):
    d.line((x-5,y-7,x+5,y+7),ink,5)
    d.line((x-5,y-8,x+5,y+6),cream,2)


def neck(d,x,y,n,width,metal=False):
    end = x+3*n,y-2*n
    colors = (ink,honey,plum,lake,jade) if metal else (ink,gold,rust,wood,claret)
    for i,c in enumerate(colors):
        d.line((x,y,*end),c,width-3*i)
    return end


def courses(d,x,y,n,count):
    for i in range(count):
        v = 2*i-count+1
        d.line((x+v,y+v,x+v+3*n,y+v-2*n),cream if not i else honey)
    bridge(d,x,y)


def side_pegs(d,x,y,n):
    for i in range(n):
        s = 1 if i%2 else -1
        u,v = x-6*i,y+4*i
        for w,c in [(6,ink),(3,rust)]:
            d.line((u,v,u+10*s,v+15*s),c,w)
        peg(d,u+10*s,v+15*s)


def sarod(d):
    # Pale skin, tapering shoulders and a long polished fretless plate.
    for i,c in enumerate((ink,ink,wood,rust,honey,cream)):
        oval(d,127,108,27-i,25-i,c)
        d.polygon([(105+i,100),(116,86+i),(151,77+i),(161-i,93),(137,129-i)],c)
    oval(d,201,60,15,12,ink)
    oval(d,201,59,13,10,rust)
    side_pegs(d,206,55,6)
    neck(d,144,96,23,26,True)
    d.line((142,94,210,49),mint,3)
    for i in range(7):
        x,y = 156+i*6,101-i*4
        oval(d,x,y,2,2,ink)
        d.point((x,y),cream)
    d.line((105,123,128,107),wood,9)
    d.line((124,109,153,90),rust,10)
    courses(d,124,109,29,4)
    bridge(d,202,57)


def santoor(d):
    for inset,y,c in [(0,132,ink),(2,130,wood),(3,126,rust),(0,117,ink),(3,115,gold),(6,113,wood),(9,110,rust)]:
        a = 94+inset
        d.polygon([(a,y),(a+24,63+inset),(324-a-24,63+inset),(324-a,y)],c)
    for x in range(104,225,13):
        jewel(d,x,123,5,4,plum)
        jewel(d,x,123,2,2,honey)
    for i in range(10):
        y = 73+i*4
        a = 118-i*2
        d.line((a,y,324-a,y),claret,3)
        d.line((a,y-1,324-a,y-1),honey)
        for x in (a,324-a):
            oval(d,x,y,2,2,ink)
            d.point((x,y-1),cream)
        for x in (147-i,177+i):
            d.line((x,y,x+2,y-2),ink,3)
            d.line((x,y-2,x+2,y-2),cream)
    for s in (-1,1):
        path = [(162+s*x,y) for x,y in [(60,42),(54,48),(22,61),(12,72),(7,72)]]
        for w,c in [(7,ink),(4,copper),(1,cream)]:
            d.line(path,c,w)


def veena(d):
    # Main kudam, smaller supporting gourd, raised frets and recurved yali head.
    d.line((168,74,185,101),ink,12)
    d.line((168,74,185,101),rust,8)
    d.line((168,74,185,101),gold,3)
    for x,y,r in [(121,105,29),(185,106,16)]:
        for i,c in [(0,ink),(2,wood),(4,gold),(6,red),(9,wine),(12,rust)]:
            oval(d,x,y-i//3,r-i,r-i,c)
        d.arc((x-r+6,y-r+3,x+r-6,y+r-9),35,156,honey,2)
        jewel(d,x,y+r-10,4,3,cream)
    neck(d,124,104,26,21)
    side_pegs(d,196,56,4)
    for i in range(14):
        x,y = 142+4*i,92-8*i//3
        d.line((x-5,y-8,x+5,y+8),gold,2)
        d.point((x-5,y-8),cream)
    courses(d,118,108,28,3)
    for w,c in [(17,ink),(13,rust),(8,gold)]:
        d.line([(201,52),(210,49),(218,54),(220,68),(213,75)],c,w)
    peg(d,210,49)
    oval(d,219,57,3,3,ink)
    d.point((218,56),cream)
    d.line((214,69,223,65),ink,3)
    jewel(d,215,68,1,3,cream)


def bow(d,path,bells=False):
    for w,c in [(4,ink),(2,cream)]:
        d.line([path[0],path[-1]],c,w)
    for w,c in [(7,ink),(4,rust),(1,honey)]:
        d.line(path,c,w)
    if bells:
        for i in range(4):
            x,y = 199+i*7,92-i*4
            d.line((x,y,x,y+11),wood,2)
            peg(d,x,y+11)


def sarangi(d):
    for i,c in [(0,ink),(2,rust),(5,gold),(6,wood)]:
        d.rounded_rectangle((131+i,40+i,173-i,133-i),6,c)
    d.rectangle((138,46,166,63),claret)
    for y in (48,56,64):
        for x,s in [(132,-1),(172,1)]:
            d.line((x,y,x+s*9,y),ink,5)
            peg(d,x+s*9,y)
    for i,c in [(0,ink),(2,rust),(4,honey),(6,cream)]:
        pts = [(26-i,84+i),(25-i,93),(17-i,99),(25-i,110),(24-i,127-i),(15-i,134-i)]
        d.polygon([(152+x,y) for x,y in pts]+[(152-x,y) for x,y in reversed(pts)],c)
    for y in range(70,89,5):
        oval(d,166,y,2,2,ink)
        d.point((166,y),gold)
    for x in (147,152,157):
        d.line((x,49,x,128),rust,2)
        d.line((x,49,x,86),honey)
    for y in (65,108,125):
        d.rectangle((142,y,162,y+4),ink)
        d.line((144,y+1,160,y+1),gold)
    bow(d,[(111,127),(107,118),(125,106),(188,83),(207,82),(212,89)])


def shehnai(d):
    # A conical bore; draw each cross-section perpendicular to the pipe.
    for i in range(103):
        x,y = 218-i,48+i*2//3
        r = 3 if i<9 else 6+i//22+max(0,i-82)**2//26
        band = i in (9,10,14,15,32,33,78,79) or i>81
        colors = (ink,rust,gold,honey,cream) if band else (ink,claret,wood,rust,copper)
        for j,c in enumerate(colors):
            v = r*(5-j)//5
            d.line((x-v*2//3,y-v,x+v*2//3,y+v),c,2)
    for i in range(36,78,6):
        x,y = 218-i,48+i*2//3
        oval(d,x,y,3,3,gold)
        oval(d,x,y-1,3,3,ink)
    for w,c in [(21,ink),(17,gold),(13,wood),(10,ink)]:
        d.line((105,99,125,129),c,w)
    d.line((111,105,124,124),plum,4)


def ravanhatta(d):
    side_pegs(d,197,58,4)
    neck(d,122,108,29,15)
    for x,y,r,c in [(120,111,23,ink),(120,111,21,wood),(122,108,19,gold),(124,106,17,claret),(124,106,15,cream)]:
        oval(d,x,y,r,r,c)
    d.line((103,121,139,97),rust,5)
    courses(d,122,108,28,2)
    for i in range(6):
        d.line((148+i*6,90-i*4,154+i*6,98-i*4),wood,3)
        peg(d,154+i*6,98-i*4)
    bow(d,[(153,131),(155,117),(173,101),(202,87),(220,83),(223,90)],True)


def dotara(d):
    for i,c in [(0,ink),(2,rust),(4,wood),(6,gold),(7,cream)]:
        oval(d,124,108,26-i,26-i,c)
        d.polygon([(102+i,96),(110+i,78+i),(132,79+i),(147,70+i),(165-i,96),(148-i,117)],c)
    neck(d,143,95,21,18)
    side_pegs(d,197,59,4)
    courses(d,122,109,27,4)
    # Carved bird finial, downward beak.
    d.polygon([(194,49),(208,35),(221,39),(226,55),(218,50),(202,60)],ink)
    d.polygon([(198,49),(209,38),(219,41),(222,50),(218,47),(204,57)],gold)
    oval(d,212,44,3,3,ink)
    d.point((211,43),cream)
    for x,y in [(114,96),(134,117)]:
        jewel(d,x,y,4,6,wood)
        jewel(d,x,y,2,3,red)


def jaltarang(d):
    for x,y,r in [(162,69,13),(136,76,15),(188,76,14),(117,90,17),(207,90,15),(108,111,19),(215,111,17)]:
        for i,c in [(0,ink),(2,lake),(4,mint),(6,cream)]:
            oval(d,x,y,r-i,r+2-i,c)
        for i,c in [(0,ink),(2,cream),(4,lake),(5,jade)]:
            oval(d,x,y,r-i,(r-i)//2,c)
        d.line((x-r//2,y,x+1,y),mint,2)
        jewel(d,x,y+r-3,4,3,lake)
        d.point((x,y+r-3),cream)
    for s in (-1,1):
        for w,c in [(6,ink),(3,gold),(1,cream)]:
            d.line((162+s*8,130,162+s*21,87),c,w)


instruments = (sarod,santoor,veena,sarangi,shehnai,ravanhatta,dotara,jaltarang)
