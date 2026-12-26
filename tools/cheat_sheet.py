"""Build the five-page v1.1 reference, using embedded Barlow fonts.

Run from any directory:
    uv run --no-project --with reportlab --with pymupdf python -B tools/cheat_sheet.py

All paths default to this repository. Fonts come from the pinned fm1-base
checkout in README.md; alternatively pass --fonts DIR. Screens are native
captures in docs/. --screen-source FILE imports a native 240x240 Compose capture,
decoding and re-encoding pixels without source metadata. No network, emulator,
firmware build or audio generation is needed. Outputs: TALA-Cheat-Sheet.pdf and
ignored build/guide-review/{page-*.png,extracted.txt,review.json}.

Content audited against src/tala.c, catalog.c, ensemble.c, screen.c,
modulation.h, transport.c and platform/device/{app.c,panel.h}. This is a
released-source reference, not a claim of physical hardware verification.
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
        self.c.setSubject("v1.1 • Controls, performance, Compose, effects, MIDI input, sessions and expression")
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
        self.text(172, 23, f'M-VAVE FM-1     /     0{number}   OF   05', 10, GOLD, 'SemiBold')
        self.text(171, 53, title, 27, CREAM, 'Bold')
        self.text(172, 73, subtitle, 11.5, CREAM)
        for i in range(7):
            side = [2,3,3,5,3,3,2][i]
            self.c.saveState()
            self.c.translate(W-M-56+i*9,H-20)
            self.c.rotate(45)
            self.rect(-side/2,-side/2,side,side,GOLD if i in (0,3,6) else ROSE)
            self.c.restoreState()
        self.rect(M, 806, CW, 0.6, LINE)
        self.text(M, 823, "v1.1  •  PLAYING REFERENCE", 9.3, MUTED, "SemiBold")
        labels = ["01 Controls", "02 Performance", "03 Compose / FX", "04 Library / MIDI", "05 Sessions / Expression"]
        xx = W - M - sum(pdfmetrics.stringWidth(label, 'Bold' if i == number else 'Medium', 9.5)
                         for i, label in enumerate(labels, 1)) - 15 * (len(labels) - 1)
        for i, label in enumerate(labels, 1):
            font = "Bold" if i == number else "Medium"
            self.text(xx, 823, label, 9.5, ROSE if i == number else MUTED, font)
            length = pdfmetrics.stringWidth(label, font, 9.5)
            self.c.linkRect("", str(i), (xx, H - 829, xx + length, H - 810), thickness=0)
            xx += length + 15

    def picture(self, image, x, y, width):
        height = width * image.height / image.width
        scaled = image.resize((4*image.width,4*image.height), Image.Resampling.NEAREST)
        self.c.drawImage(ImageReader(scaled), x, H-y-height, width, height)

    def screen(self, name, x, y, width):
        image = Image.open(ROOT / 'docs' / (name+'.png')).convert('RGB')
        assert image.size == (240,240)
        self.rect(x-3,y-3,width+6,width+6,PLUM)
        self.picture(image,x,y,width)

    def finish_page(self):
        self.c.showPage()


def controls(s):
    s.header(1, "Control map", "Hold LFO or SAVE for 0.6 seconds to open an editor. HOME exits.")
    s.rect(M, 108, CW, 25, PLUM)
    s.para(M + 9, 113, CW - 18,
           "<b>SELECT</b> is the mode rotary. <b>SEL</b> is a separate action button. The rotaries have no press action.",
           11.5, CREAM)
    x2 = M + COL + GAP
    y = s.section(M, 145, COL, "Navigate & choose")
    left = s.rows(M, y, COL, [
        ("SELECT", "Choose Riyaz, Drone, Live, Compose or Explore. <b>FX open:</b> choose FX page."),
        ("PRESET", "Choose one of 13 lead / latched sounds."),
        ("ALGO", "Choose Chromatic or a scale (97 choices)."),
        ("EDIT", "<b>Drone:</b> cycle Pa / Ma / Ni / Sa backing interval, with FX closed. <b>Compose:</b> switch Melody / Drums. <b>Other modes:</b> skip scale groups."),
        ("HOME", "Close editor / FX first, then return to Riyaz."),
        ("OCT − / +", "Shift new panel notes −3 to +3 octaves."),
        ("LFO", "<b>Tap:</b> toggle motion. <b>Hold:</b> Expression (p. 5)."),
        ("KEY MODES", "<b>Drone:</b> latch / release. <b>Live split:</b> tabla pads. <b>Compose:</b> notes / chords or beat mutes. <b>Explore running:</b> held-note roll."),
    ], size=11.2, gap=3)
    y = s.section(x2, 145, COL, "Sound & transport")
    right = s.rows(x2, y, COL, [
        ("27 KEYS", "Play the scale / sound; latch, split or edit in the relevant mode (p. 2–3)."),
        ("MASTER", "Overall output volume, in every mode."),
        ("PLAY", "<b>INT:</b> start / stop sequence. <b>USB / TRS:</b> stop locally; restart from sender. Drones / held notes can continue."),
        ("REC", "<b>Panic:</b> silence all audio / tails; stop transport; clear held notes, backing and latches. Hold to suppress panel / MIDI; release to play."),
        ("ARP", "Cycle backing: Off / Reed / Tanpura / Both. Works without PLAY."),
        ("ENV", "Hold to bend smoothly upward; release to return."),
        ("ENV + K1", "Bend range 1–7 semitones (default 2), even in FX. Release ENV for normal K1."),
    ], size=11.2, gap=2)
    y = max(left, right) + 8
    y = s.section(M, y, CW, "Four contextual knobs", "FX CLOSED")
    y = s.table(M, y, [40, 254, CW - 294], [
        ["KNOB", "RIYAZ / LIVE / COMPOSE / EXPLORE", "DRONE"],
        ["K1", "Sa / backing tonic: C2–B3 (MIDI 36–59)", "Sa / backing tonic: C2–B3"],
        ["K2", "20 cycles; running: queue for next cycle boundary", "Latched-key level: 0–100%"],
        ["K3", "Internal tempo: 20–300 BPM; external: read-only", "Backing level: 0–100%"],
        ["K4", "Drum level: 0–100% (patterns and live pads)", "Tanpura / latched-pluck rate: 50–200%"],
    ], size=11, pad=3)
    y += 9
    yy = s.section(M, y, COL, "Action buttons")
    a = s.rows(M, yy, COL, [
        ("SEQ / FILL", "Running: cue / cancel a one-shot fill. Stopped Compose: change lanes. Other stopped modes: arm / cancel fill."),
        ("SAVE", "<b>Tap:</b> undo one Compose gesture (FX closed). <b>Hold:</b> Sessions (p. 5)."),
        ("GLO", "Stopped: INT / USB / TRS clock source."),
    ], size=11.1, gap=3)
    yy = s.section(x2, y, COL, "SEL: context & priority", "EDITORS CLOSED")
    b = s.para(x2, yy, COL,
        "<b>1 · LOST warning:</b> acknowledge first.<br/>"
        "<b>2 · FX open:</b> bypass / enable current FX page.<br/>"
        "<b>3 · Rack closed:</b> Drone clears all latches; Live toggles split; Compose Melody inserts a rest, or adds one tied count while writing. "
        "Riyaz, Explore and Compose Drums have no SEL action.", 11.1)
    y = max(a, b) + 9
    y = s.section(M, y, CW, "Effects: all knob assignments", "FX TO OPEN / CLOSE")
    y = s.table(M, y, [75, 70, 70, 73, CW - 288], [
        ["FX PAGE", "K1", "K2", "K3", "K4"],
        ["Reverb", "Level", "Decay", "Tone", "Type: Room / Hall / Plate"],
        ["Delay", "Level", "Time", "Feedback", "Type: Dual / Tape / Bounce"],
        ["EQ", "Low gain", "Mid gain", "High gain", "Mid frequency"],
        ["Chorus", "Mix", "Rate", "Depth", "Stereo width"],
        ["Phaser", "Mix", "Rate", "Depth", "Feedback"],
        ["Tremolo", "Depth", "Rate", "Shape", "Stereo width"],
    ], size=11.1, pad=3)
    assert y <= 794, f"Controls page ends at {y:.1f}"
    s.finish_page()


def performance(s, voices, patterns, choices):
    s.header(2, "Play & perform", "Five modes share the selected sound, backing, cycle and effects.")
    y = s.section(M, 110, CW, "Quick start", "RIYAZ  /  INT")
    y = s.para(M, y, CW,
        "<b>01 ·</b> Set MASTER low. SELECT: Riyaz; GLO while stopped: INT.<br/>"
        "<b>02 ·</b> Set K1 Sa, K2 cycle, K3 tempo, K4 drums. ARP adds backing.<br/>"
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
    for y,name,title,rows in [
        (360,'drone','Drone  /  Build a sustained chord',[
            ('Tap a key','Latch or release a note. <b>LATCH 2/4</b> means two slots are occupied. SEL clears all four.'),
            ('PRESET','Change the latched sound. Plucked notes repeat; sustained sounds hold. K4 adjusts the rate.'),
            ('ARP','Add reed, tanpura or both. Balance the keys with K2 and backing with K3. EDIT selects Pa, Ma, Ni or Sa.')]),
        (506,'live','Live  /  Split the keyboard',[
            ('SEL','Switch between 27 melody keys and seven low tabla pads with melody from C4 up.'),
            ('PAD','Shows your stroke. The lowest key highlights TIN in gold. K4 sets the drum level.'),
            ('BOL','Shows the automatic stroke. PLAY keeps the cycle running while you switch the split on or off.')]),
        (691,'explore','Explore  /  Roll a chord',[
            ('PLAY','Hold notes while running for an ascending, repeating <b>eighth-note</b> arpeggio with an evolving timbre.'),
            ('HELD','Shows the number of keys in the roll. Release all keys to end it. When stopped, play freely.')])]:
        s.screen(name,M+3,y,99 if name=='explore' else 125)
        s.section(x,y+2,w,title)
        end=s.rows(x,y+26,w,rows,key_width=58,size=11.4,gap=5)
        assert end<=y+(106 if name=='explore' else 133)
    for i,(note,bol) in enumerate(zip(('F3','F#3','G3','G#3','A3','A#3','B3'),('Tin','Na','Dhin','Dha','Ge','Ke','Ta'))):
        xx=M+i*(CW+3)/7
        s.rect(xx,644,(CW+3)/7-3,28,PLUM if i else INK)
        s.text(xx+8,662,note,11,GOLD,'Bold');s.text(xx+35,662,bol,11.5,CREAM,'SemiBold')
    s.finish_page()


def library(s, voices, patterns, choices):
    s.header(4,'Library & MIDI','Find a sound, count a cycle or sync to another instrument.')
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
    y = s.section(M, y, CW, "97 pitch choices", "ALGO  /  EDIT TO SKIP GROUPS")
    y = s.para(M, y, CW,
        "<b>Chromatic + 24 named scales + all 72 Melakarta.</b> " +
        " · ".join(n.title() for n in choices[1:]) + ". "
        "Scales map consecutive panel keys to ascending degrees, relative to Sa (C4 key = Sa one octave up at OCT 0). "
        "Chromatic keeps the printed notes; K1 tunes the backing. These are pitch constraints, not full raga grammar.", 11.1)
    y += 7
    y = s.para(M, y, CW,
        "<b>Voices:</b> live, loop and latched notes share five melodic voices. Backing and tabla are separate. "
        "Each pattern has its own loop and drum mutes. Hold SAVE to open Sessions, then choose a slot and tap SAVE twice to store all 20 patterns (p. 5). "
        "Mode changes release panel / loop notes and latches; backing / clock can continue.", 11.1, MUTED)
    midi(s,y+20)


def compose(s):
    s.header(3, "Compose & effects", "Write a melody, shape the tabla part and audition the mix.")
    y = s.section(M, 110, CW, "Compose: enter at the WRITE cursor", "FX CLOSED TO WRITE")
    screen = ROOT / "docs/compose.png"
    image_width = 129
    if screen.exists():
        s.screen('compose',M,y,image_width)
        s.para(M, y + image_width + 8, image_width,
               "<b>WRITE</b> = entry position<br/><b>PLAY</b> = playback position<br/><b>LEN 3</b> = three counts of C4", 11, MUTED)
    xx = M + image_width + 16
    end = s.rows(xx, y, W - M - xx, [
        ("Tap", "One note = one count. Release before the next separate entry."),
        ("Chord", "Overlap up to <b>three</b> keys within <b>90 ms</b> of the first attack; they share a gate."),
        ("Hold / SEL", "Hold: each full beat adds a count. Key(s) + SEL: one extra count per tap; the first tap stops automatic lengthening. Limit: <b>one cycle</b>, including ties across its boundary."),
        ("Rest", "With no entry held, SEL writes a silent count and advances. Entry wraps at the cycle length."),
        ("Bend", "ENV / MIDI wheel movement is captured <b>during entry</b>, including a bend already held at attack. No later bend overdub."),
    ], key_width=60, size=11.4, gap=4)
    y = max(end, y + 175) + 11
    s.screen('drums',M,y,129)
    s.section(xx,y,CW-145,'Drums  /  Edit the cycle','EDIT TO SWITCH LANES')
    end = s.rows(xx, y+24, CW-145, [
        ("Playback", "PLAY loops the pattern’s phrase using the current PRESET. K2 selects another pattern’s own loop / mutes; while running, the switch waits for the next cycle boundary."),
        ("Drum lane", "Press EDIT, or SEQ when stopped. In the example, keys 1–7 match Rupak’s seven counts. Tap a key to audition and mute or restore that count, including offbeats and fills."),
        ("Tap SAVE", "Undo the last <b>whole gesture</b>, including chord, ties and bend curve, or the last drum-mute edit. One undo, no redo. Changing pattern clears undo. Hold SAVE for Sessions."),
    ], key_width=65, size=11.4, gap=3)
    y = max(y+134,end)+15
    s.rect(M,y,CW,55,PLUM)
    s.text(M+12,y+20,'TRY IT    /    A three-count hold',13,GOLD,'Bold')
    s.para(M+12,y+27,CW-24,'Choose Chromatic and Rupak. On the melody lane, hold C and tap <b>SEL</b> twice. Release C, then tap <b>SEL</b> once for a rest. Press <b>PLAY</b> to hear the result.',11.3,CREAM)
    y += 73
    y = s.section(M, y, CW, "Effects rack", "KNOB MAP ON PAGE 1")
    fx_top=y
    s.screen('fx',M,y,129)
    y = s.para(xx, y, CW-145,
        "<b>FX</b> opens / closes the rack; <b>HOME</b> closes it. <b>SELECT</b> changes page; <b>SEL</b> bypasses / restores that page, keeping its settings. "
        "The rack overrides SELECT, K1–K4 and SEL; <b>ENV + K1 still sets bend range</b>. "
        "In Compose, play through FX to audition without writing notes or changing drum mutes; close FX to edit / undo.", 11.5)
    y += 12
    y = s.para(xx,y,CW-145,'<b>On screen:</b> Delay is on, but LEVEL is 0%. Raise K1 to hear the echoes. Use K2 for time, K3 for feedback and K4 for Dual, Tape or Bounce. Press SEL to compare with delay bypassed.',11.5,TEAL)
    y = max(y, fx_top+130)+12
    a = s.para(M, y, COL,
        "<b>Reverb:</b> Room, Hall or Plate space.<br/>"
        "<b>Delay:</b> Dual taps, Tape or Bounce repeats.<br/>"
        "<b>EQ:</b> low / mid / high ±12 dB; mid 250–4000 Hz.", 11.3)
    b = s.para(M + COL + GAP, y, COL,
        "<b>Chorus:</b> moving detuned stereo texture.<br/>"
        "<b>Phaser:</b> sweeping, resonant phase effect.<br/>"
        "<b>Tremolo:</b> volume pulse; shape / stereo spread.", 11.3)
    y = max(a, b) + 3
    y = s.para(M, y, CW,
        "Delay and modulation run independently of tempo. Effects process the whole ensemble.", 11, MUTED)
    assert y<=794
    s.finish_page()


def midi(s,y):
    y = s.section(M, y, CW, "MIDI input & clock", "USB DEVICE / TRS INPUT")
    y = s.rows(M, y, CW, [
        ("Notes", "Both inputs, all 16 channels: actual MIDI pitches, velocity, Note On / Off (zero velocity = off). Panel scales, octave, Live split, latches and Compose entry do not remap / record MIDI notes."),
        ("Expression", "CC64 sustain is per port / channel. Pitch wheel is fixed <b>±2 semitones</b>; CC1 or channel pressure controls shared expression. Bend / expression are shared across channels and inputs, not per-note MPE."),
        ("Programs", "Program Change 0–12 selects the sounds listed above (some controllers use 1–13). CC123 releases that channel; CC120 or MIDI Reset performs global panic."),
        ("Clock", "Stopped: GLO selects INT, USB or TRS. Only the chosen external input supplies 24-PPQN clock and Start / Stop / Continue. K3 cannot set external tempo. External PLAY stops locally; restart from the sender."),
        ("Position", "Start resets to cycle start; Continue resumes. Send Song Position Pointer <b>while stopped</b>, then Continue: one SPP unit = six clock ticks (one sixteenth note); 24 ticks = one pattern count."),
        ("LOST / POS?", "Clock loss stops sequencing. Exit any editor, then tap SEL to acknowledge LOST. This does not restart playback. Restore clock and send a fresh Start to realign, or use stopped SPP + Continue."),
    ], key_width=66, size=11.2, gap=3)
    y += 3
    y = s.para(M, y, CW,
        "<b>v1.1:</b> MIDI input / clock following only; no MIDI output / thru, Bluetooth or USB audio.", 10.7, MUTED)
    assert y <= 794, f"Library page ends at {y:.1f}"
    s.finish_page()


def sessions(s):
    s.header(5, 'Sessions & expression', 'Save a complete set, recall a favorite pair or shape a phrase.')
    x, w = M + 146, CW - 146
    y = s.section(M, 110, CW, 'Sessions  /  Hold SAVE for 0.6 s, then release', 'HOME TO CANCEL / EXIT')
    s.screen('sessions', M + 3, y + 3, 125)
    end = s.rows(x, y, w, [
        ('Prepare', 'Stop playback, release all notes and lower MASTER. Loading a session can bring back its drone.'),
        ('SELECT', 'Choose one of <b>three slots</b>. To name it, move the cursor with <b>K1</b> and change the character with <b>K2</b>.'),
        ('SAVE ×2', 'Tap once to check the write or overwrite prompt. Tap again within <b>3.5 seconds</b>. Look for <b>SAVED</b>.'),
        ('SEL ×2', 'Tap twice within <b>3.5 seconds</b> to recall. Here, one more tap loads AIR. Check for <b>LOADED</b>.'),
    ], key_width=60, gap=4)
    y = max(y + 131, end) + 10
    y = s.para(M, y, CW, '<b>Each slot stores</b> notes, velocities, chords, ties, bends and drum mutes for all 20 patterns, plus the instrument, FX, expression, scale, rhythm, favorites and backing settings.')
    y = s.para(M, y + 5, CW, '<b>Silent startup:</b> the last <b>saved</b> session loads with transport and drones off. Recall it explicitly for the backing. Unsaved edits, held notes and undo history do not survive power-off.', color=TEAL)
    y = s.table(M, y + 10, [104, 151, CW - 255], [
        ['EDIT cycles pages', 'SELECT chooses', 'Save the session to keep these changes'],
        ['Favorites', '4 scale / rhythm pairs', 'Tap SAVE to pin the current pair. Tap SEL to recall.'],
        ['Factory', 'Practice, Air, Pluck or Bowed', 'Tap SEL twice within 3.5 s to apply a setup. Your compositions and favorites stay intact.'],
    ], size=11.2, pad=4)
    y = s.section(M, y + 14, CW, 'Expression  /  Hold LFO for 0.6 s', 'TAP LFO OR HOME TO EXIT')
    s.screen('expression', M + 3, y + 3, 125)
    end = s.rows(x, y, w, [
        ('K1 / K2', '<b>K1:</b> Poly for chords, Legato for connected notes or Slide for glides. <b>K2:</b> Slide only, 0–1,000 ms in 10 ms steps.'),
        ('SELECT', 'Off, Andolan (slow sway), Gamak (stronger oscillation) or Vibrato. <b>K3 / K4:</b> ornament depth / rate.'),
        ('ALGO', 'Panel touch: Normal, Soft, Firm or fixed velocity 100. <b>MIDI</b> notes stay polyphonic and keep their incoming velocity.'),
        ('PRESET', 'Change instrument. <b>ENV + K1:</b> set bend range.'),
    ], key_width=60, gap=4)
    y = max(y + 131, end) + 8
    y = s.para(M, y, CW, '<b>Riyaz / Live:</b> Legato and Slide favor the newest panel note. Try Bansuri at 180 ms in Slide. Overlap two keys, then lift the newer finger to glide back. Release both for a fresh attack.', color=TEAL)
    y = s.para(M, y + 5, CW, '<b>Compose:</b> audition without writing. Exit for chord entry. Drone latches and Explore rolls still work.', 11.1)
    y = s.section(M, y + 13, CW, 'Backups  /  Save first', 'FORMATS ARE NOT INTERCHANGEABLE')
    a = s.para(M, y, COL, '<b>Simulator:</b> slots are local to the browser. Download JSON before clearing site data. Restore replaces all browser slots.', 11.2)
    b = s.para(M + COL + GAP, y, COL, '<b>Hardware USB backup:</b> the separate FM-1 page backs up saved sessions only. Confirm to restore. Neither format replaces a full flash backup.', 11.2)
    y = max(a, b) + 10
    s.rect(M, y, CW, 794 - y, PLUM)
    s.text(M + 10, y + 16, 'BEFORE UPDATING    /    Switching firmware can destroy projects', 12, GOLD, 'Bold')
    end = s.para(M + 10, y + 22, CW - 20, 'TĀLA cannot import other firmware’s data. Sessions may overwrite it at 0x97000–0xD2FFF. First boot may erase OTA staging sectors. Make two full flash backups, compare hashes and verify M-Flasher recovery. Use a verified release via normal update. <b>Never select Flash Bootloader.</b> Recover only from a verified backup of the same unit.', 10.8, CREAM)
    assert end <= 790, end
    s.finish_page()


def verify_and_preview(output, review, bounds):
    review.mkdir(parents=True, exist_ok=True)
    with fitz.open(output) as doc:
        assert len(doc) == 5
        fonts = {}
        texts = []
        sizes = set()
        for i, page in enumerate(doc):
            assert abs(page.rect.width - W) < 0.01 and abs(page.rect.height - H) < 0.01
            assert [link['page'] for link in page.get_links()] == list(range(5))
            for entry in page.get_fonts(full=True):
                xref, ext, _, base, *_ = entry
                assert xref and ext == "ttf", f"Font not embedded: {entry}"
                fonts[base] = len(doc.extract_font(xref)[3])
            text = page.get_text()
            texts.append(text)
            assert "\ufffd" not in text
            for block in page.get_text("dict")["blocks"]:
                for line in block.get("lines", []):
                    for span in line["spans"]:
                        x0, y0, x1, y1 = span["bbox"]
                        sizes.add(round(span["size"], 2))
                        assert x0 >= M - 1 and x1 <= W - M + 1, span
                        assert 0 < y0 < y1 < H, span
            page.get_pixmap(matrix=fitz.Matrix(1.7, 1.7), alpha=False).save(review / f"page-{i + 1}.png")
        content = "\n".join(texts)
        normalized = " ".join(content.split())
        voices, patterns, choices = catalog()
        for label in voices + [name for name, _ in patterns] + choices:
            assert label.title() in normalized, f"Missing released catalog entry: {label}"
        assert not re.search(r'(?i)[a-z]:\\|/users/|/home/|appdata|file://', content + json.dumps(doc.metadata))
        for required in ('three slots', '3.5 seconds', 'Silent startup', 'Factory', 'Favorites', 'Legato',
                         'Hardware USB backup', 'Flash Bootloader'):
            assert required in ' '.join(texts[4].split()), required
        for required in ("MASTER", "ENV", "FILL", "90 ms", "last two counts", "Song Position Pointer", "±2", "Melakarta", "REC", "no MIDI output"):
            assert required in normalized, f"Missing coverage marker: {required}"
        assert len(fonts) == 3
        (review / "review.json").write_text(json.dumps({
            "pages": len(doc), "page_points": list(A4), "embedded_fonts_bytes": fonts,
            "text_sizes_pt": sorted(sizes), "content_minimum_pt": 10.5,
            "checks": ["A4 / 5 pages", "five navigation destinations per page", "embedded TTF fonts",
                       "text bounds", "Barlow glyph coverage", "required coverage markers",
                       "all released sound / pattern / named-scale entries", "no local paths in text or metadata"],
            "coverage": {
                "controls": ["SELECT", "PRESET", "ALGO", "K1", "K2", "K3", "K4", "MASTER",
                             "27 keys", "HOME", "SEL", "EDIT", "LFO", "OCT -/+", "PLAY", "REC",
                             "ARP", "ENV", "ENV + K1", "SEQ / FILL", "SAVE", "GLO", "FX"],
                "sounds": voices, "patterns": patterns,
                "pitch_choices": {"chromatic": 1, "named_scales": 24, "melakarta": 72},
                "details": ["all five modes", "all six FX knob maps", "fill / late cue / cancel",
                            "Compose chords / ties / entry bends / gesture undo / drum mutes",
                            "MIDI input / expression / sustain / programs / clock / stopped SPP / loss",
                            "Sessions / Favorites / Factory / Expression / backups"],
                "source_audit": ["src/tala.c", "src/catalog.c", "src/ensemble.c", "src/screen.c",
                                 "src/modulation.h", "src/transport.c", "platform/device/app.c",
                                 "platform/device/panel.h", "platform/device/menu.h", "src/pages.h",
                                 "src/session.h", "src/expression.h", "README.md"],
            },
            "content_boxes": bounds,
            "limitations": ["Source audit, not hardware validation", "Page PNGs require visual review"],
        }, indent=2), encoding="utf-8")
        (review / "extracted.txt").write_text(content, encoding="utf-8")
    print(f"PDF: {output} ({output.stat().st_size:,} bytes)")
    print(f"Previews and checks: {review}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--review', type=Path, default=ROOT / 'build/guide-review')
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
        for name in ('fill','live','drone','drums','fx','explore','expression','sessions'):
            image=Image.open(args.import_screens / (name+'.png')).convert('RGB')
            assert image.size==(240,240)
            image.save(ROOT/'docs'/(name+'.png'))
    output = ROOT / "TALA-Cheat-Sheet.pdf"
    s = Sheet(output)
    controls(s)
    performance(s, voices, patterns, choices)
    compose(s)
    library(s, voices, patterns, choices)
    sessions(s)
    s.c.save()
    verify_and_preview(output, args.review, s.bounds)


if __name__ == "__main__":
    main()
