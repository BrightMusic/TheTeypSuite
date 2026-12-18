import os
from reportlab.lib.pagesizes import A4
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.lib.colors import HexColor, Color
from reportlab.platypus import Flowable, Paragraph, Spacer, Table, TableStyle, KeepTogether, CondPageBreak
from reportlab.lib.styles import ParagraphStyle
from reportlab.lib.enums import TA_LEFT, TA_CENTER

W, H = A4
FONTS = {"L": "Lato-Regular", "LL": "Lato-Light", "LB": "Lato-Bold", "LK": "Lato-Black", "LI": "Lato-Italic",
         "LM": "Lato-Medium"}
for k, f in FONTS.items():
    pdfmetrics.registerFont(TTFont(k, f"/usr/share/fonts/truetype/lato/{f}.ttf"))
FB = os.path.expanduser("~/work/base/assets/fonts/")
pdfmetrics.registerFont(TTFont("BB", FB + "BarlowSemiCondensed-Bold.ttf"))
pdfmetrics.registerFont(TTFont("BS", FB + "BarlowSemiCondensed-SemiBold.ttf"))
pdfmetrics.registerFont(TTFont("BM", FB + "BarlowSemiCondensed-Medium.ttf"))
pdfmetrics.registerFont(TTFont("M", "/usr/share/fonts/truetype/noto/NotoSansMono-Regular.ttf"))
pdfmetrics.registerFont(TTFont("MB", "/usr/share/fonts/truetype/noto/NotoSansMono-Bold.ttf"))
from reportlab.lib.fonts import addMapping
addMapping("L", 0, 0, "L"); addMapping("L", 1, 0, "LB"); addMapping("L", 0, 1, "LI"); addMapping("L", 1, 1, "LB")

INK = HexColor("#141414")
GREY = HexColor("#8a8a8a")
LGREY = HexColor("#d8d8d8")
PAPER2 = HexColor("#f2f1ee")
ACC = HexColor("#ff4f00")            # tape orange
TRK = [HexColor(c) for c in ("#ff5caa", "#28ccc0", "#f4c83c", "#6898ff", "#ff8840", "#6ed86e")]

ML, MR, MT, MB_ = 40, 40, 64, 58
SIDE = 118                            # the side column
BX = ML + SIDE + 14                   # the body column
BW = W - MR - BX

def ps(name, **kw):
    base = dict(fontName="L", fontSize=9.2, leading=13.4, textColor=INK, spaceAfter=6)
    base.update(kw)
    return ParagraphStyle(name, **base)

S = {
    "body": ps("body"),
    "lead": ps("lead", fontName="LL", fontSize=13, leading=18, spaceAfter=12),
    "small": ps("small", fontSize=7.8, leading=10.5, textColor=GREY),
    "cap": ps("cap", fontName="M", fontSize=6.6, leading=8.6, textColor=GREY, spaceAfter=0),
    "cell": ps("cell", fontSize=8.4, leading=11.4, spaceAfter=0),
    "cellh": ps("cellh", fontName="M", fontSize=6.6, leading=9, textColor=GREY, spaceAfter=0),
    "cellb": ps("cellb", fontName="LB", fontSize=8.4, leading=11.4, spaceAfter=0),
    "h3": ps("h3", fontName="LB", fontSize=10, leading=13, spaceBefore=6, spaceAfter=4),
    "step": ps("step", leftIndent=20, spaceAfter=7),
    "note": ps("note", fontSize=8.6, leading=12.4, leftIndent=10, borderPadding=(6, 8, 6, 8)),
}

def K(t):
    """a button as the FM-1 prints it: a dark key cap"""
    return f'<font name="BB" size="7.8" color="#ffffff" backColor="#1b1b1b">&#8201;{t}&#8201;</font>'
def W_(n):
    return f'<font name="BB" size="7.8" color="#141414" backColor="#e6e4df">&#8201;weiß {n}&#8201;</font>'
def B_(n):
    return f'<font name="BB" size="7.8" color="#ffffff" backColor="#7a7a7a">&#8201;schwarz {n}&#8201;</font>'
def A(t):
    return f'<font color="#ff4f00">{t}</font>'
def P(t, st="body"):
    return Paragraph(t, S[st] if isinstance(st, str) else st)

# ---------------------------------------------------------------- side heads
class SideHead(Flowable):
    """a section's number and name, drawn in the side column level with the text that follows"""
    def __init__(self, num, title):
        super().__init__()
        self.num, self.title = num, title
        self._st = ps("sh", fontName="LB", fontSize=9.5, leading=11.5, textColor=INK)
    def wrap(self, aw, ah):
        self._p = Paragraph(self.title, self._st)
        w, h = self._p.wrap(SIDE, 200)
        self._h = h
        return aw, 0
    def draw(self):
        c = self.canv
        x = -(BX - ML)
        c.setFillColor(ACC); c.setFont("M", 7); c.drawString(x, 2, self.num)
        self._p.drawOn(c, x, -self._h - 1)
    def getKeepWithNext(self):
        return True

def section(num, title, *flow):
    out = [CondPageBreak(90), Spacer(1, 10), SideHead(num, title)]
    out += list(flow)
    return out

class Rule(Flowable):
    def __init__(self, w=None, col=LGREY, lw=0.6, space=6):
        super().__init__(); self.w, self.col, self.lw, self.space = w, col, lw, space
    def wrap(self, aw, ah):
        self._w = self.w or aw; return aw, self.space * 2
    def draw(self):
        self.canv.setStrokeColor(self.col); self.canv.setLineWidth(self.lw)
        self.canv.line(0, self.space, self._w, self.space)

class ChapterHead(Flowable):
    def __init__(self, num, title, toc=None):
        super().__init__(); self.num, self.title, self.toc = num, title, toc
    def wrap(self, aw, ah):
        return aw, 118
    def draw(self):
        c = self.canv
        x = -(BX - ML)
        c.setFillColor(ACC); c.setFont("M", 11); c.drawString(x, 96, f"(({self.num}))")
        c.setFillColor(INK); c.setFont("LK", 34); c.drawString(x, 52, self.title)
        c.setStrokeColor(INK); c.setLineWidth(1.2); c.line(x, 34, W - MR - ML - (BX - ML) + 0, 34)
        c.bookmarkPage(f"ch{self.num}")
        c.addOutlineEntry(f"(({self.num})) {self.title}", f"ch{self.num}", level=0)

# ---------------------------------------------------------------- tables
def table(rows, widths, head=True, bold_first=True, zebra=False):
    data = []
    for i, r in enumerate(rows):
        row = []
        for j, cell in enumerate(r):
            if isinstance(cell, str):
                st = "cellh" if (head and i == 0) else ("cellb" if (bold_first and j == 0) else "cell")
                row.append(Paragraph(cell, S[st]))
            else:
                row.append(cell)
        data.append(row)
    t = Table(data, colWidths=widths, repeatRows=1 if head else 0)
    sty = [("VALIGN", (0, 0), (-1, -1), "TOP"),
           ("LEFTPADDING", (0, 0), (-1, -1), 0), ("RIGHTPADDING", (0, 0), (-1, -1), 8),
           ("TOPPADDING", (0, 0), (-1, -1), 4.5), ("BOTTOMPADDING", (0, 0), (-1, -1), 4.5),
           ("LINEBELOW", (0, 0), (-1, -1), 0.4, LGREY)]
    if head:
        sty += [("LINEBELOW", (0, 0), (-1, 0), 0.9, INK)]
    t.setStyle(TableStyle(sty))
    return t

class Note(Flowable):
    """a TE-style aside: a small orange tag and a text beside it"""
    def __init__(self, text, tag="tipp"):
        super().__init__(); self.text, self.tag = text, tag
    def wrap(self, aw, ah):
        self._p = Paragraph(self.text, ps("nt", fontSize=8.6, leading=12.2))
        w, h = self._p.wrap(aw - 58, 999)
        self._aw, self._h = aw, h + 14
        return aw, self._h
    def draw(self):
        c = self.canv
        c.setFillColor(PAPER2); c.roundRect(0, 0, self._aw, self._h, 6, stroke=0, fill=1)
        c.setFillColor(ACC); c.setFont("M", 6.8); c.drawString(10, self._h - 15, self.tag)
        self._p.drawOn(c, 50, 7)

# ---------------------------------------------------------------- screens
SCR = os.path.expanduser("~/work/scr/")
class Screens(Flowable):
    """screens side by side with captions under them"""
    def __init__(self, items, size=112, gap=14):
        super().__init__(); self.items, self.size, self.gap = items, size, gap
    def wrap(self, aw, ah):
        self._caps = []
        hmax = 0
        for f, cap in self.items:
            p = Paragraph(cap, S["cap"]); w, h = p.wrap(self.size, 99); self._caps.append((p, h)); hmax = max(hmax, h)
        self._hc = hmax
        return aw, self.size + hmax + 10
    def draw(self):
        c = self.canv
        x = 0
        for (f, cap), (p, h) in zip(self.items, self._caps):
            y0 = self._hc + 6
            c.setFillColor(HexColor("#000000"))
            c.roundRect(x - 3, y0 - 3, self.size + 6, self.size + 6, 5, stroke=0, fill=1)
            c.drawImage(SCR + f, x, y0, self.size, self.size)
            p.drawOn(c, x, y0 - 6 - h)
            x += self.size + self.gap

class ScreenMap(Flowable):
    """one screen, large, its bands named beside it (the ep-40 guide's screen map)"""
    def __init__(self, f, bands, size=200, label_w=170):
        super().__init__(); self.f, self.bands, self.size, self.lw = f, bands, size, label_w
    def wrap(self, aw, ah):
        return aw, self.size + 16
    def draw(self):
        c = self.canv
        s, y0 = self.size, 8
        c.setFillColor(HexColor("#000000")); c.roundRect(-4, y0 - 4, s + 8, s + 8, 7, stroke=0, fill=1)
        c.drawImage(SCR + self.f, 0, y0, s, s)
        k = s / 240.0
        lx = s + 36
        n = len(self.bands)
        for i, (num, a, b, label) in enumerate(self.bands):
            ym = y0 + s - (a + b) / 2 * k
            ty = y0 + s - 8 - i * (s - 8) / max(1, n - 1) if n > 1 else ym
            ty = ym if abs(ym - ty) < 2 else ty
            c.setStrokeColor(ACC); c.setLineWidth(0.7)
            c.line(s + 6, y0 + s - a * k - 1, s + 10, y0 + s - a * k - 1)
            c.line(s + 10, y0 + s - a * k - 1, s + 10, y0 + s - b * k + 1)
            c.line(s + 6, y0 + s - b * k + 1, s + 10, y0 + s - b * k + 1)
            c.line(s + 10, ym, lx - 14, ty)
            c.setFillColor(ACC); c.circle(lx - 7, ty, 6.2, stroke=0, fill=1)
            c.setFillColor(HexColor("#ffffff")); c.setFont("MB", 6.8); c.drawCentredString(lx - 7, ty - 2.4, str(num))
            c.setFillColor(INK); c.setFont("LB", 8.6); c.drawString(lx + 4, ty - 3, label)

# ---------------------------------------------------------------- the FM-1, drawn in lines
PW, PH = 1000, 640
WHITE_K = [0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26]
BLACK_AFTER = [0, 1, 2, 4, 5, 7, 8, 9, 11, 12, 14]
ROW1 = ["FX", "SEL", "ENV", "LFO", "EDIT", "GLO"]; ROW2 = ["HOME", "SAVE", "ARP", "SEQ", "PLAY", "REC"]

def draw_panel(c, ox, oy, s, screen=None, lit=(), white_fill=None, black_fill=None, lw=0.9, keys_only=False, labels=True):
    """the FM-1's panel (fm1panel.js's geometry), viewBox units * s, origin (ox, oy) = the drawing's bottom left"""
    def X(x): return ox + x * s
    def Y(y): return oy + (PH - y) * s
    def rr(x, y, w, h, r, fill=None, stroke=INK, lwid=lw):
        c.setLineWidth(lwid); c.setStrokeColor(stroke)
        if fill is not None: c.setFillColor(fill)
        c.roundRect(X(x), Y(y + h), w * s, h * s, r * s, stroke=1 if stroke else 0, fill=1 if fill is not None else 0)
    if not keys_only:
        rr(4, 4, 992, 632, 44, fill=HexColor("#ffffff"))
        for (x, y, r, lab) in [(105, 100, 24, "MASTER"), (215, 100, 24, "SELECT"), (105, 205, 24, "PRESETS"),
                               (215, 205, 24, "ALGORITHM")] + [(610 + i * 104, 100, 22, f"KNOB{i + 1}") for i in range(4)]:
            c.setStrokeColor(INK); c.setLineWidth(lw); c.setFillColor(HexColor("#ffffff"))
            c.circle(X(x), Y(y), r * s, stroke=1, fill=1)
            c.line(X(x), Y(y - r + 5), X(x), Y(y - r + 14))
            c.setFillColor(INK); c.setFont("BS", max(4.2, 15 * s))
            if labels: c.drawCentredString(X(x), Y(y - r - 10), lab)
        rr(58, 258, 210, 58, 14, stroke=LGREY)
        for (x, lab) in [(72, "OCT-"), (170, "OCT+")]:
            rr(x, 268, 82, 38, 9, fill=ACC if lab in lit else HexColor("#ffffff"))
            c.setFillColor(INK); c.setFont("BB", max(4.2, 14 * s))
            if labels: c.drawCentredString(X(x + 41), Y(268 + 24), lab)
        rr(300, 44, 236, 236, 26, fill=HexColor("#111111"))
        if screen:
            c.drawImage(SCR + screen, X(314), Y(266), 208 * s, 208 * s)
        rr(568, 160, 400, 140, 18, stroke=LGREY)
        for row, labs in ((174, ROW1), (236, ROW2)):
            for i, lab in enumerate(labs):
                x = 582 + i * 63
                rr(x, row, 54, 48, 9, fill=ACC if lab in lit else HexColor("#ffffff"))
                c.setFillColor(INK); c.setFont("BB", max(4.2, 13 * s))
                if not labels: continue
                if lab == "PLAY":
                    c.drawCentredString(X(x + 27), Y(row + 22), "PLAY"); c.drawCentredString(X(x + 27), Y(row + 35), "STOP")
                else:
                    c.drawCentredString(X(x + 27), Y(row + 29), lab)
    x0, y0, w, h = 36, 340, 928, 270
    if not keys_only:
        rr(x0, y0, w, h, 18, stroke=LGREY)
    pitch = (w - 24) / 16.0; kw = pitch * 0.78
    for k, a in enumerate(BLACK_AFTER):
        f = (black_fill or {}).get(k + 1)
        rr(x0 + 12 + (a + 1) * pitch - kw / 2, y0 + h * 0.06, kw, h * 0.33, kw / 2,
           fill=f if f is not None else HexColor("#ffffff"))
    for i in range(16):
        f = (white_fill or {}).get(i + 1)
        rr(x0 + 12 + i * pitch + (pitch - kw) / 2, y0 + h * 0.43, kw, h * 0.52, kw / 2,
           fill=f if f is not None else HexColor("#ffffff"))
    return X, Y, pitch, kw

def callout(c, n, x, y, tx, ty, r=6.4):
    c.setStrokeColor(ACC); c.setLineWidth(0.7); c.line(x, y, tx, ty)
    c.setFillColor(ACC); c.circle(x, y, 1.4, stroke=0, fill=1)
    c.circle(tx, ty, r, stroke=0, fill=1)
    c.setFillColor(HexColor("#ffffff")); c.setFont("MB", 6.8 if n < 10 else 6.0); c.drawCentredString(tx, ty - 2.4, str(n))

class Drawing(Flowable):
    def __init__(self, h, fn):
        super().__init__(); self.h, self.fn = h, fn
    def wrap(self, aw, ah):
        self._aw = aw; return aw, self.h
    def draw(self):
        self.fn(self.canv, self._aw, self.h)
