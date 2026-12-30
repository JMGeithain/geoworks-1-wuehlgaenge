/***********************************************************************
 *
 *  PROJEKT:   Wuehlgaenge 1.0.1 fuer GeoWorks 1.*
 *  DATEI:     wgbild.c  -  Wiese, Gaenge und alles, was darauf ist
 *
 *  Je Bild werden zuerst alle geaenderten Rechtecke gesammelt (Dirty);
 *  sich ueberschneidende werden dabei zusammengefasst. Danach wird jedes
 *  einmal im Speicher zusammengesetzt (Compose, wgmal.c): Gras, Blumen,
 *  Erdstuecke, Vorraete, Tiere, Karten der Spieler, Falter und Konfetti,
 *  und dann gezeigt.
 *
 *  Schrift, Knoepfe und die Tafel zeichnet GEOS direkt (wgtafel.c).
 *
 ***********************************************************************/


/***********************************************************************
 *              Holz und Gras
 ***********************************************************************/

/* Drei Muster von 128 x 64 Punkten, die sich nahtlos wiederholen, ein Byte
 * je Punkt; sie bilden Block 0 der Bilder (tools/make_sprites.py). */
#define TX_LIGHT    0           /* helles Holz: Schilder */
#define TX_FRAME    1           /* dunkles Holz: Kasten und Einfassung */
#define TX_GRASS    2
#define TEX_W       128
#define TEX_H       64
static word texSeg;             /* gesperrt, solange gemalt wird */

/* Rechteck mit Muster t fuellen, das um ox, oy verschoben ist */
static void
TexBox(word t, sword l, sword top, sword r, sword b, word ox, word oy)
{
    const byte __far *row;
    byte __far *d, __far *q;
    word  x, n, k;

    if (l < cvL) l = cvL;
    if (top < cvT) top = cvT;
    if (r > cvR) r = cvR;
    if (b > cvB) b = cvB;
    if (l >= r || top >= b) return;
    d = cvP + (word) (top - cvT) * cvS + (word) (l - cvL);
    for (; top < b; top++, d += cvS) {
        row = MK_FP(texSeg, t * (TEX_W * TEX_H) + (((word) top + oy) & (TEX_H - 1)) * TEX_W);
        x = ((word) l + ox) & (TEX_W - 1);
        q = d;
        for (n = r - l; n; n -= k) {
            k = TEX_W - x;
            if (k > n) k = n;
            CopyFwd(q, row + x, k);
            q += k;
            x = 0;
        }
    }
}

/***********************************************************************
 *              Das Feld
 ***********************************************************************/

/* Kanten: Licht, Schatten, Umriss, Tipp, Papier, Erde, Loch */
#define WD_LIGHT    0
#define WD_DARK     1
#define WD_GAP      2
#define WD_TIP      3
#define WD_PAPER    4
#define WD_SOIL     5
#define WD_HOLE     6
static const byte woodCol[7][2] = {
    { C_YELLOW, C_BROWN }, { C_BROWN, C_BLACK }, { C_BLACK, C_BLACK }, { C_LIGHT_RED, C_LIGHT_RED },
    { C_WHITE, C_WHITE },  { C_BROWN, C_BLACK }, { C_BLACK, C_BLACK }
};
#define Wood(c)     PairOf(woodCol[c])

/* Farbe jedes Spielers, wie sein Halstuch */
static const byte seatCol[NUM_SEATS] = { C_LIGHT_BLUE, C_LIGHT_RED, C_GREEN, C_VIOLET };

static Boolean
InCanvas(const Box *b)
{
    return OVERLAP(b->l, b->t, b->r, b->b, cvL, cvT, cvR, cvB);
}

/* Erdstueck c -> Rechteck auf dem Bild */
static void
CellBox(byte c, Box *b)
{
    b->l = brdX + (sword) (c % COLS) * cell;
    b->t = brdY + (sword) (c / COLS) * cell;
    b->r = b->l + cell;
    b->b = b->t + cell;
}

/* Rechteck um die Reihe ln samt dem Rand an beiden Enden; nur dort sind
 * Stuecke zu sehen, die geschoben werden */
static void
LineBox(byte ln, Box *b)
{
    static byte  start, num;
    static sbyte step;
    static Box   e;

    LineOf(ln, &start, &step, &num);
    CellBox(start, b);
    CellBox((byte) (start + step * (num - 1)), &e);
    if (e.l < b->l) b->l = e.l;
    if (e.t < b->t) b->t = e.t;
    if (e.r > b->r) b->r = e.r;
    if (e.b > b->b) b->b = e.b;
    if (ln < LN_RIGHT) {
        b->t -= Z(RIM);
        b->b += Z(RIM);
    } else {
        b->l -= Z(RIM);
        b->r += Z(RIM);
    }
}

/* Richtung der Reihe ln in Feldern */
static void
LineDir(byte ln, sword *dx, sword *dy)
{
    *dx = *dy = 0;
    if (ln < LN_UP) *dy = 1;
    else if (ln < LN_RIGHT) *dy = -1;
    else if (ln < LN_LEFT) *dx = 1;
    else *dx = -1;
}

/* Liegt Stueck c in der Reihe ln? */
static Boolean
InLine(byte c, byte ln)
{
    static byte  start, num;
    static sbyte step;

    LineOf(ln, &start, &step, &num);
    return (ln < LN_RIGHT) ? c % COLS == start % COLS : c / COLS == start / COLS;
}

/* Mitte des Pfeils zu Reihe ln */
static void
ArrowPos(byte ln, sword *x, sword *y)
{
    static byte  start, num;
    static sbyte step;
    static sword dx, dy;
    sword d = cell / 2 + Z(RIM / 2);
    static Box   b;

    LineOf(ln, &start, &step, &num);
    CellBox(start, &b);
    LineDir(ln, &dx, &dy);
    *x = (b.l + b.r) / 2 - dx * d;
    *y = (b.t + b.b) / 2 - dy * d;
}

/* Bild dieses Pfeils; look = 0 normal, 1 hervorgehoben, 2 gesperrt */
static word
ArrowSprite(byte ln, byte look)
{
    word d = (ln < LN_UP) ? 0 : (ln < LN_RIGHT) ? 1 : (ln < LN_LEFT) ? 2 : 3;
    return SP_ARROW00 + d * 3 + look;
}

/* Hoehe eines Vorrats ueber seinem Stueck: neue fallen herunter, alle
 * anderen wippen reihum */
static sword
ItemLift(byte c)
{
    static const byte bob[8] = { 0, 1, 2, 3, 3, 2, 1, 0 };
    word i;

    for (i = 0; i < sGrowN; i++) if (growC[i] == c) return growZ[i];
    return Z(bob[(sBob + c * 3) & 7]) / 2;
}

/* Ein Vorrat, dessen Stueck die Mitte x, y hat */
static void
PaintItem(byte kind, sword x, sword y, sword lift)
{
    ToneOval(x, y + Z(10), Z(8) - lift / 12, Z(3), TONE_DARK);
    DrawSprite(SP_ITEM0 + kind - 1, x, y - lift);
}

/* Stueck c so, wie es daliegt, mit dem, was darauf leuchtet (cellMark) */
static void
PaintCell(byte c)
{
    static Box   b;
    sword w;
    byte  m = cellMark[c];

    CellBox(c, &b);
    if (!InCanvas(&b)) return;
    if (cellPop[c] < POP_DONE) {                /* waechst gerade heran */
        FillBox(b.l, b.t, b.r, b.b, Wood(WD_HOLE));
        if (cellPop[c] > 0) {
            w = POP_DONE - cellPop[c];
            DrawTurned(sGame.bd.m[c], (b.l + b.r) / 2, (b.t + b.b) / 2,
                       (word) -(w * (0x4000 / POP_DONE)),
                       (word) cellPop[c] * (180 / POP_DONE));
        }
        return;
    }
    if (c == sWormC && sWormTurn) {             /* der Wurm dreht es */
        FillBox(b.l, b.t, b.r, b.b, Wood(WD_HOLE));
        CanvasClip(b.l, b.t, b.r, b.b);         /* nicht ueber sein Feld hinaus */
        DrawTurned(sGame.bd.m[c], (b.l + b.r) / 2, (b.t + b.b) / 2,
                   (word) -(sWormTurn * (0x4000 / WORM_TURN)), 0);
        CanvasUnclip();
    } else DrawTile(sGame.bd.m[c], b.l, b.t);
    if (m & MK_WAY) ToneBox(b.l, b.t, b.r, b.b, TONE_WAY);
    if (m & (MK_TIP | MK_CURSOR)) {
        w = Z(2);
        FillBox(b.l, b.t, b.r, b.t + w, Wood(m & MK_CURSOR ? WD_PAPER : WD_TIP));
        FillBox(b.l, b.b - w, b.r, b.b, Wood(m & MK_CURSOR ? WD_PAPER : WD_TIP));
        FillBox(b.l, b.t, b.l + w, b.b, Wood(m & MK_CURSOR ? WD_PAPER : WD_TIP));
        FillBox(b.r - w, b.t, b.r, b.b, Wood(m & MK_CURSOR ? WD_PAPER : WD_TIP));
    }
    if (m & MK_TIP) {                           /* Ziel: pulsierender Fleck */
        w = 9 + ((m >> MK_PULSE) & 3) * 2;
        ToneOval((b.l + b.r) / 2, (b.t + b.b) / 2, Z(w), Z(w) * 7 / 8, TONE_GLOW);
    }
}

/* Die Reihe sLine ist um sShift Punkte verschoben: alle ihre Stuecke malen,
 * vorn das neue, hinten das, was herausfaellt */
static void
PaintShift(void)
{
    static byte  start, num;
    static sbyte step;
    static sword dx, dy;
    byte  i, c;
    sword x, y;
    static Box   b, a;

    LineBox(sLine, &b);
    if (!CanvasClip(b.l, b.t, b.r, b.b)) return;
    LineOf(sLine, &start, &step, &num);
    LineDir(sLine, &dx, &dy);
    CellBox(start, &a);
    x = a.l + dx * (sShift - cell);
    y = a.t + dy * (sShift - cell);
    DrawTile(sGame.bd.m[SPARE], x, y);
    if (sGame.bd.it[SPARE]) PaintItem(sGame.bd.it[SPARE], x + cell / 2, y + cell / 2, 0);
    for (i = 0, c = start; i < num; i++, c = (byte) (c + step)) {
        x += dx * cell;
        y += dy * cell;
        DrawTile(sGame.bd.m[c], x, y);
        if (sGame.bd.it[c]) PaintItem(sGame.bd.it[c], x + cell / 2, y + cell / 2, 0);
    }
    CanvasUnclip();
}

/* Vorschau: das freie Stueck guckt schon bei Reihe ln auf den Rand */
static void
PaintPeek(byte ln)
{
    static byte  start, num;
    static sbyte step;
    static sword dx, dy;
    static Box   b, a;

    LineBox(ln, &b);
    if (!CanvasClip(b.l, b.t, b.r, b.b)) return;
    LineOf(ln, &start, &step, &num);
    LineDir(ln, &dx, &dy);
    CellBox(start, &a);
    b = a;                                      /* nur ausserhalb des Felds */
    b.l -= dx * cell;
    b.r -= dx * cell;
    b.t -= dy * cell;
    b.b -= dy * cell;
    DrawTile(sGame.bd.m[SPARE], b.l, b.t);
    CanvasUnclip();
}

/* Gras, Blumen, Einfassung, Pfeile und Erdstuecke */
static void
PaintGround(void)
{
    sword l = brdX, t = brdY, r = brdX + COLS * cell, b = brdY + ROWS * cell;
    static sword x, y;
    sword e = Z(3);
    word  i;
    static Box   a;

    TexBox(TX_GRASS, cvL, cvT, cvR, cvB, 0, 0);
    for (i = 0; i < sDecoN; i++) DrawSprite(SP_DECO0 + deco[i].kind, deco[i].x, deco[i].y);

    /* aufgeworfene Erde rund um das Feld */
    a.l = l - e;
    a.t = t - e;
    a.r = r + e;
    a.b = b + e;
    if (InCanvas(&a)) {
        FillBox(a.l, a.t, a.r, a.b, Wood(WD_SOIL));
        FillBox(l - 1, t - 1, r + 1, b + 1, Wood(WD_GAP));
    }
    for (i = 0; i < NUM_LINES; i++) {
        ArrowPos((byte) i, &x, &y);
        SpriteBox(SP_ARROW00, x, y, &a);
        if (InCanvas(&a)) DrawSprite(ArrowSprite((byte) i, arMark[i]), x, y);
    }
    for (i = 0; i < NUM_CELLS; i++) {
        if (sLine == NO_LINE || !InLine((byte) i, sLine)) PaintCell((byte) i);
    }
    if (sLine != NO_LINE) PaintShift();
    else if (sPeek != NO_LINE) PaintPeek(sPeek);
}

/***********************************************************************
 *              Rechtecke der beweglichen Dinge
 ***********************************************************************/

static void
FigBox(const Fig *f, Box *b)
{
    sword x = PIX(f->x), y = PIX(f->y);

    b->l = x - Z(18);
    b->r = x + Z(18) + 1;
    b->t = y - PIX(f->z) - Z(37);
    b->b = y + Z(9);
}

/* Der Vorrat auf Stueck c, auch wenn er gerade herunterfaellt */
static void
ItemBox(byte c, Box *b)
{
    sword lift = ItemLift(c), x, y;
    static Box   a;

    CellBox(c, &a);
    x = (a.l + a.r) / 2;
    y = (a.t + a.b) / 2;
    SpriteBox(SP_ITEM0, x, y - lift, b);
    b->t -= Z(2);
    if (b->b < y + Z(15)) b->b = y + Z(15);
}

/* Ganzes Tier auf seiner Karte und nur sein Gesicht */
static void
PortraitBox(const Animal *a, Box *b)
{
    SpriteBox(SP_BUST0, a->x, a->y - a->hop, b);
    b->b = a->y + 1;
}
static void
FaceBox(const Animal *a, Box *b)
{
    b->l = a->x - Z(24);
    b->r = a->x + Z(24);
    b->t = a->y - a->hop - Z(47);
    b->b = a->y - a->hop - Z(8);
}

static void
BubbleBox(Box *b)
{
    b->l = bubL;
    b->t = bubT;
    b->r = bubR + Z(12);        /* mit der Spitze */
    b->b = bubB;
}

/* Kasten mit dem freien Stueck */
static void
TrayBox(Box *b)
{
    b->l = trayX - Z(4);
    b->t = trayY - Z(4);
    b->r = trayX + cell + Z(4);
    b->b = trayY + cell + Z(4);
}

/***********************************************************************
 *              Alles in das Stueck malen
 ***********************************************************************/

static const byte bitCol[NUM_BITCOL] = {
    C_LIGHT_RED, C_YELLOW, C_LIGHT_CYAN, C_LIGHT_VIOLET, C_WHITE, C_LIGHT_BLUE,
    C_BROWN                     /* Erdkruemel */
};

/* Karte eines Spielers: Tier, Schild, Punkte. Die Schrift kommt spaeter
 * (PaintSigns). */
static void
PaintCard(word who)
{
    const Animal *a = &animals[who];
    const Box    *s = &signs[who];
    sword x = a->x, y = a->y - a->hop;
    static Box   b;

    if (sGame.kind[who] == PL_NONE) return;
    PortraitBox(a, &b);
    if (InCanvas(&b) && CanvasClip(b.l, b.t, b.r, a->y + 1)) {
        DrawSprite(SP_BUST0 + who * 2 + (a->up ? 1 : 0), x, y);
        DrawSprite(SP_EYE_L + a->eye, x, y - Z(35));
        DrawSprite(SP_MOUTH_N + a->mouth, x, y - Z(21));
        CanvasUnclip();
    }
    if (InCanvas(s)) {
        FillBox(s->l, s->t, s->r, s->b, Wood(WD_GAP));
        TexBox(TX_LIGHT, s->l + 1, s->t + 1, s->r - 1, s->b - 1, 0, 0);
        FillBox(s->l + 1, s->t + 1, s->r - 1, s->t + 2, Wood(WD_PAPER));
        FillBox(s->l + 1, s->b - 2, s->r - 1, s->b - 1, Wood(WD_LIGHT));
        FillBox(s->l + 2, s->t + 2, s->l + 2 + Z(4), s->b - 2, seatCol[who] * 0x101);
        if (who == sGame.turn && sMode == M_GAME) {
            ToneBox(s->l + 2 + Z(4), s->t + 2, s->r - 2, s->b - 2, TONE_GLOW);
        }
    }
    /* Vorratskiste: ein dunkles Feld fuer den Punktestand */
    b.l = s->l;
    b.t = s->b + Z(1);
    b.r = s->r;
    b.b = b.t + Z(20);
    if (InCanvas(&b)) {
        FillBox(b.l, b.t, b.r, b.b, Wood(WD_GAP));
        TexBox(TX_FRAME, b.l + 1, b.t + 1, b.r - 1, b.b - 1, 20, 12);
    }
}

/* Sprechblase mit runden Ecken und einer Spitze nach rechts */
static void
PaintBubble(void)
{
    static const byte cut[5] = { 5, 3, 2, 1, 1 };
    sword i, x, y, k;

    for (y = bubT; y < bubB; y++) {
        i = (y - bubT < bubB - 1 - y) ? y - bubT : bubB - 1 - y;
        i = i * 8 / sz;
        x = (i < 5) ? Z(cut[i]) : 0;
        FillBox(bubL + x, y, bubR - x, y + 1, Wood(WD_GAP));
        if (y > bubT && y < bubB - 1) {
            FillBox(bubL + x + 1, y, bubR - x - 1, y + 1, Wood(WD_PAPER));
        }
    }
    for (i = 0; i < Z(12); i++) {               /* Spitze */
        k = (Z(12) - i) / 2;
        y = (bubT + bubB) / 2 + i / 4;
        FillBox(bubR - 1 + i, y - k, bubR + i, y + k + 1, Wood(WD_GAP));
        FillBox(bubR - 1 + i, y - k + 1, bubR + i, y + k, Wood(WD_PAPER));
    }
}

/* Ring unter dem Tier, das am Zug ist */
static void
PaintFig(word who)
{
    const Fig *f = &figs[who];
    sword x = PIX(f->x), y = PIX(f->y);

    if (who == sGame.turn && sMode == M_GAME) {
        ToneOval(x, y, Z(14 + sPulse), Z(7), TONE_GLOW);
    }
    ToneOval(x, y, Z(10) - PIX(f->z) / 8, Z(4), TONE_DARK);
    spMirror = f->left;                         /* gemalt sind sie nach rechts */
    DrawSprite(SP_FIG00 + who * 3 + f->step, x, y - PIX(f->z));
    spMirror = FALSE;
}

static void
PaintThings(void)
{
    byte  order[NUM_SEATS];
    word  i, k, n = 0;
    const Bit  *c;
    const Star *s;
    const Loot *o;
    static Box   b;
    sword h;

    for (i = 0; i < NUM_CELLS; i++) {           /* Vorraete */
        if (!sGame.bd.it[i] || cellPop[i] < POP_DONE) continue;
        if (sLine != NO_LINE && InLine((byte) i, sLine)) continue;
        ItemBox((byte) i, &b);
        if (!InCanvas(&b)) continue;
        CellBox((byte) i, &b);
        PaintItem(sGame.bd.it[i], (b.l + b.r) / 2, (b.t + b.b) / 2, ItemLift((byte) i));
    }
    for (i = 0; i < NUM_SEATS; i++) {           /* Tiere, hintere zuerst */
        if (!figs[i].vis) continue;
        FigBox(&figs[i], &b);
        if (!InCanvas(&b)) continue;
        for (k = n++; k && figs[order[k - 1]].y > figs[i].y; k--) order[k] = order[k - 1];
        order[k] = (byte) i;
    }
    for (i = 0; i < n; i++) PaintFig(order[i]);
    if (sWormC != NO_CELL && sWormUp) {
        CellBox(sWormC, &b);
        DrawSprite(SP_WORM0 + sWormUp - 1, (b.l + b.r) / 2, (b.t + b.b) / 2 + Z(8));
    }

    TrayBox(&b);                                /* Kasten rechts oben */
    if (InCanvas(&b)) {
        FillBox(b.l, b.t, b.r, b.b, Wood(WD_GAP));
        TexBox(TX_FRAME, b.l + 1, b.t + 1, b.r - 1, b.b - 1, 0, 0);
        FillBox(trayX - 1, trayY - 1, trayX + cell + 1, trayY + cell + 1, Wood(WD_HOLE));
        if (sTrayIn) {
            if (sSpin) DrawTurned(sGame.bd.m[SPARE], trayX + cell / 2, trayY + cell / 2,
                                  (word) -(sSpin * (0x4000 / SPIN_STEPS)), 0);
            else DrawTile(sGame.bd.m[SPARE], trayX, trayY);
            if (sGame.bd.it[SPARE]) PaintItem(sGame.bd.it[SPARE], trayX + cell / 2,
                                              trayY + cell / 2, 0);
        }
    }
    for (i = 0; i < NUM_SEATS; i++) PaintCard(i);
    if (tile.on) {                              /* das Stueck in der Luft */
        h = PIX(tile.y - tile.z);
        ToneBox(PIX(tile.x) + Z(5), PIX(tile.y) + Z(6), PIX(tile.x) + cell + Z(5),
                PIX(tile.y) + cell + Z(6), TONE_DARK);
        DrawTile(sGame.bd.m[SPARE], PIX(tile.x), h);
        if (sGame.bd.it[SPARE]) {
            PaintItem(sGame.bd.it[SPARE], PIX(tile.x) + cell / 2, h + cell / 2, 0);
        }
    }
    if (sBubText) PaintBubble();
    for (o = loot; o < loot + NUM_LOOT; o++) {
        if (o->on) DrawSprite(SP_ITEM0 + o->kind - 1, PIX(o->x), PIX(o->y));
    }
    for (s = stars; s < stars + NUM_STARS; s++) {
        if (s->on) DrawSprite(SP_STAR0 + s->size, PIX(s->x), PIX(s->y));
    }
    if (fly.on) DrawSprite(SP_FLY0 + fly.dir, PIX(fly.x), PIX(fly.y));
    for (c = bits; c < bits + NUM_BITS; c++) {
        if (!c->on) continue;
        h = Z(4) + (Z(4) * (Sin(c->turn) >> 7)) / 128;  /* dreht sich */
        if (h < 1) h = 1;
        b.l = PIX(c->x);
        b.t = PIX(c->y) + (Z(8) - h) / 2;
        FillBox(b.l, b.t, b.l + Z(c->col == COL_CRUMB ? 4 : 7), b.t + h, bitCol[c->col] * 0x101);
    }
}

/***********************************************************************
 *              Rechtecke zusammensetzen und zeigen
 ***********************************************************************/

/* Teil des Spielfelds neu zeichnen, in Stuecken von hoechstens CANVAS_MAX
 * Punkten. Links und rechts nur ganze Bytes des Bildschirms, sonst bleiben
 * am Rand Punkte stehen; W ist durch 8 teilbar. */
static void
Compose(sword l, sword t, sword r, sword b)
{
    sword y;
    word  h;                    /* so viele Zeilen passen in den Block */

    l &= ~7;
    r = (r + 7) & ~7;
    if (l < 0) l = 0;
    if (t < hudH) t = hudH;
    if (r > W) r = W;
    if (b > H) b = H;
    if (l >= r || t >= b) return;
    texSeg = KLock(IMG_RES);
    h = CANVAS_MAX / (word) (r - l);
    for (; t < b; t = y) {
        /* Vergleichen, was noch fehlt, und nicht t + h: bei einem sehr
         * schmalen Stueck passt h nicht in ein sword */
        y = ((word) (b - t) > h) ? t + (sword) h : b;
        CanvasOpen(l, t, r, y);
        PaintGround();
        PaintThings();
        CanvasShow();
    }
    KUnlock(IMG_RES);
}

/* Dasselbe, aber die Knoepfe und die Tafel aussparen: was darueber,
 * darunter, links und rechts von ihnen liegt. n = ab diesem Rechteck
 * pruefen; ruft sich fuer die Teile selbst auf. */
static void
ComposeAround(sword l, sword t, sword r, sword b, word n)
{
    const Box *x;

    if (l >= r || t >= b) return;
    for (; n < NUM_SOLID; n++) {
        x = &solid[n];
        if (n == SOLID_PANEL && !sPanel) continue;
        if (!OVERLAP(l, t, r, b, x->l, x->t, x->r, x->b)) continue;
        ComposeAround(l, t, r, x->t, n + 1);
        ComposeAround(l, x->b, r, b, n + 1);
        if (t < x->t) t = x->t;
        if (b > x->b) b = x->b;
        ComposeAround(l, t, x->l, b, n + 1);
        ComposeAround(x->r, t, r, b, n + 1);
        return;
    }
    Compose(l, t, r, b);
}

/* Die geaenderten Rechtecke dieses Bildes */
#define MAX_DIRTY   48
static Box  dirty[MAX_DIRTY];
static word sDirtyN;

#define AREA(l, t, r, b)    ((dword) (word) ((r) - (l)) * (word) ((b) - (t)))

/***********************************************************************
 *              Dirty
 ***********************************************************************
 * ZWECK:       Ein Rechteck zum Neuzeichnen vormerken. Es wird mit einem
 *              schon vorgemerkten vereinigt, wenn beide zusammen kaum mehr
 *              Punkte haben als einzeln und noch in ein Stueck passen. So
 *              erscheint ein Tier immer auf einmal und nicht in Teilen.
 ***********************************************************************/
static void
Dirty(const Box *n)
{
    static Box a, u;
    Box  *d;
    word  i;
    dword size;

    a = *n;
    if (a.l < 0) a.l = 0;
    if (a.t < hudH) a.t = hudH;
    if (a.r > W) a.r = W;
    if (a.b > H) a.b = H;
    if (a.l >= a.r || a.t >= a.b) return;
    for (i = 0; i < sDirtyN; ) {
        d = &dirty[i];
        u.l = (a.l < d->l) ? a.l : d->l;
        u.t = (a.t < d->t) ? a.t : d->t;
        u.r = (a.r > d->r) ? a.r : d->r;
        u.b = (a.b > d->b) ? a.b : d->b;
        size = AREA(u.l, u.t, u.r, u.b);
        if (sDirtyN < MAX_DIRTY && (size > CANVAS_MAX || size >
            AREA(a.l, a.t, a.r, a.b) + AREA(d->l, d->t, d->r, d->b) + 500)) {
            i++;
            continue;
        }
        a = u;
        *d = dirty[--sDirtyN];          /* herausnehmen und von vorn */
        i = 0;                          /* mit dem groesseren suchen */
    }
    dirty[sDirtyN++] = a;
}

/***********************************************************************
 *              Track
 ***********************************************************************
 * ZWECK:       Ein bewegliches Ding hat sich geaendert: alte und neue
 *              Stelle vormerken.
 * PARAMETER:   s   wo es auf dem Bildschirm steht
 *              on  ist es jetzt zu sehen? Dann in b.
 ***********************************************************************/
static void
Track(Shown *s, Boolean on, const Box *b)
{
    if (s->on) Dirty(&s->box);
    s->on = on;
    if (on) {
        s->box = *b;
        Dirty(b);
    }
}

/* Dieser Teil des Rands zeigt die Vorschau (PaintPeek) */
static void
PeekBox(byte ln, Box *b)
{
    static byte  start, num;
    static sbyte step;
    static sword dx, dy;

    LineOf(ln, &start, &step, &num);
    LineDir(ln, &dx, &dy);
    CellBox(start, b);
    if (dx > 0) b->r = b->l, b->l -= Z(RIM);
    if (dx < 0) b->l = b->r, b->r += Z(RIM);
    if (dy > 0) b->b = b->t, b->t -= Z(RIM);
    if (dy < 0) b->t = b->b, b->b += Z(RIM);
}

/* Alles durchgehen, was sich bewegt */
static void
CheckThings(void)
{
    Fig    *f;
    Animal *a;
    Bit    *c;
    Star   *s;
    Loot   *o;
    static Box     b;
    word    i;
    byte    m;
    static sword x, y;

    for (i = 0; i < NUM_CELLS; i++) {           /* Erdstuecke */
        m = cellMark[i] & ~(3 << MK_PULSE);
        if (m & MK_TIP) m |= sPulse << MK_PULSE;
        cellMark[i] = m;
        if (m != cellShown[i] || cellNew[i]) {
            cellShown[i] = m;
            cellNew[i] = FALSE;
            CellBox((byte) i, &b);
            Dirty(&b);
        }
        /* Vorrat: gewippt, gefallen oder verschwunden */
        x = (sGame.bd.it[i] && cellPop[i] >= POP_DONE &&
             (sLine == NO_LINE || !InLine((byte) i, sLine))) ? ItemLift((byte) i) : -1;
        if (x != itemLift[i]) {
            itemLift[i] = x;
            if (x >= 0) ItemBox((byte) i, &b);
            Track(&itemShown[i], x >= 0, &b);
        }
    }
    for (i = 0; i < NUM_LINES; i++) {           /* Pfeile */
        if (arMark[i] == arShown[i]) continue;
        arShown[i] = arMark[i];
        ArrowPos((byte) i, &x, &y);
        SpriteBox(SP_ARROW00, x, y, &b);
        Dirty(&b);
    }
    if (sPeek != sPeekShown || (sPeekNew && sPeek != NO_LINE)) {
        if (sPeekShown != NO_LINE) PeekBox(sPeekShown, &b);
        if (sPeekShown != NO_LINE) Dirty(&b);
        if (sPeek != NO_LINE) PeekBox(sPeek, &b);
        if (sPeek != NO_LINE) Dirty(&b);
        sPeekShown = sPeek;
    }
    sPeekNew = FALSE;
    if (sLineNew) {                             /* Reihe in Bewegung */
        LineBox(sLineNew - 1, &b);
        Dirty(&b);
        sLineNew = 0;
    }
    if (sTrayNew) {
        TrayBox(&b);
        Dirty(&b);
        sTrayNew = FALSE;
    }
    if (tile.on || tile.shown.on) {
        b.l = PIX(tile.x);
        b.t = PIX(tile.y - tile.z) - Z(2);
        b.r = b.l + cell + Z(5);
        b.b = PIX(tile.y) + cell + Z(6);
        Track(&tile.shown, tile.on, &b);
    }
    for (i = 0, f = figs; i < NUM_SEATS; i++, f++) {
        if (i == sGame.turn && sMode == M_GAME && sPulse != sPulseShown) f->moved = TRUE;
        if (!f->moved) continue;
        f->moved = FALSE;
        FigBox(f, &b);
        Track(&f->shown, f->vis, &b);
    }
    sPulseShown = sPulse;
    if (sWormNew) {
        sWormNew = FALSE;
        if (sWormC != NO_CELL) {
            CellBox(sWormC, &b);
            SpriteBox(SP_WORM2, (b.l + b.r) / 2, (b.t + b.b) / 2 + Z(8), &b);
        }
        Track(&sWormShown, sWormC != NO_CELL && sWormUp, &b);
    }
    for (a = animals; a < animals + NUM_SEATS; a++) {
        if (sGame.kind[a->who] == PL_NONE) continue;
        if (a->moved) {
            PortraitBox(a, &b);
            Track(&a->shown, TRUE, &b);
        } else if (a->face) {
            FaceBox(a, &b);
            Dirty(&b);
        }
        a->moved = a->face = FALSE;
        if (a->card) {                          /* Schild und Punkte */
            b = signs[a->who];
            b.b += Z(21);
            Dirty(&b);
            a->card = FALSE;
        }
    }
    if (fly.on || fly.shown.on) {
        SpriteBox(SP_FLY0, PIX(fly.x), PIX(fly.y), &b);
        Track(&fly.shown, fly.on, &b);
    }
    if (sBubNew) {
        BubbleBox(&b);
        Track(&sBubShown, sBubText != NULL, &b);
        sBubNew = FALSE;
    }
    for (o = loot; o < loot + NUM_LOOT; o++) {
        if (!o->on && !o->shown.on) continue;
        SpriteBox(SP_ITEM0, PIX(o->x), PIX(o->y), &b);
        Track(&o->shown, o->on, &b);
    }
    for (s = stars; s < stars + NUM_STARS; s++) {
        if (!s->on && !s->shown.on) continue;
        SpriteBox(SP_STAR2, PIX(s->x), PIX(s->y), &b);
        Track(&s->shown, s->on, &b);
    }
    for (c = bits; c < bits + NUM_BITS; c++) {
        if (!c->on && !c->shown.on) continue;
        b.l = PIX(c->x);
        b.t = PIX(c->y);
        b.r = b.l + Z(7);
        b.b = b.t + Z(8);
        Track(&c->shown, c->on, &b);
    }
}

/***********************************************************************
 *              DrawChanges
 ***********************************************************************
 * ZWECK:       Alles, was sich seit dem letzten Aufruf geaendert hat, auf
 *              den Bildschirm bringen.
 * AUFGERUFEN:  GamePaint und GameDraw, wenn das Fenster bereit ist
 * VERAENDERT:  sFull, sPanelNew, sHudDirty (danach 0)
 ***********************************************************************/
static void
DrawChanges(void)
{
    word i;

    CheckThings();
    if (sFull) {                                /* alles neu */
        sDirtyN = 0;
        sHudDirty = HUD_ALL;
        if (sRealW > W) {                       /* Streifen neben dem Spielfeld */
            KAreaColor(C_GREEN);
            KFillRect(W, hudH, sRealW - 1, H - 1);
            KAreaColor(C_LIGHT_GRAY);
            KFillRect(W, 0, sRealW - 1, hudH - 1);
        }
    } else {
        if (sPanelNew && !sPanel) Dirty(&solid[SOLID_PANEL]);
        if (!sDirtyN && !sHudDirty && !sPanelNew) return;
    }
    if (sPanel && (sPanelNew || sFull)) PaintPanel();
    if (sFull) {
        ComposeAround(0, hudH, W, H, 0);
        PaintSigns(NULL);
    }
    for (i = 0; i < sDirtyN; i++) {
        ComposeAround(dirty[i].l, dirty[i].t, dirty[i].r, dirty[i].b, 0);
    }
    /* Schrift auf Schildern und Sprechblase, wo eben gemalt wurde */
    for (i = 0; i < sDirtyN; i++) PaintSigns(&dirty[i]);
    if (sHudDirty) PaintHud(sHudDirty);
    sDirtyN = 0;
    sFull = FALSE;
    sHudDirty = 0;
    sPanelNew = FALSE;
}
