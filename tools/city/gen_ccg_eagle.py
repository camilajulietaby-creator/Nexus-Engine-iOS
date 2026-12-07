#!/usr/bin/env python3
"""CCG emblem (own design): a heraldic eagle with spread wings, drawn as white neon strokes. Outputs tex/eagle_albedo.png (RGBA, alpha = the strokes, used as a MASKED material so the wall shows through)
   and tex/eagle_emissive.png (white strokes, a hot core). Left half is drawn and mirrored; the head looks left."""
import os, numpy as np
from PIL import Image, ImageDraw, ImageFilter
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'tex') + os.sep
S = 2048; K = S/1000.0                                              # drawing space 1000 x 1000
def P(pts): return [(x*K, y*K) for x, y in pts]
def mirror(pts): return [(1000-x, y) for x, y in pts]
def eagle(d, w):
    def line(pts, closed=False):
        pts = P(pts); d.line(pts+([pts[0]] if closed else []), fill=255, width=int(w*K), joint='curve')
        for x, y in pts: d.ellipse([x-w*K/2, y-w*K/2, x+w*K/2, y+w*K/2], fill=255)
    for m in (lambda p: p, mirror):
        # wing: leading edge from the shoulder up to the tip, then 6 feather blades stepping down along the trailing edge
        lead = [(455, 400), (330, 330), (200, 250), (90, 170), (40, 120)]; line(m(lead))
        tips = [(40, 120), (60, 230), (110, 330), (190, 410), (290, 470), (390, 500)]
        for k in range(len(tips)-1):
            a, b = tips[k], tips[k+1]; root = (455-k*10, 400+k*22)
            line(m([a, (a[0]+34, a[1]+28), (b[0]+10, b[1]-18), b]))                                   # the notch between two feathers
            line(m([(a[0]+34, a[1]+28), ((a[0]+root[0])/2+20, (a[1]+root[1])/2), root]))             # feather spine
        line(m([tips[-1], (440, 500), (470, 470)]))
        # body: shoulder to the waist, then the tail fan
        line(m([(455, 400), (470, 520), (480, 640), (470, 720)]))
        line(m([(470, 720), (420, 800), (380, 900), (430, 960), (500, 930)]))                       # outer tail feather
        line(m([(470, 720), (455, 830), (460, 930)]))
    # head (looking left): crown, hooked beak, eye, neck
    line([(525, 400), (540, 335), (532, 275), (500, 232), (455, 228), (418, 250)])                  # nape, crown and brow
    line([(418, 250), (385, 290), (372, 345), (392, 372), (410, 352), (425, 318), (462, 305)])     # big hooked beak
    line([(462, 305), (478, 335), (478, 375), (468, 400)])                                         # throat
    line([(470, 262), (500, 270)]); d.ellipse([478*K, 268*K, 494*K, 284*K], fill=255)              # brow line and eye
    line([(500, 520), (500, 660)])                                                                   # spine
    line([(430, 560), (500, 600), (570, 560)]); line([(440, 600), (500, 640), (560, 600)])          # chest feathers
# ring around the eagle: broken circle
def ring(d, w):
    cx = cy = 500*K; r = 470*K
    for a0 in range(0, 360, 30):
        if (a0//30) % 6 in (2,): continue
        d.arc([cx-r, cy-r, cx+r, cy+r], a0+4, a0+26, fill=255, width=int(w*K*.7))
core = Image.new('L', (S, S), 0); dc = ImageDraw.Draw(core); eagle(dc, 14); ring(dc, 14)
glow = core.filter(ImageFilter.GaussianBlur(10)); alpha = core.resize((1024, 1024), Image.LANCZOS)
hot = core.filter(ImageFilter.GaussianBlur(3)).resize((1024, 1024), Image.LANCZOS)
em = np.asarray(hot, np.float32)/255; emi = np.dstack([em, em*.99, em]); Image.fromarray((np.clip(emi, 0, 1)*255).astype(np.uint8)).save(OUT+'eagle_emissive.png')
a = np.asarray(alpha, np.float32)/255; base = np.dstack([a*0+.92, a*0+.94, a*0+.96, (a > .35).astype(np.float32)]); Image.fromarray((np.clip(base, 0, 1)*255).astype(np.uint8), 'RGBA').save(OUT+'eagle_albedo.png')
prev = Image.new('RGB', (1024, 1024), (24, 26, 34)); prev.paste(Image.fromarray((np.clip(emi, 0, 1)*255).astype(np.uint8)), (0, 0), alpha); prev.save(OUT+'../eagle_preview.png') if False else prev.save('/tmp/claude-0/-home-claude/949fa771-727b-5d4f-9694-d9c626dd6ab8/scratchpad/eagle_preview.png')
print('ok')
