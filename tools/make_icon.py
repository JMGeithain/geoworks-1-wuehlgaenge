#!/usr/bin/env python3
"""Programmsymbol von Wuehlgaenge: der Maulwurf guckt aus einer Kreuzung.
Zeichnet icon/icon_wuehl.pcx (64 x 40) und icon_wuehl48.pcx (48 x 30), 8-Bit-PCX;
Index 0 = durchsichtig, 1..16 = GEOS-Farbe + 1. Benutzt die Zeichenfunktionen
aus make_sprites.py.
Copyright 2026 Johannes Möller, Syhra - Apache License 2.0"""
from pathlib import Path
import struct
import make_sprites as m
from make_sprites import BLACK, BROWN, YELLOW, WHITE, LRED, LGREY, DGREY, LGREEN

def kopf(g, x, y, s):
    """Maulwurfskopf mit Grubenlampe, s = halbe Breite"""
    g.blob([(x,y-s),(x+s*.8,y-s*.6),(x+s,y+s*.3),(x+s*.7,y+s),(x-s*.7,y+s),(x-s,y+s*.3),(x-s*.8,y-s*.6)], DGREY, BLACK, 1.1)
    g.blob([(x-s*.9,y-s*.35),(x-s*.7,y-s*1.05),(x,y-s*1.35),(x+s*.7,y-s*1.05),(x+s*.9,y-s*.35),(x,y-s*.55)], YELLOW, BLACK, 1.1)
    g.ell(x, y-s*.92, s*.24, s*.24, WHITE, BLACK, .9)
    for k in (-1, 1): g.ell(x+k*s*.4, y-s*.02, s*.25, s*.3, WHITE, BLACK, .8); g.ell(x+k*s*.36, y+s*.04, s*.12, s*.16, BLACK, None)
    g.ell(x, y+s*.45, s*.34, s*.25, LRED, BLACK, .9)

def icon(h):
    g = m.C(64, 40, 0, 0, h/5)
    g.poly([(4,2),(60,2),(60,38),(4,38)], BROWN, BLACK, 1.2)
    for p in ([(4.6,12),(59.4,12),(59.4,28),(4.6,28)], [(23,2.6),(41,2.6),(41,37.4),(23,37.4)]): g.poly(p, YELLOW, None)
    for a, b, c in (((4,12),(23,12),(23,2)), ((60,12),(41,12),(41,2)), ((4,28),(23,28),(23,38)), ((60,28),(41,28),(41,38))): g.poly([a, b, c], None, BLACK, 1.3, False)
    for x, y in ((11,7),(52,33),(53,7),(12,33)): g.ell(x, y, 2.4, 1.8, LGREY, BLACK, .8)
    kopf(g, 32, 22, 12)
    for k in (-1, 1): g.ell(32+k*13, 31, 4.4, 3.4, LRED, BLACK, 1)
    g.poly([(50,17),(54,15.6),(56,18),(51,25)], LRED, BLACK, .9); g.ell(55, 14, 2, 1.4, LGREEN, BLACK, .7)
    return [[0 if v == m.CLEAR else m.COLORS[v][1]+1 for v in r] for r in g.codes()]

def rle(row):
    out, i = bytearray(), 0
    while i < len(row):
        n = 1
        while i+n < len(row) and row[i+n] == row[i] and n < 63: n += 1
        out += bytes((0xC0|n, row[i])) if n > 1 or row[i] >= 0xC0 else bytes((row[i],)); i += n
    return out

r = Path(__file__).resolve().parent.parent
pal = bytearray(768)
for i,rgb in enumerate(m.EGA): pal[3*i+3:3*i+6] = bytes(rgb)
for W, H, name in ((64,40,'icon_wuehl'),(48,30,'icon_wuehl48')):
    img = icon(H); assert (len(img[0]), len(img)) == (W, H)
    hdr = struct.pack('<BBBBHHHHHH',10,5,1,8,0,0,W-1,H-1,72,72)+b'\0'*48+bytes((0,1))+struct.pack('<HH',W,1)+b'\0'*58
    (r/'icon'/(name+'.pcx')).write_bytes(hdr+b''.join(rle(x) for x in img)+b'\x0c'+pal)
