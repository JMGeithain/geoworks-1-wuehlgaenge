#!/usr/bin/env python3
"""Zeichnet die Bilder von Wuehlgaenge fuer GeoWorks 1 (Erdstuecke, Tiere,
Vorraete, Wiese) mit den 16 Standardfarben in sechs Groessen (6/8 .. 20/8).

Schreibt
  app/bilder.inc   Nummern, Farben und die Tabelle: Block, Lage, Groesse
  app/bilder.h     dasselbe fuer C
  app/bilder.bin   die Bilder selbst; tools/pack_geo.py macht daraus eigene
                   Ressourcen, die GEOS erst bei Bedarf laedt
  docs/figuren.png Uebersicht

Aufbau eines Bildes: je Zeile ein Wort (Lage ab Blockanfang), dann die Zeilen
als Laeufe. Ein Lauf ist ein Byte: oben fuenf Bit Farbe (Index in COLORS), unten
drei Bit Laenge 1..6; bei 7 folgt die Laenge im naechsten Byte. 0 = Zeilenende.

Aufruf: python3 tools/make_sprites.py    (braucht numpy, pillow, cairocffi)
Copyright 2026 Johannes Moeller, Syhra - Apache License 2.0"""
from pathlib import Path
import math, struct
import numpy as np
from PIL import Image
import cairocffi as cairo

EGA = [(0,0,0),(0,0,170),(0,170,0),(0,170,170),(170,0,0),(170,0,170),(170,85,0),(170,170,170),
       (85,85,85),(85,85,255),(85,255,85),(85,255,255),(255,85,85),(255,85,255),(255,255,85),(255,255,255)]
SCALES = (6, 8, 11, 14, 16, 20)
CELL = 46
OS = 8                                    # so viele Teilpunkte je Bildpunkt
BLOCK = 15000                             # groesster Bilderblock

# Farben: Name -> zwei Standardfarben, die sich schachbrettartig abwechseln
COLORS = [('CLEAR',None,None), ('BLACK',0,0), ('BLUE',1,1), ('GREEN',2,2), ('RED',4,4), ('VIOLET',5,5),
    ('BROWN',6,6), ('LGREY',7,7), ('DGREY',8,8), ('LBLUE',9,9), ('LGREEN',10,10), ('LCYAN',11,11),
    ('LRED',12,12), ('YELLOW',14,14), ('WHITE',15,15), ('NAVY',1,0), ('SOILD',6,0), ('CREAM',14,15),
    ('SAND',14,6), ('ROSE',12,15), ('ORANGE',12,14), ('SKY',11,15), ('SILVER',7,15), ('ASH',8,7),
    ('MAROON',4,0), ('DGREEN',2,0), ('FOX',6,12)]
for i, c in enumerate(COLORS): globals()[c[0]] = i
OUT = BLACK
# Farben der FreeGEOS-Bilder -> hier
MAP = {'333366':DGREY, '666699':LGREY, 'ff9999':ROSE, 'cc6666':LRED, 'ff9933':FOX, 'cc6633':BROWN, 'ffeec4':CREAM,
    'd9d4cc':LGREY, 'a69c91':DGREY, '999999':LGREY, '666666':DGREY, '2b2622':BLACK,
    '3366cc':LBLUE, 'cc3333':LRED, '339933':GREEN, '9933cc':VIOLET, 'ffcc33':YELLOW, 'e6a817':BROWN, 'ffffcc':WHITE,
    '26263d':BLACK, '663333':BLACK, '330000':BLACK, '330a0d':BLACK, '331a0d':BLACK, '336633':GREEN,
    '4db34d':LGREEN, '1f6b2e':BLACK, 'ff8026':ORANGE, 'cc4d00':RED, 'ffffff':WHITE, 'e6336b':LRED, 'ffb3cc':WHITE,
    'bf7326':BROWN, 'e6b36b':YELLOW, 'd9a63d':SAND, 'ffe08a':CREAM, '7a4a1f':SOILD, 'b38050':BROWN, 'fff0cc':CREAM,
    '8c4a1f':RED, 'c98a55':WHITE, '3d57c2':LBLUE, 'a8b8ff':WHITE, '1f2b73':BLUE, '2e8c3d':GREEN, '99e65c':LGREEN,
    'ffcc00':YELLOW, 'b37700':BROWN, 'ffff99':WHITE, 'e68a8a':ROSE, 'a64d4d':RED, '8c5426':BROWN,
    'cccccc':WHITE, 'e6b35c':SAND, 'ffe0a3':WHITE, 'ffdd33':YELLOW, '993333':RED, '6699ff':LCYAN, '99ccff':SKY,
    '006633':BLACK, '66cc66':LGREEN, '996600':BROWN, 'cc99ff':VIOLET}
hexc = MAP.__getitem__

# ------------------------------------------------------------- Zeichenhilfe
class C:
    """Flaeche w x h Einheiten; (ax, ay) = Bezugspunkt fuer das Programm"""
    def __init__(s, w, h, ax, ay, z):
        s.z = z/8; s.w, s.h = math.ceil(w*s.z), math.ceil(h*s.z)
        s.ax, s.ay = round(ax*s.z), round(ay*s.z)
        s.sf = cairo.ImageSurface(cairo.FORMAT_ARGB32, s.w*OS, s.h*OS)
        s.c = cairo.Context(s.sf); s.c.scale(OS*s.z, OS*s.z); s.c.set_antialias(cairo.ANTIALIAS_NONE)
        s.c.set_line_join(cairo.LINE_JOIN_ROUND); s.c.set_line_cap(cairo.LINE_CAP_ROUND)
    def src(s, col): s.c.set_source_rgb(col/255, 0, 0)      # die Farbnummer steht im roten Teil
    def paint(s, fill, line=OUT, w=1.5):
        """den Pfad fuellen und umranden; Linien nie duenner als gut ein Punkt"""
        if line is not None:
            w = max(w, 1.05/s.z)
            s.src(line); s.c.set_line_width(2*w if fill is not None else w)
            s.c.stroke_preserve()
        if fill is not None: s.src(fill); s.c.fill()
        else: s.c.new_path()
    def ell(s, x, y, rx, ry, fill, line=OUT, w=1.5, rot=0):
        s.c.new_path(); s.c.save(); s.c.translate(x, y); s.c.rotate(math.radians(rot)); s.c.scale(rx, ry); s.c.arc(0, 0, 1, 0, 7); s.c.restore(); s.paint(fill, line, w)
    def blob(s, pts, fill, line=OUT, w=1.5, closed=True):
        """glatte Kurve durch die Punkte (Catmull-Rom)"""
        n = len(pts); g = (lambda i: pts[i % n]) if closed else (lambda i: pts[max(0, min(n-1, i))])
        s.c.new_path(); s.c.move_to(*pts[0])
        for i in range(n if closed else n-1):
            a, b, c, d = g(i-1), g(i), g(i+1), g(i+2)
            s.c.curve_to(b[0]+(c[0]-a[0])/6, b[1]+(c[1]-a[1])/6, c[0]-(d[0]-b[0])/6, c[1]-(d[1]-b[1])/6, *c)
        if closed: s.c.close_path()
        s.paint(fill, line, w)
    def poly(s, pts, fill, line=OUT, w=1.5, closed=True):
        s.c.new_path()
        for p in pts: s.c.line_to(*p)
        if closed: s.c.close_path()
        s.paint(fill, line, w)
    def codes(s):
        """je Bildpunkt gewinnt die haeufigste Farbe, Schwarz ein wenig bevorzugt"""
        a = np.frombuffer(bytes(s.sf.get_data()), np.uint8).reshape(s.h*OS, s.w*OS, 4)
        k = np.where(a[..., 3] > 0, a[..., 2], 0)
        return vote(k, s.h, s.w, OS)

def vote(k, h, w, os, black=1.25):
    k = k.reshape(h, os, w, os).transpose(0, 2, 1, 3).reshape(h, w, os*os)
    n = np.stack([(k == c).sum(2) for c in range(len(COLORS))], 2).astype(float); n[..., BLACK] *= black
    return n.argmax(2)

class R:
    """fertig gerechnetes Bild (Erdstuecke)"""
    def __init__(s, pix, ax, ay): s.p = pix; s.h, s.w = pix.shape; s.ax, s.ay = ax, ay
    def codes(s): return s.p

# --------------------------------------------------------------- Erdstuecke
def tile_pic(z, mask):
    """Ein Stueck Erde mit Gaengen. mask: 1 oben, 2 rechts, 4 unten, 8 links.
    Gerechnet: Abstand zum Gang -> Boden, Wand, Erde; Licht von links oben."""
    n = CELL*z//8; u = 5; N = n*u; zz = n/CELL
    g = (np.arange(N)+.5)/u/zz; X, Y = np.meshgrid(g, g); c = CELL/2; rad = 10.5
    rng = np.random.default_rng(100+mask); wob = lambda a, k: .55*np.sin(a*.42+k)+.4*np.sin(a*.83+2*k)
    fade = lambda v: np.clip(np.minimum(v, CELL-v)/7, 0, 1)      # an den Kanten passt alles zusammen
    ds = [np.hypot(X-c, Y-c)-rad-.8]
    if mask & 1: ds.append(np.where(Y <= c, np.abs(X-c+wob(Y, 1)*fade(Y))-rad, 99))
    if mask & 4: ds.append(np.where(Y >= c, np.abs(X-c+wob(Y, 3)*fade(Y))-rad, 99))
    if mask & 2: ds.append(np.where(X >= c, np.abs(Y-c+wob(X, 5)*fade(X))-rad, 99))
    if mask & 8: ds.append(np.where(X <= c, np.abs(Y-c+wob(X, 7)*fade(X))-rad, 99))
    k = 2.2; d = -np.log(sum(np.exp(-np.minimum(v, 40)/k) for v in ds))*k+.7     # weich verschmelzen
    gy, gx = np.gradient(d); gl = np.hypot(gx, gy)+1e-6; lit = (gx*-.62+gy*-.78)/gl          # >0: Wand liegt links oben
    # Boden cremefarben, unter der Wand links oben im Schatten
    p = np.full((N, N), CREAM)
    p[(-d < 1.6+3.4*np.clip(lit, 0, 1)) & (lit > .15)] = SAND
    for _ in range(9):                               # Kruemel
        px, py = rng.uniform(3, 43, 2); r = rng.uniform(.5, .9); i, j = int(py*zz*u), int(px*zz*u)
        if d[i, j] < -4.6: p[np.hypot(X-px, Y-py) < max(r, .62/zz)] = SAND
    # Erde: braun, unten rechts an der Wand hell, sonst dunkle Flecken
    soil = d > 0; p[soil] = BROWN
    for _ in range(15):
        px, py, a = rng.uniform(1, 45), rng.uniform(1, 45), rng.uniform(1.6, 3.6)
        q = np.hypot((X-px)/1.7, Y-py) < a; p[q & (d > 1.7)] = SOILD
    p[soil & (d < 2.6) & (lit > .2)] = SOILD
    p[(d > .5) & (d < 1.7) & (lit < -.35)] = SAND
    line = max(.75, .52/zz); p[np.abs(d-.1) < line] = BLACK
    for _ in range(30):                              # Kieselsteine, nur in der Erde
        px, py, r = rng.uniform(3, 43), rng.uniform(3, 43), rng.uniform(1.2, 2.5); i, j = int(py*zz*u), int(px*zz*u)
        if d[i, j] < r+2: continue
        q = np.hypot((X-px)/1.25, Y-py)/r; e = 1+max(.35, .8/zz/r)
        p[q < e] = BLACK; p[q < 1] = LGREY
        if r > 1.6: p[np.hypot((X-px+r*.35)/1.25, Y-py+r*.35) < r*.45] = WHITE
    w = 1/zz                                         # Kante des Stuecks, einen Punkt breit
    e = (X > CELL-w) | (Y > CELL-w); p[e & soil] = BLACK; p[e & ~soil & (d < -line)] = SAND
    return R(vote(p, n, n, u, 1.1), n//2, n//2)

# ------------------------------------------------------- Die vier Sammler
MOLE, MOLEL, PINK, PINKD = hexc('333366'), hexc('666699'), hexc('ff9999'), hexc('cc6666')
HAM, HAMD, CREME = hexc('ff9933'), hexc('cc6633'), hexc('ffeec4')
RAB, RABD = hexc('d9d4cc'), hexc('a69c91')
BAD, BADD, BLK = hexc('999999'), hexc('666666'), hexc('2b2622')
SCARF = [hexc('3366cc'), hexc('cc3333'), hexc('339933'), hexc('9933cc')]
def scarf(g, cx, y, w, col):
    g.blob([(cx-w,y-4),(cx,y+1),(cx+w,y-4),(cx+w-1,y+2),(cx,y+8),(cx-w+1,y+2)], col, OUT, 1.2)
    g.poly([(cx+3,y+5),(cx+12,y+4),(cx+10,y+14)], col, OUT, 1.2)

def bust(z, a, up=False):
    """Brustbild, 72 x 70; Bezugspunkt unten Mitte. Augenmitte bei y = 36"""
    g = C(76, 72, 38, 70, z); cx = 38
    if a == 0:                                      # Maulwurf mit Grubenlampe
        g.blob([(cx,14),(cx+17,20),(cx+24,38),(cx+27,58),(cx+24,71),(cx-24,71),(cx-27,58),(cx-24,38),(cx-17,20)], MOLE)
        g.ell(cx, 64, 14, 9, MOLEL, None)
        g.ell(cx, 46, 13, 8.5, MOLEL, None)
        g.blob([(cx-17,24),(cx-14,11),(cx,5),(cx+14,11),(cx+17,24),(cx,20.5)], hexc('ffcc33'))
        g.blob([(cx-22,25.5),(cx-12,22),(cx,20.5),(cx+12,22),(cx+22,25.5),(cx+12,26.5),(cx,25),(cx-12,26.5)], hexc('e6a817'), OUT, 1.2)
        g.ell(cx, 14, 5, 5, hexc('999999'), OUT, 1.2); g.ell(cx, 14, 3.2, 3.2, hexc('ffffcc'), None)
        g.ell(cx, 43.6, 6.4, 4.8, PINK, OUT, 1.2); g.ell(cx-2, 42, 1.8, 1.1, WHITE, None)
        for s in (-1, 1): g.poly([(cx+s*12,46),(cx+s*20,44.5)], None, hexc('26263d'), .8, False); g.poly([(cx+s*12,48),(cx+s*20,49)], None, hexc('26263d'), .8, False)
    elif a == 1:                                    # Hamster mit dicken Backen
        for s in (-1, 1): g.ell(cx+s*18, 14, 8, 8, HAM); g.ell(cx+s*18, 15, 4.4, 4.6, PINK, None)
        g.blob([(cx,44),(cx+22,50),(cx+27,62),(cx+24,71),(cx-24,71),(cx-27,62),(cx-22,50)], HAM)
        g.ell(cx, 65, 15, 10, CREME, None)
        g.blob([(cx,9),(cx+18,14),(cx+26,29),(cx+31,42),(cx+25,54),(cx+10,57),(cx-10,57),(cx-25,54),(cx-31,42),(cx-26,29),(cx-18,14)], HAM)
        for s in (-1, 1): g.ell(cx+s*18, 45, 11.5, 9.5, CREME, None); g.ell(cx+s*22, 44, 4.6, 3.2, PINK, None)
        g.ell(cx, 48, 9, 7, CREME, None)
        g.blob([(cx-4,10),(cx+4,10),(cx+3,22),(cx,28),(cx-3,22)], HAMD, None)
        g.ell(cx, 42.6, 3.8, 2.9, hexc('663333'), None); g.ell(cx-1.2, 41.7, 1.1, .8, WHITE, None)
    elif a == 2:                                    # Kaninchen, ein Ohr geknickt
        g.blob([(cx-14,24),(cx-19,10),(cx-16,1.6),(cx-9,3),(cx-5,16),(cx-6,24)], RAB); g.blob([(cx-13,20),(cx-15.4,10),(cx-13.6,5),(cx-10,8),(cx-8.4,20)], PINK, None)
        g.blob([(cx+6,24),(cx+6,12),(cx+12,3),(cx+20,3),(cx+29,11),(cx+30,20),(cx+24,20),(cx+18,13),(cx+15,24)], RAB); g.blob([(cx+20,6),(cx+26,11),(cx+27.6,17.6),(cx+22,13)], PINK, None)
        g.blob([(cx,46),(cx+20,52),(cx+25,63),(cx+23,71),(cx-23,71),(cx-25,63),(cx-20,52)], RAB)
        g.ell(cx, 66, 13, 9, WHITE, None)
        g.blob([(cx,17),(cx+16,20),(cx+24,32),(cx+25,45),(cx+15,55),(cx,57),(cx-15,55),(cx-25,45),(cx-24,32),(cx-16,20)], RAB)
        for s in (-1, 1): g.ell(cx+s*6, 48.6, 7.4, 6, WHITE, None); g.ell(cx+s*18, 46.4, 4, 2.8, PINK, None)
        g.poly([(cx-3.4,41.8),(cx+3.4,41.8),(cx,45.6)], PINKD, OUT, .9)
    else:                                           # Dachs
        for s in (-1, 1): g.ell(cx+s*20, 17, 6.8, 6.8, BADD); g.ell(cx+s*20, 18, 3.6, 3.6, WHITE, None)
        g.blob([(cx,46),(cx+24,50),(cx+30,62),(cx+27,71),(cx-27,71),(cx-30,62),(cx-24,50)], BAD)
        g.ell(cx, 67, 14, 8, BLK, None)
        g.blob([(cx,10),(cx+16,14),(cx+26,29),(cx+25,44),(cx+13,55),(cx,58),(cx-13,55),(cx-25,44),(cx-26,29),(cx-16,14)], WHITE)
        for s in (-1, 1): g.blob([(cx+s*7,11.6),(cx+s*15,14.4),(cx+s*21,29),(cx+s*19,44),(cx+s*12,51),(cx+s*5.4,46),(cx+s*4,34),(cx+s*4.4,20)], BLK, None)
        g.ell(cx, 43.6, 5.4, 4, BLK, None); g.ell(cx-1.6, 42.3, 1.5, 1, WHITE, None)
    scarf(g, cx, 57, 18, SCARF[a])
    fur = (PINK, HAM, RAB, BADD)[a]
    for s in (-1, 1):
        x = (cx+s*30, 40) if up else (cx+s*22, 65)
        g.ell(x[0], x[1], 6.6, 6, fur, OUT, 1.3)
        for k in (-1, 0, 1): g.poly([(x[0]+k*2.6, x[1]-6 if up else x[1]+5.4), (x[0]+k*2.2, x[1]-2.6 if up else x[1]+2.2)], None, OUT, .8, False)
    return g

def figur(z, a, f):
    """Spielfigur im Gang, 30 x 34; Bezugspunkt zwischen den Fuessen.
    f = 0 steht, 1 und 2 laeuft"""
    g = C(34, 38, 17, 35, z); cx = 17
    body, foot = (MOLE, HAM, RAB, BAD)[a], (PINK, PINK, WHITE, BLK)[a]; q = {0: 0, 1: 1, 2: -1}[f]
    if a == 1 or a == 3: g.ell(5.6, 28, 3.2, 2.6, body, OUT, 1)
    if a == 2: g.ell(6, 28, 3.6, 3.4, WHITE, OUT, 1)
    g.ell(cx-4.5+q*2.2, 34-max(q, 0)*2.4, 4.4, 2.3, foot, OUT, 1); g.ell(cx+4.5+q*2.2, 34-max(-q, 0)*2.4, 4.4, 2.3, foot, OUT, 1)
    if a == 2:
        g.blob([(13,13),(10,5),(12,1.4),(15,3.4),(16,12)], RAB, OUT, 1); g.blob([(18,12),(18.4,4),(21,1.4),(23.4,4.4),(21,13)], RAB, OUT, 1)
    if a in (1, 3):
        for x in (9, 24): g.ell(x, 9.6, 3.2, 3.2, body if a == 1 else BADD, OUT, 1)
    g.blob([(cx,17),(cx+9,21),(cx+10,29),(cx+6,33.4),(cx-6,33.4),(cx-10,29),(cx-9,21)], body, OUT, 1.1)
    g.ell(cx+1.6, 28.6, 5, 4.4, (MOLEL, CREME, WHITE, BADD)[a], None)
    g.blob([(cx,6),(cx+9,8.6),(cx+12,15.4),(cx+8,22.4),(cx,24),(cx-8,22.4),(cx-11,15.4),(cx-8,8.6)], WHITE if a == 3 else body, OUT, 1.1)
    if a == 1: g.ell(cx+7, 18.6, 5, 4, CREME, None); g.ell(cx-4, 19, 4, 3.6, CREME, None)
    if a == 3:
        g.blob([(cx-4,7.4),(cx,7.6),(cx+1,15),(cx-1,22),(cx-6,20),(cx-7.4,13)], BLK, None); g.blob([(cx+5,7.6),(cx+8.6,9.4),(cx+11,15),(cx+9,20.6),(cx+6,19),(cx+4.6,13)], BLK, None)
    if a == 0:
        g.blob([(cx-9,11),(cx-6,5),(cx,2.6),(cx+6,5),(cx+9.6,11),(cx,9.4)], hexc('ffcc33'), OUT, 1.1); g.ell(cx+3, 6.6, 2.3, 2.3, hexc('ffffcc'), OUT, .8)
    for x in (cx-2, cx+7.4): g.ell(x, 14.4, 2.5, 3, WHITE, hexc('330000'), .6); g.ell(x+.7, 14.8, 1.4, 1.9, hexc('330000'), None)
    n = (cx+3.4, 18.8); r = 2.9 if a == 0 else 1.7; g.ell(n[0], n[1], r, r*.8, PINK if a in (0, 2) else BLK, OUT, .7)
    g.blob([(cx-7.6,22),(cx,24.6),(cx+7.6,22),(cx+7,25),(cx,27.4),(cx-7,25)], SCARF[a], OUT, .8)
    if a == 0:
        for x in (cx-9.4, cx+10): g.ell(x, 27.4+(q if x < cx else -q), 3.4, 2.8, PINK, OUT, .9)
    return g

# ------------------------------------------------------------- Die Vorraete
def vorrat(z, k):
    """24 x 26, Bezugspunkt Mitte"""
    g = C(26, 28, 13, 14, z); leaf, leafd = hexc('4db34d'), hexc('1f6b2e')
    if k == 0:                                      # Moehre
        for a in (-26, 0, 26): g.ell(15.5+a*.13, 5.6, 2, 4.6, leaf, leafd, .8, a)
        g.blob([(11,10),(16,8.6),(20,11),(19,16),(12,25),(9.6,26),(9.6,22)], hexc('ff8026'), OUT, 1.1)
        for p in ([(11.6,14),(14.6,14.8)], [(15,18.6),(12.4,18)], [(17.6,12.8),(15.4,12)]): g.poly(p, None, hexc('cc4d00'), .9, False)
    elif k == 1:                                    # Radieschen
        for a in (-24, 6, 32): g.ell(13+a*.14, 6, 2.6, 5, leaf, leafd, .8, a)
        g.blob([(13,24),(12,27.4),(13.6,24)], None, hexc('ffffff'), 1.2, False); g.ell(13, 17, 7.4, 7, hexc('e6336b'), OUT, 1.1)
        g.blob([(8,21),(13,23.8),(18,21),(13,22)], WHITE, None); g.ell(10.4, 14, 1.8, 1.4, hexc('ffb3cc'), None)
    elif k == 2:                                    # Haselnuss
        g.blob([(13,3),(19,8),(21,15),(18,22),(13,25),(8,22),(5,15),(7,8)], hexc('bf7326'), OUT, 1.1)
        g.blob([(4,12),(6,5),(13,2),(20,5),(22,12),(18,10.6),(15.4,13),(13,10.6),(10.6,13),(8,10.6)], leaf, leafd, 1)
        g.ell(9.6, 17, 1.6, 3, hexc('e6b36b'), None, rot=14)
    elif k == 3:                                    # Eichel
        g.blob([(6.4,11),(19.6,11),(19,18),(13,26),(7,18)], hexc('d9a63d'), OUT, 1.1); g.ell(10, 16, 1.4, 3, hexc('ffe08a'), None)
        g.blob([(4.4,11),(6,6),(13,3.4),(20,6),(21.6,11),(13,13)], hexc('7a4a1f'), OUT, 1.1); g.poly([(13,4),(14,1)], None, OUT, 1.8, False)
        for x, y in ((9,8.4),(13,7),(17,8.4),(11,10.6),(15,10.6)): g.ell(x, y, .9, .7, hexc('b38050'), None)
    elif k == 4:                                    # Steinpilz
        g.blob([(9.6,13),(16.4,13),(18,22),(13,25.4),(8,22)], hexc('fff0cc'), OUT, 1.1)
        g.blob([(2.4,13.6),(5,6),(13,2.6),(21,6),(23.6,13.6),(13,15.6)], hexc('8c4a1f'), OUT, 1.1); g.ell(9, 7.6, 3, 1.8, hexc('c98a55'), None, rot=-24)
    elif k == 5:                                    # Heidelbeeren
        g.ell(18.4, 6.4, 4.6, 2.2, leaf, leafd, .9, -28); g.ell(9.6, 5.6, 4.6, 2.2, leaf, leafd, .9, 24)
        for x, y in ((8.4,13.6),(17.6,13.6),(13,20)): g.ell(x, y, 5.2, 5.2, hexc('3d57c2'), OUT, 1); g.ell(x-1.6, y-1.8, 1.5, 1.2, hexc('a8b8ff'), None); g.ell(x+1, y+.6, 1.3, 1.1, hexc('1f2b73'), None)
    elif k == 6:                                    # Erbsenschote
        g.blob([(3,8),(8,17),(16,22.6),(24,21),(18,25.4),(9,23),(3.4,16)], hexc('2e8c3d'), OUT, 1.1)
        for x, y in ((7.4,12.4),(11.8,16.8),(17.4,19.4)): g.ell(x, y, 3.5, 3.5, hexc('99e65c'), OUT, .9); g.ell(x-1, y-1.1, 1, .8, WHITE, None)
        g.blob([(3,8),(2.6,4),(5,2)], None, leafd, 1.5, False)
    else:                                           # die goldene Nuss, zaehlt 3
        for i in range(8): a = math.pi*i/4; g.poly([(13+10.6*math.cos(a), 14+10.6*math.sin(a)), (13+12.6*math.cos(a), 14+12.6*math.sin(a))], None, hexc('ffcc00'), 1.4, False)
        g.blob([(13,4),(18.6,8.6),(20.4,15),(17.6,21.4),(13,24),(8.4,21.4),(5.6,15),(7.4,8.6)], hexc('ffcc33'), OUT, 1.2)
        g.blob([(13,4.6),(11.4,14),(13,23.4)], None, hexc('b37700'), 1.1, False); g.ell(9.6, 12, 1.6, 3.4, hexc('ffff99'), None, rot=12)
        g.blob([(16.4,9),(15.6,14),(16.6,19)], None, hexc('b37700'), .9, False)
    return g

def wurm(z, k):
    """Regenwurm guckt aus der Erde, k = wie weit; Bezugspunkt: Loch"""
    g = C(30, 36, 13, 31, z); h = (7, 15, 23)[k]; col, dk = hexc('e68a8a'), hexc('a64d4d')
    g.ell(13, 31, 10, 3.6, hexc('331a0d'), None)
    y = 31-h
    pts = [(13,31),(12-k,31-h*.45),(15,y)]
    for w, c in ((9.4, OUT), (7, col)):
        g.c.new_path(); g.c.move_to(*pts[0]); g.c.curve_to(pts[1][0]-3, pts[1][1]+3, pts[1][0]+1, pts[1][1]-4, *pts[2]); g.src(c); g.c.set_line_width(w); g.c.stroke()
    if k: g.poly([(8.6,31-h*.34),(15,31-h*.4)], None, dk, 1.1, False)
    if k > 1: g.poly([(8.6,31-h*.6),(15,31-h*.62)], None, dk, 1.1, False)
    g.ell(15.4, y, 5.4, 4.8, col, OUT, 1.1)
    for x in (13.6, 18.4): g.ell(x, y-1.6, 2, 2.4, WHITE, OUT, .6); g.ell(x+.4, y-1.2, 1, 1.3, OUT, None)
    g.blob([(14,y+2),(16.4,y+3),(18.6,y+1.8)], None, OUT, .9, False)
    g.blob([(5,31.6),(8,33.4),(13,34.4),(18,33.4),(21,31.6),(18,35),(8,35)], hexc('8c5426'), OUT, .9)
    return g

def pfeil(z, d, k):
    """Schild am Rand: d = 0 nach unten, 1 nach oben, 2 rechts, 3 links;
    k = 0 normal, 1 unter dem Zeiger, 2 gesperrt"""
    g = C(20, 20, 10, 10, z); g.c.translate(10, 10); g.c.rotate(math.radians((90, -90, 0, 180)[d]))
    if k == 2:
        g.ell(0, 0, 6.6, 6, hexc('999999'), OUT, 1.1); g.ell(-1.6, -2, 2.6, 1.8, hexc('cccccc'), None); return g
    col, hi = (hexc('e6b35c'), hexc('ffe0a3')) if not k else (hexc('ffdd33'), hexc('ffffcc'))
    g.poly([(-6.4,-3.4),(0,-3.4),(0,-7.4),(7.6,0),(0,7.4),(0,3.4),(-6.4,3.4)], col, OUT, 1.2)
    g.poly([(-5.4,-1.6),(1.6,-1.6),(1.6,-4.2)], None, hi, 1, False); return g

# ------------------------------------------- Augen und Maeuler, fuer alle vier
def eyes(z, kind):
    """Bezugspunkt: Mitte zwischen den Augen"""
    g = C(44, 20, 22, 10, z); d = 10; dark = hexc('330000')
    for sx in (-1, 1):
        x = 22+sx*d
        if kind in 'LMRD':
            g.ell(x, 10, 5.6, 6.8, WHITE, dark, 1.1)
            px = x+{'L':-2.1,'R':2.1}.get(kind, 0); py = 10+(2.2 if kind == 'D' else .4)
            g.ell(px, py, 3.4, 4.2, dark, None); g.ell(px-1.1, py-1.6, 1.3, 1.3, WHITE, None)
        elif kind == 'B':                           # zu
            g.blob([(x-5.5,10),(x-2.5,12.6),(x+2.5,12.6),(x+5.5,10)], None, dark, 2, False)
        elif kind == 'H':                           # lacht
            g.blob([(x-5.5,12.5),(x-2.8,8),(x+2.8,8),(x+5.5,12.5)], None, dark, 2.3, False)
        elif kind == 'S':                           # traurig
            g.ell(x, 11.5, 5, 5.8, WHITE, dark, 1.1); g.ell(x, 13.2, 3.2, 3.6, dark, None); g.ell(x-1, 12, 1.2, 1.2, WHITE, None)
            g.blob([(x+sx*6,5.6),(x,3.4),(x-sx*5,1.6)], None, dark, 1.8, False)
    return g

def mouth(z, who, kind):
    """Bezugspunkt: gleich unter der Nase"""
    g = C(24, 14, 12, 1, z); dark = hexc('330000')
    if kind == 'N': g.blob([(6,3),(9,5.4),(12,3.2),(15,5.4),(18,3)], None, dark, 1.5, False)
    elif kind == 'O':
        g.blob([(5,2.6),(12,4),(19,2.6),(17,9),(12,11.5),(7,9)], hexc('993333'), dark, 1)
        g.blob([(8,9.3),(12,7),(16,9.3),(12,11.4)], hexc('ff9999'), None)
    else: g.blob([(7,7.5),(10,4.6),(14,4.6),(17,7.5)], None, dark, 1.6, False)
    return g

GOLD = hexc('ffcc33')
def stern(z, r):
    g = C(16, 16, 8, 8, z); p = []
    for i in range(8): a = math.pi*i/4; q = r if not i & 1 else r*.3; p.append((8+q*math.sin(a), 8-q*math.cos(a)))
    g.poly(p, hexc('ffff99') if r < 7 else WHITE, GOLD, .7); return g
def falter(z, o):
    """Schmetterling, o = wie weit die Fluegel offen sind"""
    g = C(28, 24, 14, 12, z)
    for sx in (-1, 1):
        g.ell(14+sx*6.5*o, 8, 6*o, 6.4, hexc('6699ff'), hexc('333366'), .9, sx*-20); g.ell(14+sx*5*o, 16, 4.6*o, 4.8, hexc('99ccff'), hexc('333366'), .9)
        g.ell(14+sx*7*o, 7.5, 2*o, 2.4, WHITE, None)
        g.blob([(14,6),(14+sx*2,3),(14+sx*4,1.6)], None, hexc('333366'), .9, False)
    g.ell(14, 12, 1.5, 6.5, hexc('333366'), None); return g
def bluete(z, k):
    """Wiesenblumen, Bezugspunkt unten"""
    if k == 3:                                      # Pilz
        g = C(30, 30, 15, 28, z)
        g.blob([(11,16),(19,16),(20,26),(15,28),(10,26)], hexc('ffffcc'), OUT, 1.1)
        g.blob([(2,16),(5,7),(15,2),(25,7),(28,16),(15,19)], hexc('cc3333'), OUT, 1.2)
        for x, y, r in ((9,10,2),(16,6.5,2.3),(22,12,1.9),(14,14,1.6)): g.ell(x, y, r, r*.85, WHITE, None)
        return g
    if k == 4:                                      # Klee
        g = C(20, 20, 10, 18, z)
        for a in (0, 1, 2):
            w = math.radians(-90+120*a); g.ell(10+4.4*math.cos(w), 10+4*math.sin(w), 4.2, 3.8, hexc('339933'), hexc('006633'), .8)
            g.ell(10+4*math.cos(w), 10+3.6*math.sin(w), 1.8, 1.6, hexc('66cc66'), None)
        return g
    g = C(18, 22, 9, 20, z)
    g.blob([(9,8),(8.4,14),(9.4,20)], None, hexc('006633'), 1.5, False); g.ell(12, 16, 3.2, 1.5, hexc('339933'), hexc('006633'), .5, -25)
    col = ('ffffff', 'ffcc33', 'cc99ff')[k]
    for a in range(7): w = math.tau*a/7; g.ell(9+4.2*math.cos(w), 7.6+3.7*math.sin(w), 2.5, 2.3, hexc(col), hexc('336633'), .5)
    g.ell(9, 7.6, 2.2, 1.9, hexc('ffcc00' if k != 1 else '996600'), None); return g



def sprites(z):
    S = {}
    for m in (3, 5, 6, 7, 9, 10, 11, 12, 13, 14, 15): S['TILE%d'%m] = tile_pic(z, m)
    for i in range(4):
        for f in range(3): S['FIG%d%d'%(i, f)] = figur(z, i, f)
    for i in range(4): S['BUST%d'%i] = bust(z, i); S['BUSTUP%d'%i] = bust(z, i, True)
    for k in 'LMRDBHS': S['EYE_%s'%k] = eyes(z, k)
    for k in 'NOS': S['MOUTH_%s'%k] = mouth(z, 0, k)
    for k in range(8): S['ITEM%d'%k] = vorrat(z, k)
    for k in range(3): S['WORM%d'%k] = wurm(z, k)
    for d in range(4):
        for k in range(3): S['ARROW%d%d'%(d, k)] = pfeil(z, d, k)
    for i, r in enumerate((3, 5, 7.4)): S['STAR%d'%i] = stern(z, r)
    for i, o in enumerate((1, .62, .25)): S['FLY%d'%i] = falter(z, o)
    for k in range(5): S['DECO%d'%k] = bluete(z, k)
    return S

# ------------------------------------------------------------ Lauflaengen
def row_code(r):
    r = [int(v) for v in r]; out = bytearray(); i = 0; n = len(r)
    while n and r[n-1] == CLEAR: n -= 1
    while i < n:
        j = i
        while j < n and r[j] == r[i] and j-i < 255: j += 1
        out += bytes((r[i]<<3 | j-i,)) if j-i < 7 else bytes((r[i]<<3 | 7, j-i)); i = j
    return bytes(out)+b'\0'

# -------------------------------------------------- Holz und Gras, je 128 x 64
def grain():
    """Holz: Stufen 0..15, setzt sich an allen Raendern nahtlos fort"""
    rng = np.random.default_rng(7); f = np.zeros((64, 128)); y, x = np.mgrid[0:64, 0:128]
    warp = 2.2*np.sin(math.tau*(x/128+.1))+1.3*np.sin(math.tau*(2*x/128+.6))+.9*np.sin(math.tau*(x/128+2*y/64))
    for k, a in ((3, 1.), (7, .8), (13, .6), (21, .45)): f += a*np.sin(math.tau*(k*(y+warp)/64)+rng.uniform(0, 6)+.8*np.sin(math.tau*x/128+k))
    for _ in range(160):                          # Poren
        px, py, l = rng.integers(128), rng.integers(64), rng.integers(4, 15)
        f[py, (px+np.arange(l)) % 128] -= rng.uniform(.4, 1.6)
    f = (f-f.mean())/f.std(); return np.clip(np.round(8.5+3.1*f), 0, 15).astype(int)
def grass():
    """Wiese: gruen, darauf helle Halme mit dunklem Fuss"""
    rng = np.random.default_rng(3); f = np.full((64, 128), 2)
    for _ in range(150):
        px, py, l, s = rng.integers(128), rng.integers(64), rng.integers(3, 7), rng.uniform(-.5, .5)
        for i in range(l): f[(py-i) % 64, int(px+s*i) % 128] = 0 if i == 0 else 10
    return f
def textures():
    """[helles Holz, dunkles Holz, Gras], ein Byte je Punkt"""
    v = grain(); y, x = np.mgrid[0:64, 0:128]; chk = (x+y) & 1
    light = np.where(v < 5, 14, np.where(chk, 14, 15))
    dark = np.where(v < 3, 0, np.where(v < 6, np.where(chk, 0, 6), 6))
    return [t.astype(np.uint8) for t in (light, dark, grass())]

def sheet(sets, keys, path, width=1100):
    im = np.full((6000, width, 3), (0, 170, 0), np.uint8); y = m = 0; E = np.array(EGA, np.uint8)
    lo = np.array([0]+[c[1] for c in COLORS[1:]]); hi = np.array([0]+[c[2] for c in COLORS[1:]])
    for i in keys:
        x = 0; y += m+6; m = 0
        for n, p in sets[i].items():
            h, w = p.shape
            if x+w > width: x = 0; y += m+2; m = 0
            t = im[y:y+h, x:x+w]; yy, xx = np.mgrid[0:h, 0:w]
            t[:] = np.where((p == CLEAR)[..., None], t, E[np.where((xx+yy) & 1, hi[p], lo[p])]); x += w+3; m = max(m, h)
    Image.fromarray(im[:y+m+4]).save(path)

def main():
    root = Path(__file__).resolve().parent.parent
    blocks = [b''.join(t.tobytes() for t in textures())]; tab = []; sets = []
    for z in SCALES:
        S = sprites(z); names = list(S); blk = bytearray(); row = []; prev = {}
        for n in names:
            c = S[n]; p = c.codes(); prev[n] = p; assert p.shape == (c.h, c.w) and max(c.w, c.h) < 256
            seen = {}; dat = b''; pos = []
            for r in p:
                q = row_code(r)
                if q not in seen: seen[q] = len(dat); dat += q
                pos.append(seen[q])
            if len(blk)+2*c.h+len(dat) > BLOCK: blocks.append(bytes(blk)); blk = bytearray()
            o = len(blk); base = o+2*c.h
            blk += struct.pack('<%dH'%c.h, *(base+v for v in pos))+dat
            if len(blk) & 1: blk += b'\0'
            row.append((len(blocks), o, c.w, c.h, c.ax, c.ay))
        blocks.append(bytes(blk)); tab.append(row); sets.append(prev)
    names = list(sets[0])
    inc = ['; erzeugt von tools/make_sprites.py\n; Farben der Laeufe: zwei Standardfarben im Wechsel\nglobal _sprPal\n_sprPal:\n']
    inc += [' dw 0x%02x%02x ; %s\n'%(c[2] or 0, c[1] or 0, c[0]) for c in COLORS]
    inc += ['; [Groesse][Bild]: Lage im Block; Block, Breite, Hoehe, Bezugspunkt x, y; 0\nglobal _sprTab\n_sprTab:\n']
    for r in tab: inc += [' dw %d\n db %d,%d,%d,%d,%d,0\n'%(o, b, w, h, ax, ay) for b, o, w, h, ax, ay in r]
    (root/'app/bilder.inc').write_text(''.join(inc))
    h = ['/* erzeugt von tools/make_sprites.py - Nummern der Bilder */\n']
    h += ['#define SP_%-10s %d\n'%(n, i) for i, n in enumerate(names)]+['#define SP_NUM        %d\n'%len(names)]
    h += ['#define NUM_SIZES     %d\n'%len(SCALES), '#define SIZE_LIST     %s\n'%', '.join(map(str, SCALES))]
    (root/'app/bilder.h').write_text(''.join(h))
    out = struct.pack('<H', len(blocks))+struct.pack('<%dH'%len(blocks), *map(len, blocks))+b''.join(blocks)
    (root/'app/bilder.bin').write_bytes(out)
    print('%d Bilder in %d Groessen, %d Bloecke, %d Bytes'%(len(names), len(SCALES), len(blocks), len(out)), list(map(len, blocks)))
    sheet(sets, (3, 1, 0), root/'docs/figuren.png')
if __name__ == '__main__': main()
