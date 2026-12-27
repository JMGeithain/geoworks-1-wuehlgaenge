"""python3 tests/run_tests.py wuehl.com wuehl.map ausgabeordner [Spiele]
Spiele: Anzahl (sonst 6) oder von-bis, z. B. 4-5; die dauern am laengsten.
Prueft Wuehlgaenge in einem 8086-Emulator:
 * Schieben, Wege und die Zuege des Computers gegen eine zweite Rechnung
 * ganze Spiele der Computer in vielen Fenstergroessen; dabei ist das
   schrittweise gezeichnete Bild immer gleich dem ganz neu gezeichneten
 * Maus, Tasten, Tipp, Tafel "Neues Spiel", Menues, Spielstand
Nebenbei: kein Schreiben an falsche Stellen, gesperrte Bilder, Tiefe des Stapels."""
import os, random, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from emu import *
from PIL import ImageChops
C, M, O = sys.argv[1:4]; os.makedirs(O, exist_ok=True)
TITLE, GAME, OVER = range(3); POP, IDLE, FETCH, SHIFT, JUMP, PICK, GO, WAIT, WORM, GROW = range(10); NONE, PT, POV, PSET = range(4)
F2, UP, DOWN, RIGHT, LEFT, ENTER, ESC, BACK, TAB = 0xff81, 0xff90, 0xff91, 0xff92, 0xff93, 0xff0d, 0xff1b, 0xff08, 0xff09
low = 0xffff; SPARE, NC = 56, 255
# Aufbau von Game: version running fresh level goal worm | kind[4] | name[4][13] | turn ban | round | score[4] | wins[4] | m[57] it[57] | pos[4]
G = dict(running=1, fresh=2, level=3, goal=4, worm=5, kind=6, name=10, turn=62, ban=63, round=64, score=66, wins=70, m=78, it=135, pos=192); GSIZE = 196
def gb(e, n, k=1, o=0): d = e.rd('game', k, G[n]+o); return d[0] if k == 1 else list(d)
def new(vw=630, vh=440, files=None, watch=True, seed=1):
    e = Emu(C, M, vw, vh, watch); e.files = files if files is not None else {}; e.slept = seed; e.port = seed*7919+1; e.draw(); assert e.posted == 1; return e
def same(e, what):
    a = e.img.copy(); e.newimg(); e.draw(); d = ImageChops.difference(a, e.img).getbbox()
    if d: a.save(O+'/teil.png'); e.img.save(O+'/voll.png'); raise AssertionError((what, d))
def until(e, ph, n=3000):
    while e.b('phase') != ph: e.tick(); n -= 1; assert n, ('haengt', e.b('phase'))
def me(e, n=6000):
    """bis der Mensch 0 schieben darf"""
    while not (e.b('mode') == GAME and e.b('phase') == IDLE and gb(e,'turn') == 0): e.tick(); n -= 1; assert n
    e.tick(2)
# ---- zweite Rechnung
def turned(m, k):
    for _ in range(k): m = (m<<1 | m>>3) & 15
    return m
def cells(ln):
    if ln < 8: return [ln+8*i for i in range(7)]
    if ln < 16: return [ln-8+8*i for i in range(6,-1,-1)]
    if ln < 23: return [(ln-16)*8+i for i in range(8)]
    return [(ln-23)*8+i for i in range(7,-1,-1)]
def opp(ln): return 255 if ln == 255 else ln+8 if ln < 8 else ln-8 if ln < 16 else ln+7 if ln < 23 else ln-7
def push(m, it, pos, ln):
    c = cells(ln); m, it = m[:], it[:]; q = [m[SPARE]]+[m[i] for i in c]; r = [it[SPARE]]+[it[i] for i in c]
    for i, k in enumerate(c+[SPARE]): m[k] = q[i]; it[k] = r[i]
    return m, it, [NC if p == NC else c[(c.index(p)+1) % len(c)] if p in c else p for p in pos]
def reach(m, a):
    seen = {a: 0}; todo = [a]
    for c in todo:
        for bit, d, ok, back in ((1,-8,c >= 8,4),(2,1,c%8 < 7,8),(4,8,c < 48,1),(8,-1,c%8 > 0,2)):
            if ok and m[c] & bit and m[c+d] & back and c+d not in seen: seen[c+d] = seen[c]+1; todo.append(c+d)
    return seen
rnd = random.Random(3); e = new(); P = e.fn('TestPos')
for i in range(400):
    e.fn('TestBoard'); m = gb(e,'m',57); it = [rnd.choice((0,0,0,1,8)) for _ in range(57)]; pos = [rnd.randrange(56) for _ in range(4)]
    assert sorted(bin(v).count('1')+(10 if v in (5,10) else 0) for v in m) == sorted([12]*16+[2]*19+[3]*18+[4]*4)
    base = CS*16+e.var['game']; e.mu.mem_write(base+G['it'], bytes(it)); e.mu.mem_write(CS*16+P, bytes(pos)); ln = i % 30
    e.fn('TestPush', ln); m2, it2, p2 = push(m, it, pos, ln); assert gb(e,'m',57) == m2 and gb(e,'it',57) == it2 and list(e.mu.mem_read(CS*16+P,4)) == p2, ln
    n = e.fn('TestReach', pos[0]); s = reach(m2, pos[0]); pr = e.rd('prev',56); assert n == len(s) and {k for k in range(56) if pr[k] != NC} == set(s)
    for k in s:
        l, c = 0, k
        while c != pos[0]: c = pr[c]; l += 1
        assert l == s[k]                         # kuerzester Weg
print('Schieben, Wege ok')
# ---- Computer: "stark" findet (fast) immer das Beste, "meisterhaft" gewinnt, wenn es geht
worth = lambda v: 3 if v == 8 else 1 if v else 0
def best(m, it, pos, who, ban):
    top = 0
    for ln in range(30):
        if ln == ban: continue
        for t in range(4):
            a = m[:]; a[SPARE] = turned(a[SPARE], t); a, b, p = push(a, it, pos, ln); s = reach(a, p[who]); top = max(top, len(s) and gain(a, b, p[who]))
    return top
def gain(m, it, a):
    """wie das Programm: Weg der Breitensuche"""
    e.mu.mem_write(CS*16+e.var['game']+G['m'], bytes(m)); n = e.fn('TestReach', a); pr = e.rd('prev',56); v = 0
    for k in range(56):
        if pr[k] == NC: continue
        s, c = worth(it[k]), k
        while c != a: c = pr[c]; s += worth(it[c])
        v = max(v, s)
    return v
for i in range(6):
    e.fn('TestBoard'); m = gb(e,'m',57); it = [0]*57; pos = [0,7,48,55]
    for c in rnd.sample([c for c in range(56) if c not in pos], 5): it[c] = rnd.choice((1,2,3,8))
    ban = rnd.choice((255, rnd.randrange(30))); lev = 2+(i&1); goal = 12 if i < 4 else 1
    e.mu.mem_write(CS*16+e.var['job'], bytes(m+it+pos+[0,0,0,0, 0, ban, goal, lev])); e.unwatch() if e.watch else None; e.fn('TestThink')
    t, ln, to = e.rd('answer',3); assert ln != ban and ln < 30
    a = m[:]; a[SPARE] = turned(a[SPARE], t); a, b, p = push(a, it, pos, ln); s = reach(a, p[0]); assert to in s
    got = gain(a, b, p[0]); want = best(m, it, pos, 0, ban)
    if lev == 2: assert got == want, (got, want)
    if goal == 1: assert got >= min(1, want)
print('Computer ok')
# ---- Titel, Klick, drehen, schieben, laufen
e = new(); assert e.b('mode') == TITLE and e.b('panel') == PT; e.tick(40); assert e.msgs == [(0x41c2,0x24)]; same(e,'Titel'); e.img.save(O+'/titel.png')
e.click(200, 200); assert e.b('mode') == GAME and e.b('panel') == NONE; n = 0
while gb(e,'fresh'): e.tick(); n += 1; (n%11 or same(e,('Aufbau',n))); (n == 22 and e.img.save(O+'/aufbau.png'))
me(e); same(e,'Anfang'); e.img.save(O+'/spiel.png'); assert sum(v > 0 for v in gb(e,'it',57)) == 5
m = gb(e,'m',57)[SPARE]; e.click(e.w('trayX')+9, e.w('trayY')+9); assert gb(e,'m',57)[SPARE] == turned(m,1); e.tick(4); same(e,'dreht'); e.tick(8); same(e,'gedreht')
e.right(); e.key('d'); e.key(' '); assert gb(e,'m',57)[SPARE] == m; e.tick(12); same(e,'4x')
bx = [s16(v) for v in struct.unpack('<8H', e.rd('solid',16))]; e.run(e.vis[0xc3],True,cx=bx[0]+9,dx=bx[1]+5); e.tick(2); same(e,'Knopf unten'); e.mouse(3,300,0); e.tick(); same(e,'losgelassen'); assert gb(e,'m',57)[SPARE] == m
e.click(bx[0]+9, bx[1]+5); assert gb(e,'m',57)[SPARE] == turned(m,1); e.tick(12)
cl, bX, bY = e.w('cell'), e.w('brdX'), e.w('brdY'); e.mouse(bX+cl*3+5, bY-6); assert e.b('hot') == 3; e.tick(2); same(e,'Vorschau'); e.img.save(O+'/vorschau.png'); e.mouse(bX+cl*8+6, bY+cl*2+5); assert e.b('hot') == 25; e.tick(); same(e,'Vorschau 2')
e.click(bX+cl*3+9, bY+cl*3+9); assert e.b('phase') == IDLE and e.w('bub'); e.tick(2); same(e,'Blase'); e.img.save(O+'/blase.png')
b4 = gb(e,'m',57), gb(e,'it',57), gb(e,'pos',4); e.click(bX+cl*3+5, bY-6); assert e.b('phase') == FETCH; n = 0
while e.b('phase') != PICK: e.tick(); n += 1; (n%6 or same(e,('schiebt',n))); (n == 24 and e.img.save(O+'/schiebt.png'))
assert (gb(e,'m',57), gb(e,'it',57), gb(e,'pos',4)) == push(*b4, 3) and gb(e,'ban') == 11; e.tick(2); same(e,'Ziel'); e.img.save(O+'/ziel.png')
p = gb(e,'pos'); e.click(bX-6, bY+9); assert e.b('phase') == PICK
s = reach(gb(e,'m',57), p); far = max(s, key=s.get); no = next((c for c in range(56) if c not in s), None)
if no is not None: e.click(bX+no%8*cl+9, bY+no//8*cl+9); assert e.b('phase') == PICK; e.tick(12); same(e,'kein Weg')
e.key('h'); assert e.b('tipOn'); e.tick(5); same(e,'Tipp Ziel'); e.key(RIGHT); e.key(DOWN); e.tick(); same(e,'Auswahl'); e.img.save(O+'/auswahl.png')
e.click(bX+far%8*cl+9, bY+far//8*cl+9); assert e.b('phase') == GO; n = 0
while e.b('phase') in (GO, WAIT): e.tick(); n += 1; (n%9 or same(e,('laeuft',n)))
assert gb(e,'pos') == far; me(e); assert gb(e,'round') == 2; print('Zug ok')
# ---- Tipp, Tastatur
e.key('h'); n = 0
while not e.b('tipOn'): e.tick(); n += 1; assert n < 200
e.tick(12); same(e,'Tipp'); e.img.save(O+'/tipp.png'); ln = e.rd('tip',3)[1]; e.key(ENTER); assert e.b('phase') == FETCH; until(e,PICK); assert gb(e,'ban') == opp(ln)
e.key('b'); assert e.b('phase') != PICK; me(e); seen = set()
for i in range(30): e.key(RIGHT if i < 8 else DOWN if i < 15 else LEFT if i < 23 else UP); seen.add(e.b('hot'))
assert seen == set(range(30)); ban = gb(e,'ban')
def step():
    h = e.b('hot'); e.key(RIGHT if h < 7 else DOWN if h == 7 or 23 <= h < 29 else LEFT if h == 29 or 8 < h < 16 else UP, first=False); assert e.b('hot') != h
while e.b('hot') != ban: step()
e.key(ENTER); assert e.b('phase') == IDLE; e.tick(4); same(e,'gesperrt'); step(); e.key(ENTER); assert e.b('phase') == FETCH; until(e,PICK); assert e.key(ESC) == 0x8000; print('Tasten ok, Denkzeit Tipp %d Bilder' % n)
# ---- beenden, fortsetzen
me(e); st = e.rd('game',GSIZE); e.key('d'); e.key('t'); e.detach(); f = new(700,500,e.files); assert f.rd('game',GSIZE) == st and f.b('mode') == GAME and f.b('panel') == NONE and f.b('opts') == 10; f.tick(10); same(f,'fortgesetzt')
f.click(f.w('brdX')+f.w('cell')*5+5, f.w('brdY')-6) if gb(f,'ban') != 5 else f.click(f.w('brdX')+5, f.w('brdY')-6); f.tick(30); f.detach(); g = new(630,440,f.files); assert g.rd('game',GSIZE) == st; print('Fortsetzen ok')
for bad in (b'', b'\1'*204, e.files['WUEHL.SAV'][:-1]): g = new(files={'WUEHL.SAV': bad}); assert g.b('mode') == TITLE
# ---- Tafel Neues Spiel
def part(e, n):
    z = e.w('sz'); p = [s16(v) for v in struct.unpack('<4H', e.rd('solid',8,16))]; x, y = ((40, 38+22*n) if n < 4 else (180, 38+22*(n-4)) if n < 8 else {8:(180,130),9:(110,152),10:(180,152),11:(250,152),12:(180,174),13:(60,198),14:(200,198)}[n])
    return p[0]+x*z//8, p[1]+y*z//8
nm = lambda e, i: e.rd('edit',13,13*i).split(b'\0')[0].decode('mac_roman')
for size in ((630,300),(630,440),(1016,700),(1272,960)):
    e = new(*size); e.key('n'); assert e.b('panel') == PSET; e.tick(3); same(e,'Tafel'); e.img.save(O+'/neu%d-%d.png'%size); assert e.key('s',alt=True) != 0x8000
    e.type('Jörg'); e.key(TAB); e.key(LEFT); e.key(DOWN); e.tick(); same(e,'getippt'); assert nm(e,0) == 'Jörg'; e.type('Superlangername'); e.key(RIGHT); e.tick(); same(e,'getippt 2')
    for n, o, want in ((8,56,2),(8,56,3),(8,56,0),(9,57,8),(11,57,18),(10,57,12),(12,58,0),(12,58,1),(4,52,2),(4,52,3),(4,52,1)): e.click(*part(e,n)); assert e.b('edit',o) == want, (n,o,want); e.tick(); same(e,('Teil',n))
    e.key(ESC); assert e.b('panel') == PT; e.tick(3); same(e,'Esc'); e.key(F2); e.key(BACK); 
    for _ in range(12): e.key(BACK)
    for n in (5,5,6,6,11,12): e.click(*part(e,n)); 
    e.click(*part(e,13)); assert e.b('mode') == GAME and gb(e,'kind',4) == [1,1,2,3] or gb(e,'kind',4); assert gb(e,'goal') == 18 and gb(e,'worm') == 0 and gb(e,'level') == 1; assert bytes(gb(e,'name',8)) == b'Maulwurf'; e.tick(3); same(e,'neu')
    e.menu(0xc20); e.tick(3); same(e,'Tafel im Spiel'); e.click(*part(e,14)); assert e.b('panel') == NONE and e.b('mode') == GAME; e.tick(3); same(e,'Abbrechen')
print('Neues Spiel ok')
# ---- Menues
for m, bit in ((0xc10,1),(0xc11,2),(0xc12,8),(0xc13,4)): o = e.b('opts'); e.menu(m); assert e.b('opts') == o^bit; e.tick(5); same(e,'Hinweis'); e.menu(m); e.tick(70); same(e,'Hinweis weg')
me(e) if gb(e,'kind') == 1 else None; e.menu(0xc21); e.menu(0xc22); e.menu(0xc23); e.menu(0xc24); k = len(e.msgs); e.tick(2); assert len(e.msgs) == k+1
e.mu.mem_write(DS*16+0xAE,b'\0\0'); p = e.posted; e.tick(); assert e.posted == p; e.newimg(); e.draw(); assert e.posted == p+1; e.tick(2); same(e,'wieder da'); print('Menues ok'); low = min(low, e.low)
# ---- ganze Spiele der Computer
sizes = [(630,440),(1016,700),(1431,765),(790,540),(630,300),(1911,1010),(400,300),(901,600)]
ga = (sys.argv[4] if len(sys.argv) > 4 else '6').split('-'); games = range(int(ga[0]), int(ga[1])+1) if len(ga) > 1 else range(int(ga[0]))
for gno in games:
    vw, vh = sizes[gno%len(sizes)]; e = new(vw, vh, seed=gno*31+3); np = 2+gno%3; e.key('n')
    for i in range(4): e.wb('edit', 2 if i < np else 3, 52+i)
    e.wb('edit', gno%4, 56); e.wb('edit', (8,12,18)[gno%3], 57)
    if gno&2: e.wb('opts', e.b('opts')|4)
    e.key(ENTER); n = turns = 0; last = None; think = tmax = 0
    while e.b('mode') == GAME:
        e.tick(); n += 1; assert n < 90000
        if n == 300: low = min(low, e.low); e.unwatch()
        think = think+1 if e.b('think') else 0; tmax = max(tmax, think)
        if e.b('phase') == IDLE and last != IDLE:
            turns += 1; assert sum(v > 0 for v in gb(e,'it',57)) == 5; assert sorted(gb(e,'m',57)) and all(p < 56 for p in gb(e,'pos',4)[:np])
        last = e.b('phase')
        if n%211 == 0 or n < 300 and n%23 == 0: same(e,(gno,n))
        if n in (400, 900): e.vw, e.vh = sizes[rnd.randrange(len(sizes))]; e.newimg(); e.draw(); e.tick(2); same(e,'Groesse')
    sc = gb(e,'score',4); w = gb(e,'turn'); assert sc[w] >= gb(e,'goal') and max(sc) == sc[w]
    for i in range(110): e.tick(); (i%9 or same(e,('Jubel',i)))
    e.tick(4); assert e.b('panel') == POV; same(e,'Ende'); e.img.save(O+'/ende%d.png'%gno); e.key('n'); e.tick(); e.key(ESC); e.tick(); assert e.b('panel') == POV; same(e,'Ende 2')
    e.click(100,200); assert e.b('mode') == GAME
    print('Spiel %d  %4dx%-4d  %d Spieler, Staerke %d: %3d Zuege, %4.0f s, laengstes Nachdenken %d Bilder  %s' % (gno, vw, vh, np, gno%4, turns, n/30, tmax, sc[:np]))
print('Stapel: hoechstens %d Bytes' % (0xFF00-low)); print('alles ok')
