"""Letters, captions and the source panel used by tree.c"""
import os, re
import numpy as np
from PIL import Image, ImageDraw, ImageFont

TEXTS = {   # first line, last line, font, sizes
    "ar": ("الكل يزيّن شجرة", "وأنا أكتبها بالكود", "arabic.ttf", (104, 96)),
    "en": ("Everyone decorates a tree", "I write mine in code", "latin.ttf", (74, 84)),
    "no": ("Alle pynter et tre", "Jeg skriver mitt i kode", "latin.ttf", (88, 80)),
}
LANG = os.environ.get("LANG_CODE", "ar")
LINE_1, LINE_2, ARABIC, SIZES = TEXTS[LANG]
MONO = "DejaVuSansMono-Bold.ttf"
MONO_R = "DejaVuSansMono.ttf"

with open("atlas.raw", "wb") as f:
    f_ = ImageFont.truetype(MONO, 300)
    big = []
    for ch in "abcdefghijklmnopqrstuvwxyz":
        im = Image.new("L", (384, 384))
        ImageDraw.Draw(im).text((192, 290), ch, font=f_, fill=255, anchor="ms")
        big.append(im)
    for n in (96, 68, 48, 34, 24, 17, 12, 8, 6):
        for im in big:
            f.write(np.asarray(im.resize((n, n), Image.BOX if n < 20 else Image.LANCZOS)).tobytes())

for name, text, size in (("cap1", LINE_1, SIZES[0]), ("cap2", LINE_2, SIZES[1])):
    im = Image.new("L", (1080, 220))
    ImageDraw.Draw(im).text((540, 110), text, font=ImageFont.truetype(ARABIC, size), fill=255, anchor="mm")
    open(name + ".raw", "wb").write(im.tobytes())

src = open("tree.c", encoding="utf8").read().split("// ---- the tree")[1]
lines = ("// ---- the tree" + src).split("\n")[:62]
f = ImageFont.truetype(MONO_R, 19)
LH = 29
im = Image.new("RGB", (1080, LH * len(lines) + 60))
d = ImageDraw.Draw(im)
cw = f.getlength("a")
rx = re.compile(r'(?P<c>//.*)|(?P<s>"[^"]*")|(?P<k>\b(static|void|float|int|for|if|return|const)\b)|(?P<n>\b\d*\.?\d+f?\b|\.\d+f?)|(?P<t>\b(PINE0|PINE1|SNOW|GOLD0|GOLD1|RINGS|TOP|TURNS|MU|MV|PI|T|V|Mesh)\b)')
COL = dict(c=(104, 124, 120), s=(250, 190, 160), k=(110, 230, 170), n=(250, 205, 150), t=(170, 200, 255))
for i, l in enumerate(lines):
    y = 30 + i * LH
    d.text((34, y), f"{i + 1:>3}", font=f, fill=(56, 80, 76))
    d.text((96, y), l, font=f, fill=(205, 192, 200))
    for m in rx.finditer(l):
        x = 96 + cw * m.start()
        d.rectangle((x, y - 2, x + cw * len(m.group()) - 1, y + LH - 5), fill=0)
        d.text((x, y), m.group(), font=f, fill=COL[m.lastgroup])
open("code.raw", "wb").write(im.tobytes())
print(im.height)
