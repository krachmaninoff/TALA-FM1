"""Build the seven-page TĀLA v1.3 reference, using embedded Barlow fonts.

Run from any directory:
    uv run --no-project --with reportlab --with pymupdf python -B tools/cheat_sheet.py

All paths default to this repository. Fonts come from the pinned fm1-base
checkout in README.md; alternatively pass --fonts DIR. Screens are native
240x240 browser canvas captures in docs/ (use the local two-player rehearsal
for Lobby, Signals and Phrases; never show a key). Capture art/title.png 4.3 s
after boot. --screen-source FILE imports a native 240x240 Compose capture,
decoding and re-encoding pixels without source metadata. No network, emulator,
firmware build or audio generation is needed. Outputs: TALA-Cheat-Sheet.pdf and
ignored build/guide-review/{page-*.png,extracted.txt,review.json} unless --no-review.

Content audited against src/tala.c, catalog.c, ensemble.c, screen.c,
pages.h, recorder.h, timeline.h, session.h, modulation.h, transport.c, courtyard.h,
group.h, room.c, web/rehearsal.html and platform/device/{app.c,panel.h,gestures.h,
menu.h,conductor.h,ensemble_host.h,radio.h}. Not hardware verification.
"""

from __future__ import annotations

import argparse
import html
import json
from pathlib import Path
import re
import sys
from PIL import Image
from reportlab.lib.utils import ImageReader

import pymupdf as fitz
from reportlab.lib.colors import HexColor
from reportlab.lib.pagesizes import A4
from reportlab.lib.styles import ParagraphStyle
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.pdfgen.canvas import Canvas
from reportlab.platypus import Paragraph


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'art'))
from instruments import wordmark
W, H = A4
M = 30
CW = W - 2 * M
GAP = 18
COL = (CW - GAP) / 2
INK = "#2c1b31"
PLUM = "#42243f"
PAPER = "#fff8eb"
CREAM = "#ffedcd"
GOLD = "#efbc65"
ROSE = "#923b50"
MUTED = "#705469"
LINE = "#e2cdb9"
WASH = "#f4e7d8"
TEAL = "#25665e"
VERSION = 'v1.3'
NAV = ('Controls', 'Perform', 'Steps / FX', 'Record', 'Library / MIDI', 'Sessions / Expression', 'Ensemble')
SCREENS = ('fill', 'live', 'drone', 'drums', 'fx', 'explore', 'expression', 'sessions',
           'recording', 'dub', 'backing', 'grid', 'compose', 'lobby', 'stage', 'signals', 'phrases')


def catalog():
    """Use actual released names; stop if the reference needs a new audit."""
    source = (ROOT / "src/catalog.c").read_text(encoding="utf-8")
    voices = re.search(r"labels\[T_VOICES\]=\{(.*?)\};", source, re.S)
    voices = re.findall(r'"([A-Z ]+)"', voices.group(1))
    patterns = re.findall(
        r'"([A-Z ]+)","[A-Z ]+","([0-9+]+)","[A-Z0-9]+"', source
    )
    choices = re.findall(r'\{"([A-Z ]+)",\d+,\{', source)
    melas = source.split("static const char *const melas[] = {", 1)[1].split("};", 1)[0]
    assert len(voices) == 13 and len(patterns) == 20
    assert len(choices) == 25 and len(re.findall(r'"[A-Z]+"', melas)) == 72
    return voices, patterns, choices


class Sheet:
    def __init__(self, path):
        self.c = Canvas(str(path), pagesize=A4, invariant=True, pageCompression=1,
                        initialFontName="Medium", initialFontSize=11.5)
        self.c.setTitle("TĀLA — FM-1 control & playing reference")
        self.c.setAuthor("TĀLA")
        self.c.setSubject(f"{VERSION} | Controls, backing, Compose, live recording, effects, MIDI input, sessions, expression and Ensemble")
        self.c.setCreator("TĀLA cheat_sheet.py / ReportLab")
        self.bounds = []
        self.page = 0

    @staticmethod
    def check_glyphs(text):
        plain = html.unescape(re.sub(r"<[^>]+>", " ", text))
        for font in ("Medium", "SemiBold", "Bold"):
            available = pdfmetrics.getFont(font).face.charToGlyph
            missing = {ch for ch in plain if not ch.isspace() and not available.get(ord(ch))}
            if missing:
                raise ValueError(f"Unsupported Barlow glyphs: {missing}")

    def rect(self, x, y, w, h, color):
        self.c.setFillColor(HexColor(color))
        self.c.rect(x, H - y - h, w, h, fill=1, stroke=0)

    def text(self, x, y, text, size=11.5, color=INK, font="Medium"):
        self.check_glyphs(text)
        width = pdfmetrics.stringWidth(text, font, size)
        if x < M - 0.1 or x + width > W - M + 0.1:
            raise ValueError(f"Page {self.page}: horizontal overflow: {text}")
        self.c.setFillColor(HexColor(color))
        self.c.setFont(font, size)
        self.c.drawString(x, H - y, text)

    def para(self, x, y, width, text, size=11.5, color=INK, leading=None, font="Medium"):
        self.check_glyphs(text)
        style = ParagraphStyle(
            "body", fontName=font, fontSize=size, leading=leading or size * 1.16,
            textColor=HexColor(color), spaceBefore=0, spaceAfter=0,
            splitLongWords=False,
        )
        text = re.sub(r'\bp\. (\d+)\b', r'<link href="#\1">p. \1</link>', text)
        p = Paragraph(text, style)
        _, height = p.wrap(width, H)
        if y + height > 794:
            raise ValueError(f"Page {self.page}: vertical overflow at {y + height:.1f}: {text}")
        for word in re.sub(r"<[^>]+>", " ", html.unescape(text)).split():
            if pdfmetrics.stringWidth(word, font, size) > width:
                raise ValueError(f"Unbreakable text in {width:.1f}pt: {word}")
        p.drawOn(self.c, x, H - y - height)
        self.bounds.append((self.page, round(x, 2), round(y, 2), round(width, 2), round(height, 2)))
        return y + height

    def section(self, x, y, width, title, tag=""):
        self.rect(x, y, 3, 14, ROSE)
        self.text(x + 10, y + 11.5, title, 15, ROSE, "Bold")
        if tag:
            tw = pdfmetrics.stringWidth(tag, "SemiBold", 9.5)
            self.text(x + width - tw, y + 10.5, tag, 9.5, TEAL, "SemiBold")
        return y + 22

    def rows(self, x, y, width, rows, key_width=66, size=11.5, gap=4):
        for key, desc in rows:
            a = self.para(x, y, key_width - 5, key, size, TEAL, font="Bold")
            b = self.para(x + key_width, y, width - key_width, desc, size)
            y = max(a, b) + gap
            self.rect(x, y - gap / 2, width, 0.4, LINE)
        return y

    def table(self, x, y, widths, rows, size=11.5, pad=5):
        for row_index, row in enumerate(rows):
            height = 0
            for width, cell in zip(widths, row):
                p = Paragraph(cell, ParagraphStyle(
                    "cell", fontName="Bold" if row_index == 0 else "Medium",
                    fontSize=size, leading=size * 1.14,
                ))
                height = max(height, p.wrap(width - 2 * pad, H)[1])
            height += 2 * pad
            self.rect(x, y, sum(widths), height, INK if row_index == 0 else WASH if row_index % 2 else PAPER)
            xx = x
            for col_index, (width, cell) in enumerate(zip(widths, row)):
                self.para(
                    xx + pad, y + pad, width - 2 * pad, cell, size,
                    GOLD if row_index == 0 else ROSE if col_index == 0 else INK,
                    leading=size * 1.14,
                    font="Bold" if row_index == 0 or col_index == 0 else "Medium",
                )
                xx += width
            y += height
        return y

    def header(self, number, title, subtitle):
        self.page = number
        self.c.bookmarkPage(str(number))
        self.c.addOutlineEntry(title, str(number))
        self.rect(0, 0, W, H, PAPER)
        self.rect(0, 0, W, 92, INK)
        self.rect(0, 92, W, 3, ROSE)
        self.rect(0, 95, W, 1, GOLD)
        mark = Image.new('RGB',(240,240),INK)
        wordmark(mark)
        self.picture(mark.crop((41,34,198,92)), M, 24, 110)
        self.rect(155,19,1,54,PLUM)
        self.text(172, 23, f'M-VAVE FM-1     /     {number:02}   OF   {len(NAV):02}', 10, GOLD, 'SemiBold')
        self.text(171, 53, title, 27, CREAM, 'Bold')
        self.text(172, 73, subtitle, 11.5, CREAM)
        for ref in re.finditer(r'page (\d+)', subtitle):
            x = 172 + pdfmetrics.stringWidth(subtitle[:ref.start()], 'Medium', 11.5)
            width = pdfmetrics.stringWidth(ref.group(), 'Medium', 11.5)
            self.c.linkRect('', ref[1], (x, H-78, x+width, H-61), thickness=0)
        for i in range(7):
            side = [2,3,3,5,3,3,2][i]
            self.c.saveState()
            self.c.translate(W-M-56+i*9,H-20)
            self.c.rotate(45)
            self.rect(-side/2,-side/2,side,side,GOLD if i in (0,3,6) else ROSE)
            self.c.restoreState()
        self.rect(M, 806, CW, 0.6, LINE)
        self.text(M, 823, f"TĀLA   /   {VERSION}", 9.5, MUTED, "SemiBold")
        labels = [f'{i:02} {label}' for i, label in enumerate(NAV, 1)]
        xx = M + 70
        used = sum(pdfmetrics.stringWidth(label, 'Bold' if i == number else 'Medium', 9.5)
                   for i, label in enumerate(labels, 1))
        gap = (W - M - xx - used) / (len(labels) - 1)
        assert gap >= 7, gap
        for i, label in enumerate(labels, 1):
            font = "Bold" if i == number else "Medium"
            self.text(xx, 823, label, 9.5, ROSE if i == number else MUTED, font)
            length = pdfmetrics.stringWidth(label, font, 9.5)
            self.c.linkRect("", str(i), (xx, H - 829, xx + length, H - 810), thickness=0)
            xx += length + gap

    def picture(self, image, x, y, width):
        height = width * image.height / image.width
        scaled = image.resize((4*image.width,4*image.height), Image.Resampling.NEAREST)
        self.c.drawImage(ImageReader(scaled), x, H-y-height, width, height)

    def screen(self, name, x, y, width, crop=None):
        image = Image.open(ROOT / 'docs' / (name+'.png')).convert('RGB')
        assert image.size == (240,240)
        if crop:
            image = image.crop(crop)
        self.rect(x-3,y-3,width+6,width*image.height/image.width+6,PLUM)
        self.picture(image,x,y,width)

    def finish_page(self):
        self.c.showPage()


def controls(s):
    """Draw the web player's panel in PDF coordinates; each control is a link."""
    s.header(1, 'Control map', 'Tap a control or page number to jump to the instructions. Hold = 0.6 s.')
    c = s.c
    mint = '#98f2d6'
    top = 111
    scale = CW / 1060

    def link(x, y, w, h, page):
        c.linkRect('', str(page), (x, H-y-h, x+w, H-y), thickness=0)

    def label(x, y, value, size, color=CREAM, font='Bold'):
        s.text(x-pdfmetrics.stringWidth(value, font, size)/2, y, value, size, color, font)

    def outline(x, y, w, h, radius, fill=INK, stroke=CREAM, weight=.8):
        c.setStrokeColor(HexColor(stroke)); c.setFillColor(HexColor(fill))
        c.setLineWidth(weight)
        c.roundRect(x, H-y-h, w, h, radius, stroke=1, fill=1)

    def cx(x): return M + x*scale
    def cy(y): return top + y*scale

    outline(M, top, CW, 640*scale, 15, INK, PLUM)
    outline(cx(18),cy(18),1024*scale,601*scale,14)
    for x in (38,1022):
        for y in (38,599):
            outline(cx(x)-1.5,cy(y)-1.5,3,3,1.5,INK,LINE,.5)
    outline(cx(306),cy(50),264*scale,264*scale,8)
    s.picture(Image.open(ROOT/'docs/fill.png').convert('RGB'),cx(318),cy(62),240*scale)
    label(cx(438),cy(341),'M-VAVE  FM-1',10)
    link(cx(306),cy(50),264*scale,264*scale,2)

    knobs = [(105,102,'MASTER','Volume',2),(220,102,'SELECT','Mode',2),
             (105,218,'PRESET','Voice',5),(220,218,'ALGO','Scale',5),
             (642,102,'K1','Sa',2),(748,102,'K2','Cycle',2),
             (854,102,'K3','Tempo',2),(960,102,'K4','Drums',2)]
    for u,v,control,action,page in knobs:
        x,y=cx(u),cy(v)
        label(x,y-18,control,9.3)
        c.setStrokeColor(HexColor(CREAM)); c.setLineWidth(.9)
        c.circle(x,H-y,13.4,stroke=1,fill=0)
        c.setStrokeColor(HexColor(GOLD)); c.setLineWidth(1.7)
        c.line(x-2,H-y+4,x-5,H-y+10)
        label(x,y+24,f'{action}  p. {page}',9,mint,'SemiBold')
        link(x-25,y-27,50,54,page)

    def button(x,y,w,name,action,page):
        outline(x-w/2,y,w,21,3.5,PLUM)
        label(x,y+14,name,9.3)
        label(x,y+32,action,8.7,mint,'SemiBold')
        label(x,y+42,f'p. {page}',8.5,GOLD)
        link(x-w/2-2,y-2,w+4,47,page)

    button(cx(105),cy(278),43,'OCT −','Down',5)
    button(cx(220),cy(278),43,'OCT +','Up',5)
    buttons=[('FX','Rack',3),('SEL','Action',3),('ENV','Bend',6),('LFO','Motion',6),
             ('EDIT','Lane',3),('GLO','Clock',5),('HOME','Exit',2),('SAVE','Undo',4),
             ('ARP','Drone',2),('SEQ','Fill',2),('PLAY','Start',4),('REC','Arm',4)]
    for i,entry in enumerate(buttons):
        button(cx(622+i%6*70),cy(180+98*(i//6)),30,*entry)

    outline(cx(52),cy(373),956*scale,209*scale,7,INK,ROSE)
    pitches='C C# D D# E F F# G G# A A# B'.split()
    white=0
    for note in range(53,80):
        name=pitches[note%12]+str(note//12-1)
        black='#' in name
        x=cx(91+(white-.5*black)*56.9)
        y=cy(388 if black else 454)
        h=(55 if black else 114)*scale
        outline(x-11,y,22,h,11,PLUM if black else INK)
        label(x,y+h-9,name,8.6 if black else 9.5)
        if not black: white+=1
    label(W/2,cy(607),'27 KEYS    /    MELODY & LIVE SPLIT    ·    p. 2',9,GOLD)
    link(cx(52),cy(373),956*scale,238*scale,2)

    def guide(x, y, title, rows):
        y=s.section(x,y,COL,title)
        for key,action,page in rows:
            s.text(x,y+11,key,10.8,TEAL,'Bold')
            assert pdfmetrics.stringWidth(action,'Medium',11)<COL-87, action
            s.text(x+62,y+11,action,11)
            s.text(x+COL-20,y+11,f'p. {page}',10.5,ROSE,'Bold')
            link(x,y-2,COL,18,page)
            s.rect(x,y+16,COL,.45,LINE)
            y+=20

    x2=M+COL+GAP
    guide(M,450,'Turn the knobs',[
        ('MASTER','Set overall volume',2),('SELECT','Choose mode or editor page',2),
        ('PRESET','Choose the lead instrument',5),('ALGO','Select a scale or Chromatic',5),
        ('K1 / K2','Set Sa and rhythm cycle',2),('K3 / K4','Set tempo and tabla level',2)])
    guide(x2,450,'Hold and combine',[
        ('ARP','Mix, Tanpura, Shruti and tuning',2),('EDIT','Record setup in Compose',4),
        ('SAVE','Sessions, favorites and presets',6),('LFO','Legato, slide, ornaments and touch',6),
        ('ENV + K1','Set the bend range, 1–7 semitones',6),('GLO','Open the Ensemble lobby',7)])
    guide(M,606,'Play and record',[
        ('PLAY','Start or stop the internal clock',4),('REC','Arm or punch in / out in Compose',4),
        ('SEQ / FILL','Cue or cancel a one-shot fill',2),('EDIT','Switch Compose lanes',3),
        ('SAVE','Undo one gesture or recording pass',4),('GLO','Choose the clock while stopped',5)])
    guide(x2,606,'Context and shortcuts',[
        ('SEL','Clear Drone or toggle the Live split',2),('SEL','Rest in Compose; KEY + SEL ties',3),
        ('SEL','Acknowledge a lost clock first',5),('FX','Open the rack; SEL toggles bypass',3),
        ('OCT − / +','Shift new notes up to three octaves',5),('HOME','Leave the editor or return to Riyaz',2)])
    s.rect(M,758,CW,34,PLUM)
    s.text(M+10,780,'PLAY + REC',13,GOLD,'Bold')
    s.text(M+84,779,'Together: silence everything. To record, release REC before tapping PLAY.',11.5,CREAM)
    link(M,758,CW,34,4)
    s.finish_page()


def performance(s):
    s.header(2, "Play & perform", "Turn SELECT to change modes. HOME closes an editor or returns to Riyaz.")
    y = s.section(M, 110, CW, "Quick start", "RIYAZ  /  INT")
    y = s.para(M, y, CW,
        "<b>01 ·</b> Set MASTER low. SELECT: Riyaz; GLO while stopped: INT.<br/>"
        "<b>02 ·</b> K1 tunes Sa (C2–B3). K2 picks a cycle. K3 sets 20–300 BPM. K4 sets tabla level. ARP adds backing.<br/>"
        "<b>03 ·</b> PLAY starts the rhythm. PRESET picks a sound; ALGO picks a scale. Play the keys; hold ENV to bend.")
    x = M+151
    w = CW-151
    s.rect(M,186,CW,155,PLUM)
    s.screen('fill',M+12,198,131)
    s.text(x+7,213,'FILL   /   Tap SEQ during playback',17,GOLD,'Bold')
    s.para(x+7,225,w-20,'Look for <b>FILL</b> in gold at the top right. Tap <b>SEQ</b> again to cancel. In any mode, the tabla adds a flourish over the <b>last two counts</b> and returns to the pattern on <b>sam</b> (count 1).',12,CREAM)
    for i in range(7):
        xx=x+7+i*36+(6 if i>=3 else 0)+(6 if i>=5 else 0)
        s.rect(xx,275,32,19,GOLD if i>=5 else INK)
        s.text(xx+13,289,str(i+1),12,INK if i>=5 else CREAM,'Bold')
    s.text(x+281,289,'RUPAK   /   3 + 2 + 2',10,GOLD,'Bold')
    s.para(x+7,301,w-20,'After the final subdivision, a late cue rolls to the next cycle. In stopped Compose, <b>SEQ</b> switches lanes instead.',11.5,CREAM)
    s.screen('backing',M+3,358,125)
    y = s.section(x,355,w,'Backing  /  Hold ARP','SELECT CHANGES PAGE')
    y = s.table(x,y,[65,91,77,74,w-307],[
        ['PAGE','K1','K2','K3','K4'],
        ['Mix','Tanpura level','Reed level','Tanpura pan','Reed pan'],
        ['Tanpura','Speed','Jawari','Decay','Human'],
        ['Shruti','Bellows speed','Depth','Beating','Brightness'],
    ],size=11,pad=3)
    end = s.para(x,y+6,w,'<b>Tap ARP</b> to hear Reed, Tanpura, Both or Off. <b>EDIT:</b> Pa / Ma / Ni / Sa. <b>ALGO:</b> global fine tuning (±100 cents). Read Sa in Hz at the bottom. HOME exits.',11.2)
    assert end < 489, end
    y = s.para(M,497,CW,'<b>Try Both:</b> pan tanpura left and reed right as shown. Set tanpura speed (50–200%) on the Tanpura page. Raise Jawari for more buzz or Human for variation. On Shruti, raise Depth to hear the bellows breathe.',11.4,TEAL)
    assert y < 534, y
    x = M+117
    for y,name,title,body in [
        (539,'drone','Drone  /  Build a sustained chord',
         '<b>Tap a key</b> to latch or release it. LATCH 2/4 means two of four slots are in use. <b>SEL</b> clears them all. PRESET changes the latched sound. Balance keys with K2 and backing with K3. <b>Drone K4</b> sets the repeat rate of latched plucked sounds only. Sustained sounds hold.'),
        (629,'live','Live  /  Split the keyboard',
         '<b>SEL</b> switches between 27 melody keys and seven low tabla pads with melody from C4 up, even during playback. <b>PAD</b> shows your stroke; <b>BOL</b> shows the automatic stroke. The lowest key lights TIN in gold. K4 sets drum level.'),
        (731,'explore','Explore  /  Roll a chord',
         '<b>PLAY:</b> hold notes for a rising, repeating eighth-note arpeggio with evolving timbre. <b>HELD</b> counts the keys in the roll. Release them all to end it. Play freely when stopped.')]:
        s.screen(name,M+3,y,98,crop=(0,36,240,175))
        top=s.section(x,y-2,CW-117,title)
        end=s.para(x,top,CW-117,body,11.3)
        assert end <= y+(78 if name=='drone' else 62), end
    for i,(note,bol) in enumerate(zip(('F3','F#3','G3','G#3','A3','A#3','B3'),('Tin','Na','Dhin','Dha','Ge','Ke','Ta'))):
        xx=M+i*(CW+3)/7
        s.rect(xx,696,(CW+3)/7-3,22,PLUM if i else INK)
        s.text(xx+8,711,note,11,GOLD,'Bold');s.text(xx+35,711,bol,11.5,CREAM,'SemiBold')
    s.finish_page()


def library(s, voices, patterns, choices):
    s.header(5,'Library & MIDI','Find a sound, count a cycle or sync to another instrument.')
    y = s.section(M, 110, CW, "13 synthesized lead sounds", "PRESET ORDER")
    y = s.para(M, y, CW, " · ".join(v.title() for v in voices), 11.8)
    y += 10
    y = s.section(M, y, CW, "20 rhythm cycles", "COUNTS  /  GROUPING")
    for i in range(10):
        for col, idx in enumerate((i, i + 10)):
            name, groups = patterns[idx]
            counts = sum(map(int, groups.split("+")))
            x = M + col * (COL + GAP)
            s.text(x, y + 10.5, name.title(), 11.2, INK, "SemiBold")
            detail = f"{counts}  /  {groups}"
            width = pdfmetrics.stringWidth(detail, "Medium", 11.2)
            s.text(x + COL - width, y + 10.5, detail, 11.2, MUTED)
        s.rect(M, y + 13.5, CW, 0.4, LINE)
        y += 15
    y += 8
    y = s.section(M, y, CW, "97 pitch choices", "EDIT SKIPS GROUPS IN RIYAZ, LIVE AND EXPLORE")
    y = s.para(M, y, CW,
        "<b>Chromatic + 24 named scales + all 72 Melakarta.</b> " +
        " · ".join(n.title() for n in choices[1:]) + ". "
        "Scales map consecutive panel keys to ascending degrees, relative to Sa (C4 key = Sa one octave up at OCT 0). "
        "Chromatic keeps the printed notes; K1 tunes the backing. These are pitch constraints, not full raga grammar.", 11.1)
    y = s.para(M,y+5,CW,'<b>OCT − / +</b> shifts new panel notes up to three octaves in either direction. In Riyaz, Live and Explore, <b>EDIT</b> jumps to the next scale group.',11.1,TEAL)
    y += 7
    y = s.para(M, y, CW,
        "<b>Voices:</b> live, loop and latched notes share five melodic voices. Backing and tabla are separate. "
        "Each pattern has a step phrase, live take and drum mutes. Hold SAVE to open Sessions, choose a slot and tap SAVE twice to store the set (p. 6). "
        "Mode changes release panel / loop notes and latches; backing / clock can continue.", 11.1, MUTED)
    midi(s,y+20)


def compose(s):
    s.header(3, "Step entry & effects", "Compose: stop to write steps. For live recording, turn to page 4.")
    y = s.section(M, 110, CW, "Melody  /  Write one count at a time", "STEP   /   STOPPED, FX CLOSED")
    image_width = 129
    s.screen('compose',M+3,y+3,image_width,crop=(0,36,240,178))
    s.para(M, y + 93, image_width+4,
           "<b>WRITE</b> = entry position<br/><b>LEN 3</b> = three counts of C4<br/><br/>Use the panel keys. MIDI notes record only in REC / DUB.", 11, MUTED)
    xx = M + image_width + 16
    end = s.rows(xx, y, W - M - xx, [
        ("Tap", "One note = one count. Release before the next separate entry."),
        ("Chord", "Overlap up to <b>three</b> keys within <b>90 ms</b> of the first attack; they share a gate."),
        ("Hold / SEL", "Hold: each full beat adds a count. Key(s) + SEL: one extra count per tap; the first tap stops automatic lengthening. Limit: <b>one cycle</b>, including ties across its boundary."),
        ("Rest", "With no entry held, SEL writes a silent count and advances. Entry wraps at the cycle length."),
        ("Bend", "Use ENV or the MIDI wheel <b>during step entry</b>. TĀLA captures the bend from the attack, including a bend already held. Live takes have a separate curve (p. 4)."),
    ], key_width=60, size=11.4, gap=4)
    y = max(end, y + 175) + 11
    s.screen('drums',M+3,y+3,129,crop=(0,15,240,178))
    s.para(M,y+104,132,'<b>Rupak</b> groups seven counts as 3 + 2 + 2. Try muting count 4.',11,MUTED)
    s.section(xx,y,CW-145,'Drums  /  Edit the cycle','EDIT TO SWITCH LANES')
    end = s.rows(xx, y+24, CW-145, [
        ("Playback", "PLAY loops steps and live notes together. In Auto, steps follow PRESET. K2 selects another pattern’s loop and mutes at the next cycle boundary while running."),
        ("Drum lane", "Press EDIT, or SEQ when stopped. In the example, keys 1–7 match Rupak’s seven counts. Tap a key to audition and mute or restore that count, including offbeats and fills."),
        ("Tap SAVE", "Undo the last step (including chord, ties and bend), drum edit, live pass or erase. One undo, no redo. Changing patterns clears undo. Hold SAVE for Sessions (p. 6)."),
    ], key_width=65, size=11.4, gap=3)
    y = max(y+134,end)+14
    y = s.section(M, y, CW, "Effects rack", "SIGNAL PATH   /   K1–K4")
    fx_top=y
    s.screen('fx',M+3,y+3,126,crop=(0,25,240,223))
    y = s.para(xx, y, CW-145,
        "<b>FX</b> opens / closes the rack; <b>HOME</b> closes it. <b>SELECT</b> changes page; <b>SEL</b> bypasses / restores that page, keeping its settings. "
        "The rack overrides SELECT, K1–K4 and SEL; <b>ENV + K1 still sets bend range</b>. "
        "Opening FX ends live capture. In Compose, audition without writing notes or changing mutes. Close FX to edit or undo. <b>REC in FX is panic.</b>", 11.5)
    y = s.para(xx,y+8,CW-145,'<b>Try it:</b> Delay is on, but LEVEL is 0%. Raise K1 to hear the echoes. Press SEL to compare with delay bypassed.',11.5,TEAL)
    y = max(y, fx_top+111)+10
    y = s.table(M, y, [100, 79, 74, 81, CW-334], [
        ['SIGNAL ORDER','K1','K2','K3','K4'],
        ['01   EQ','Low gain','Mid gain','High gain','Mid frequency · 250–4,000 Hz'],
        ['02   Chorus','Mix','Rate','Depth','Stereo width'],
        ['03   Phaser','Mix','Rate','Depth','Feedback'],
        ['04   Tremolo','Depth','Rate','Shape','Stereo width'],
        ['05A   Reverb','Level','Decay','Tone','Room / Hall / Plate'],
        ['05B   Delay','Level','Time','Feedback','Dual / Tape / Bounce'],
    ],size=11.2,pad=2.8)
    y = s.para(M,y+7,CW,'<b>Parallel sends:</b> Reverb and Delay both receive the signal after Tremolo. Their returns mix with the dry signal. EQ gains span ±12 dB. Delay time and modulation rates are independent of tempo.',11.2,MUTED)
    assert y<=794
    s.finish_page()


def recording(s):
    s.header(4, 'Record a live loop', 'Compose  /  Melody     •     Close FX and menus before you tap REC.')
    x, w = M + 165, CW - 165
    y = s.section(M,110,CW,'First take  /  Start from silence','INT CLOCK   /   EMPTY MELODY')
    s.screen('recording', M + 3, y + 3, 145)
    end = s.rows(x, y, w, [
        ('01  Arm','Stopped? Tap <b>REC</b> and release it. Look for <b>ARM</b>. Tap REC again to cancel. Pressing PLAY + REC together triggers panic.'),
        ('02  Start','Tap <b>PLAY</b>. Count along for one full cycle by default. When <b>IN</b> gives way to <b>BEAT 1</b>, start playing.'),
        ('03  Play','In <b>REC</b>, play the panel or MIDI keys. You hear notes immediately. The loop repeats them on the next lap.'),
        ('04  Listen','Tap <b>REC</b> to punch out. In <b>PLAY</b>, try another part without recording. Tap PLAY to stop and return to STEP.'),
    ], key_width=66, size=11.6, gap=6)
    y = max(y+151,end)+10
    y = s.para(M,y,CW,'<b>Read the timeline:</b> the red playhead is on beat 6. Gold marks each attack. Bar length shows duration; stacked bars show a chord. The line underneath traces the bend.',11.4,TEAL)
    y += 14
    s.rect(M,y,CW,76,PLUM)
    s.text(M+12,y+20,'TRY IT    /    Come in on count 4',14,GOLD,'Bold')
    for i in range(7):
        xx = W-M-210+i*27+(5 if i>=3 else 0)+(5 if i>=5 else 0)
        s.rect(xx,y+7,24,17,GOLD if i==3 else INK)
        s.text(xx+9,y+20,str(i+1),11,INK if i==3 else CREAM,'Bold')
    end = s.para(M+12,y+32,CW-24,'Choose <b>Rupak</b> (3 + 2 + 2). After the count-in, leave 1–2–3 empty. Play on 4. On 7, hold a note through <b>sam</b> and release it on 2. Listen for one smooth note across the wrap. A hold can last up to one cycle.',11.7,CREAM)
    assert end<=y+72, end
    s.screen('dub',W-M-116,y+93,113,crop=(8,37,232,59))
    y = s.section(M,y+92,CW,'Punch in  /  Add or correct a part')
    y = s.rows(M,y,CW,[
        ('REC / DUB','While playing, tap <b>REC</b> to punch in immediately. <b>DUB</b> means a melody already exists. Tap REC again to punch out. You can keep playing between passes.'),
        ('Correction','Match the <b>pitch, patch and onset</b> of a live note to replace just that event. Try a softer attack or a longer hold. A different pitch, patch or start time adds a note.'),
        ('Expression','Live notes keep their velocity, length and preset. Bend with ENV or the MIDI wheel while playing. All live notes in the cycle share one pitch curve.'),
        ('Tap SAVE','Undo the <b>whole pass</b>, even if you played several laps. To store the result, stop and hold SAVE (p. 6).'),
    ], key_width=82, size=11.5, gap=5)
    y = s.section(M,y+14,CW,'Record setup  /  Hold EDIT in Compose','HOME TO EXIT')
    s.screen('grid',M+3,y+3,145)
    end = s.rows(x,y,w,[
        ('K1  Grid','Snap new notes to 1/4, 1/8, <b>1/16</b> (default) or 1/8T (triplets). <b>Off</b> keeps clock resolution: 24 pulses per quarter note (24 PPQN).'),
        ('K2  Count in','<b>Cycle</b> (default), <b>4 Beats</b> (four clicks) or <b>Off</b> for an immediate start.'),
        ('K3  Loop voice','<b>Auto:</b> live notes keep their sounds; steps follow PRESET. Choose <b>1–13</b> to override both (Bansuri here).'),
        ('K4  Erase','Stop. Choose <b>Melody</b> (steps + live notes and bends) or <b>Drum edits</b> (mutes). Tap <b>SEL twice</b> within 3.5 seconds. HOME, then tap SAVE to undo.'),
    ], key_width=75, size=11.4, gap=5)
    y = max(end,y+151)+12
    y = s.para(M,y,CW,'<b>FULL</b>   /   Each cycle holds up to <b>96 live notes</b> and <b>96 bend points</b>. Session space is shared across patterns. Save regularly and check for SAVED (p. 6).',11.4,ROSE)
    assert y <= 794, y
    s.finish_page()


def midi(s,y):
    y = s.section(M, y, CW, "MIDI input & clock", "USB DEVICE / TRS INPUT")
    y = s.rows(M, y, CW, [
        ("Notes", "Both ports, all 16 channels: Note On / Off (zero velocity = off). Panel scales, octave, split and latches do not remap MIDI. Compose records MIDI notes and velocity in <b>REC / DUB</b>, not STEP."),
        ("Expression", "CC64 sustain is per port / channel. Pitch wheel is fixed <b>±2 semitones</b>; CC1 or channel pressure controls shared expression. Bend / expression are shared across channels and inputs, not per-note MPE."),
        ("Programs", "Program Change 0–12 selects the sounds listed above (some controllers use 1–13). CC123 releases that channel; CC120 or MIDI Reset performs global panic."),
        ("Clock", "Stopped: GLO selects INT, USB or TRS. Only the selected external input supplies 24 PPQN clock and Start / Stop / Continue. Arm with REC, then send Start. PLAY stops locally. K3 cannot set external tempo."),
        ("Position", "Start resets to cycle start; Continue resumes. Send Song Position Pointer <b>while stopped</b>, then Continue: one SPP unit = six clock ticks (one sixteenth note); 24 ticks = one pattern count."),
        ("LOST / POS?", "Clock loss stops sequencing. Exit any editor, then tap SEL to acknowledge LOST. This does not restart playback. Restore clock and send a fresh Start to realign, or use stopped SPP + Continue."),
    ], key_width=66, size=11.2, gap=3)
    y += 3
    y = s.para(M, y, CW,
        "MIDI input / clock following only; no MIDI output / thru, Bluetooth or USB audio.", 10.7, MUTED)
    y = s.para(M, y+14, CW,
        '<b>Playing with others?</b> Tap GLO to select INT before joining. Hold GLO to open the Ensemble lobby (p. 7). '
        'The host sets the group tempo. Leave the room before switching back to USB or TRS clock.', 11.2, TEAL)
    assert y <= 794, f"Library page ends at {y:.1f}"
    s.finish_page()


def sessions(s):
    s.header(6, 'Sessions & expression', 'Save a complete set, recall a favorite pair or shape a phrase.')
    x, w = M + 146, CW - 146
    y = s.section(M, 110, CW, 'Sessions  /  Hold SAVE for 0.6 s, then release', 'HOME TO CANCEL / EXIT')
    s.screen('sessions', M + 3, y + 3, 125)
    end = s.rows(x, y, w, [
        ('Prepare', 'Stop, release all notes and lower MASTER before recall.'),
        ('SELECT', 'Select one of <b>three slots</b>. Name it with <b>K1</b> (cursor) and <b>K2</b> (character).'),
        ('SAVE ×2', 'Check the write or overwrite prompt. Tap again within <b>3.5 seconds</b>. Look for <b>SAVED</b>.'),
        ('SEL ×2', 'Tap twice within <b>3.5 seconds</b> to recall. Here, one more tap loads AIR. Check for <b>LOADED</b>.'),
    ], key_width=60, gap=4)
    y = max(y + 131, end) + 10
    y = s.para(M, y, CW, '<b>Each slot:</b> steps, live takes, loop voices and mutes for 20 patterns, plus record settings, tuning, backing, instrument, FX, expression, scale, rhythm and favorites. <b>FAILED:</b> edits not saved. Dense sets can exceed slot space.',11.2)
    y = s.para(M, y + 5, CW, '<b>Silent startup:</b> the last saved session loads stopped, drones off. Recall it to restore backing. Power-off loses unsaved edits, held notes and undo.',11.2,TEAL)
    y = s.table(M, y + 10, [104, 151, CW - 255], [
        ['EDIT cycles pages', 'SELECT chooses', 'Save the session to keep these changes'],
        ['Favorites', '4 scale / rhythm pairs', 'Tap SAVE to pin the current pair. Tap SEL to recall.'],
        ['Factory', 'Practice, Air, Pluck or Bowed', 'Tap SEL twice within 3.5 s to apply a setup. Your compositions and favorites stay intact.'],
    ], size=11.2, pad=4)
    y = s.section(M, y + 14, CW, 'Expression  /  Hold LFO for 0.6 s', 'TAP LFO OR HOME TO EXIT')
    s.screen('expression', M + 3, y + 3, 125)
    end = s.rows(x, y, w, [
        ('K1 / K2', '<b>K1:</b> Poly, Legato or Slide. <b>K2:</b> glide time in Slide only, 0–1,000 ms in 10 ms steps.'),
        ('SELECT', 'Off, Andolan (slow sway), Gamak (stronger oscillation) or Vibrato. <b>K3 / K4:</b> ornament depth / rate.'),
        ('ALGO', 'Normal, Soft, Firm or fixed 100. MIDI stays polyphonic and keeps incoming velocity.'),
        ('PRESET', 'Change instrument. Hold <b>ENV</b> to bend up, then release to return. <b>ENV + K1:</b> set the range from 1 to 7 semitones.'),
    ], key_width=60, gap=4)
    y = max(y + 131, end) + 8
    y = s.para(M, y, CW, '<b>Riyaz / Live:</b> Legato and Slide favor the newest panel note. Try Bansuri at 180 ms in Slide. Overlap two keys, then lift the newer finger to glide back. Release both for a fresh attack.', color=TEAL)
    y = s.section(M,y+17,CW,'Panel velocity','ALGO   /   EXPRESSION')
    y = s.table(M,y,[84,CW-84],[['CURVE','How the built-in keys respond'],
        ['Normal','Use the standard panel response.'],['Soft','Bring out light touches with less finger pressure.'],
        ['Firm','Keep light touches quieter and lean into accents.'],['Fixed 100','Every note starts at the same velocity.']],size=11.5,pad=5)
    assert y <= 794, y
    s.finish_page()


def ensemble(s):
    s.header(7, 'Ensemble', 'Share timing, cues and phrases. Each player makes sound locally. No audio streaming.')
    s.rect(M, 110, CW, 66, PLUM)
    s.text(M+11, 129, '2-player rehearsal  /  Web only', 14, GOLD, 'Bold')
    s.text(W-M-142, 128, 'ONE TAB   /   NO WI-FI OR MIDI', 10, CREAM, 'SemiBold')
    end = s.para(M+11, 136, CW-22,
        '<b>Enable both players.</b> Use the numbered buttons: <b>1 Host</b> (A), <b>2 Join</b> (B), <b>3 Confirm</b> (A), <b>4 Ready</b> (B), '
        '<b>5 Play / stop</b> (A). Click A or B to direct the keyboard. Use <b>Home</b> to play and <b>Menu</b> to return.', 11.5, CREAM)
    assert end < 173

    x, w = M+145, CW-145
    y = s.section(M,190,CW,'Wi-Fi mode  /  Lobby','FM-1   /   TAP GLO FOR INT   /   HOLD GLO FOR 0.6 S')
    s.screen('lobby', M+3, y+3, 125)
    end = s.rows(x, y, w, [
        ('Connect', 'Stop on <b>INT</b> and disarm REC on both units. SELECT <b>HOST</b> or <b>JOIN</b>, tap SEL. Host: hold ARP for the four-character code.'),
        ('Guest', 'SELECT the network, tap SEL. Set one character per knob, <b>K1–K4</b> from left to right. Tap <b>SEL once</b> to join.'),
        ('Host', 'Select <b>ASK</b> and tap <b>SEL</b> to approve. To remove a guest, select their seat and tap ENV twice.'),
        ('PLAY', 'Guest: tap once. Host: wait for <b>READY TO START</b>, then tap PLAY. Tap again to queue <b>END</b>. <b>On an active guest, PLAY leaves.</b>'),
    ], key_width=53, size=11.2, gap=4)
    y = max(y+131, end)+6
    y = s.para(M,y,CW,'<b>EDIT</b> cycles six pages. <b>HOME</b> shows the instrument. Hold <b>GLO</b> to return. <b>SAVE twice</b> in Lobby leaves. <b>REC</b> in the menu is panic.',11.3,TEAL)

    y = s.section(M,y+13,CW,'Circle & Practice  /  Set up a round','HOST: SEL TO APPLY')
    y = s.table(M,y,[72,109,91,97,77,CW-446],[
        ['PAGE','SELECT','K1','K2','K3','K4'],
        ['Circle','—','Tabla player','Drone player','Scale lock','Local guide'],
        ['Practice','Style','Span: 1 / 2 / 4','Local capture','BPM','Tāla'],
    ],size=11.2,pad=3.5)
    y = s.para(M,y+5,CW,'<b>GUIDE</b> lets you hear local backing even if another player covers it. Leave it off on shared speakers. '
        'In <b>JUGALBANDI</b>, trade the lead every 1, 2 or 4 cycles. <b>CAPTURE</b> keeps your last nonempty cycle on your turn.',11.3)

    y += 14
    s.screen('stage',M+3,y+3,125)
    top = s.section(x,y,w,'Live stage  /  Your first duet','SEL PASSES THE LEAD')
    end = s.para(x,top,w,'Play on <b>YOUR TURN</b> or <b>ANSWER</b>. <b>LISTEN</b> mutes keys, pads and MIDI notes. Press again on your turn. Choose <b>Free</b> to play together.',11.2)
    end = s.para(x,end+4,w,'<b>Signals:</b> tap SEQ for FILL. Hold SEQ, SELECT Fill, Break, Return, Solo, Swap or End (host only). K1 targets Solo/Swap. SEL sends.',11.2)
    end = s.para(x,end+4,w,'<b>Sections:</b> SELECT A–D. K1 picks a local pattern of matching length. SAVE maps it. Host SEL cues it.',11.2)

    y = max(end,y+131)+13
    s.screen('phrases',M+3,y+3,125)
    top = s.section(x,y,w,'Phrases  /  Pass a turn','MEMORY ONLY')
    end = s.para(x,top,w,'<b>K1</b> chooses YOUR TURN or INBOX. Turn <b>SELECT</b> to an action and tap <b>SEL</b>. '
        '<b>SHARE</b> sends the selected phrase. During play, choose INBOX and <b>LISTEN</b> to hear it next cycle. <b>REPEAT</b> loops it; <b>ANSWER</b> captures a reply. '
        '<b>REVOICE</b> uses your preset. <b>TRANSPOSE</b> follows Sa plus K2 (±24 semitones). <b>CLEAR</b> empties the selected source.',11.3)
    end = s.para(x,end+6,w,'<b>Before leaving:</b> wait for the host’s <b>END</b>. Stay linked. Press HOME. In <b>stopped Compose</b>, match the cycle length. Return to Phrases, pick the source and choose <b>KEEP</b> to replace the live take or <b>LAYER</b> to add to it. Tap <b>SEL twice</b> within 3.5 s. Leave, then save your session (p. 6).',11.3,TEAL)
    assert max(end,y+131) <= 794, end
    s.finish_page()


def verify_and_preview(output, review, bounds):
    if review:
        review.mkdir(parents=True, exist_ok=True)
    with fitz.open(output) as doc:
        assert len(doc) == len(NAV) == 7
        assert [item[2] for item in doc.get_toc()] == list(range(1, len(doc)+1))
        fonts = {}
        texts = []
        sizes = set()
        for i, page in enumerate(doc):
            assert abs(page.rect.width - W) < 0.01 and abs(page.rect.height - H) < 0.01
            links = page.get_links()
            assert all(link['kind'] == fitz.LINK_GOTO and 0 <= link['page'] < len(doc) for link in links)
            assert [link['page'] for link in links if link['from'].y0 >= 806] == list(range(len(doc)))
            targets = [link['page'] for link in links if link['from'].y0 < 806]
            if not i:
                assert len(targets)==8+14+2+24+1
                assert set(targets) == set(range(1,len(doc)))
            else:
                refs = re.findall(r'\b(?:p\.|page) (\d+)\b', page.get_text())
                assert targets == [int(ref)-1 for ref in refs], (i+1, targets, refs)
            for entry in page.get_fonts(full=True):
                xref, ext, _, base, *_ = entry
                assert xref and ext == "ttf", f"Font not embedded: {entry}"
                fonts[base] = len(doc.extract_font(xref)[3])
            text = page.get_text()
            assert VERSION in text and 'TĀLA' in text
            texts.append(text)
            assert "\ufffd" not in text
            for block in page.get_text("dict")["blocks"]:
                for line in block.get("lines", []):
                    for span in line["spans"]:
                        x0, y0, x1, y1 = span["bbox"]
                        sizes.add(round(span["size"], 2))
                        assert x0 >= M - 1 and x1 <= W - M + 1, span
                        assert 0 < y0 < y1 < H, span
            if review:
                page.get_pixmap(matrix=fitz.Matrix(1.7, 1.7), alpha=False).save(review / f"page-{i + 1}.png")
        content = "\n".join(texts)
        normalized = " ".join(content.split())
        voices, patterns, choices = catalog()
        for label in voices + [name for name, _ in patterns] + choices:
            assert label.title() in normalized, f"Missing released catalog entry: {label}"
        public = content + json.dumps(doc.metadata, ensure_ascii=False)
        assert not re.search(r'(?i)[a-z]:\\|/users/|/home/|appdata|file://|localhost|127\.0\.0\.1', public)
        assert set(re.findall(r'v\d+\.\d+(?:\.\d+)?', public)) == {VERSION}
        for page, markers in [
            (1, ('Control map', 'PLAY + REC', 'Record setup', 'M-VAVE FM-1', 'LFO', 'SEQ / FILL')),
            (3, ('SIGNAL ORDER', '05A Reverb', '05B Delay', 'Parallel sends')),
            (2, ('Hold ARP', 'Jawari', 'Shruti', '±100 cents', 'Drone K4')),
            (4, ('ARM', 'DUB', 'pitch, patch and onset', 'whole pass', '1/8T', '24 PPQN',
                 '96 live notes', '96 bend points', 'Loop voice', 'SEL twice')),
            (6, ('Panel velocity', 'Fixed 100', 'Expression')),
            (7, ('Ensemble', 'No audio streaming', '2-player rehearsal', 'Wi-Fi mode', 'four-character code', 'READY TO START', 'Lobby', 'Circle',
                 'GUIDE', 'Practice', 'Signals', 'Sections', 'Phrases', 'MEMORY ONLY', 'active guest, PLAY leaves',
                 'stopped Compose', 'KEEP', 'LAYER', 'SEL twice')),
        ]:
            for marker in markers:
                assert marker in ' '.join(texts[page-1].split()), marker
        assert 'migration' not in content.lower() and 'backup' not in content.lower()
        for required in ('three slots', '3.5 seconds', 'Silent startup', 'Factory', 'Favorites', 'Legato'):
            assert required in ' '.join(texts[5].split()), required
        for required in ("MASTER", "ENV", "FILL", "90 ms", "last two counts", "Song Position Pointer", "±2", "Melakarta", "REC", "no MIDI output"):
            assert required in normalized, f"Missing coverage marker: {required}"
        assert len(fonts) == 3
        print(f"Verified {len(doc)} A4 pages, {sum(len(p.get_links()) for p in doc)} links, {len(fonts)} embedded fonts, text bounds and coverage")
        if not review:
            return
        (review / "review.json").write_text(json.dumps({
            "pages": len(doc), "page_points": list(A4), "embedded_fonts_bytes": fonts,
            "text_sizes_pt": sorted(sizes), "smallest_label_pt": min(sizes),
            "checks": ["A4 / 7 pages", "seven navigation destinations per page", "embedded TTF fonts",
                       "text bounds", "Barlow glyph coverage", "required coverage markers",
                       "all released sound / pattern / named-scale entries", "no local paths in text or metadata"],
            "coverage": {
                "controls": ["SELECT", "PRESET", "ALGO", "K1", "K2", "K3", "K4", "MASTER",
                             "27 keys", "HOME", "SEL", "EDIT", "LFO", "OCT -/+", "PLAY", "REC",
                             "ARP", "ENV", "ENV + K1", "SEQ / FILL", "SAVE", "GLO", "FX"],
                "sounds": voices, "patterns": patterns,
                "pitch_choices": {"chromatic": 1, "named_scales": 24, "melakarta": 72},
                "details": ["all five modes", "all six FX knob maps", "fill / late cue / cancel",
                            "Backing mix / tanpura / shruti / global tuning",
                            "Compose chords / ties / entry bends / gesture undo / drum mutes",
                            "Recording / count-in / grid / punch / correction / loop voice / erase / limits",
                            "MIDI input / expression / sustain / programs / clock / stopped SPP / loss",
                             "Sessions / Favorites / Factory / Expression / panel velocity",
                             "Ensemble / local rehearsal / optional Wi-Fi / cues / phrase handoff / sections"],
                "source_audit": ["src/tala.c", "src/catalog.c", "src/ensemble.c", "src/screen.c",
                                 "src/modulation.h", "src/transport.c", "platform/device/app.c",
                                 "platform/device/panel.h", "platform/device/menu.h", "src/pages.h",
                                 "src/session.h", "src/expression.h", "src/recorder.h", "src/timeline.h",
                                 "platform/device/gestures.h", "src/courtyard.h", "src/group.h", "src/room.c",
                                 "platform/device/conductor.h", "platform/device/ensemble_host.h",
                                 "platform/device/radio.h", "web/rehearsal.html", "README.md"],
            },
            "content_boxes": bounds,
            "limitations": ["Source audit, not hardware validation", "Page PNGs require visual review"],
        }, indent=2), encoding="utf-8")
        (review / "extracted.txt").write_text(content, encoding="utf-8")
    print(f"PDF: {output} ({output.stat().st_size:,} bytes)")
    print(f"Previews and checks: {review}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    reviews = parser.add_mutually_exclusive_group()
    reviews.add_argument('--review', type=Path, default=ROOT / 'build/guide-review')
    reviews.add_argument('--no-review', dest='review', action='store_const', const=None,
                         help='Verify the PDF without writing review files')
    parser.add_argument('--import-screens', type=Path, help='Directory of named native browser captures')
    parser.add_argument("--fonts", type=Path, default=ROOT / "build/fm1-base/assets/fonts")
    parser.add_argument("--screen-source", type=Path, help="Existing real 240x240 Compose screenshot; import pixels without metadata")
    args = parser.parse_args()
    for name in ("Medium", "SemiBold", "Bold"):
        path = args.fonts / f"BarlowSemiCondensed-{name}.ttf"
        if not path.is_file():
            parser.error(f"Missing {path.name}. Use the README’s pinned fm1-base checkout or --fonts DIR.")
        pdfmetrics.registerFont(TTFont(name, str(path)))
        pdfmetrics.registerFontFamily(name, normal=name, bold="Bold", italic=name, boldItalic="Bold")
    voices, patterns, choices = catalog()
    if args.screen_source:
        pix = fitz.Pixmap(str(args.screen_source))
        if (pix.width, pix.height) != (240, 240):
            parser.error("The screen source must be a native 240x240 capture.")
        docs = ROOT / "docs"
        docs.mkdir(exist_ok=True)
        fitz.Pixmap(fitz.csRGB, pix).save(docs / "compose.png")
    if args.import_screens:
        for name in SCREENS:
            if name == 'compose' and args.screen_source:
                continue
            image=Image.open(args.import_screens / (name+'.png')).convert('RGB')
            assert image.size==(240,240)
            image.info.clear()
            image.save(ROOT/'docs'/(name+'.png'))
    output = ROOT / "TALA-Cheat-Sheet.pdf"
    s = Sheet(output)
    controls(s)
    performance(s)
    compose(s)
    recording(s)
    library(s, voices, patterns, choices)
    sessions(s)
    ensemble(s)
    s.c.save()
    verify_and_preview(output, args.review, s.bounds)


if __name__ == "__main__":
    main()
