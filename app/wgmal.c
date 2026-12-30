/***********************************************************************
 *
 *  PROJEKT:   Wuehlgaenge 1.0.1 fuer GeoWorks 1.*
 *  DATEI:     wgmal.c  -  Bilder im Speicher zusammensetzen
 *
 *  Ein Stueck Spielfeld entsteht in einem eigenen Speicherblock, ein Byte
 *  je Punkt, und kommt dann mit einem einzigen GrDrawBitmap auf den
 *  Bildschirm. So flackert nichts.
 *
 *  Ablauf (siehe Compose in wgbild.c):
 *      CanvasOpen(l, t, r, b)      Stueck festlegen
 *      FillBox, DrawSprite ...     hineinmalen, Koordinaten des Fensters
 *      CanvasClip(l, t, r, b)      eine Weile nur in diesem Teil malen
 *      CanvasShow()                auf den Bildschirm
 *
 *  Farben sind die 16 Standardfarben von GEOS. Ein "Paar" enthaelt zwei
 *  Farben, die sich schachbrettartig abwechseln; so entstehen Mischtoene.
 *
 *  Die Bilder liegen in eigenen Ressourcen (Nummer IMG_RES + Block), weil
 *  Code und Daten zusammen nur 64 KB gross sein duerfen. GEOS laedt sie bei
 *  Bedarf und darf sie jederzeit wieder wegwerfen.
 *
 ***********************************************************************/


#define CANVAS_MAX  32000U      /* groesstes Stueck in Bytes */
#define BM_HEAD     6           /* Bitmap-Kopf: Breite, Hoehe, Art */
#define TILE_OFF    (CANVAS_MAX + BM_HEAD)  /* dahinter: ein Erdstueck, ausgepackt */
#define TILE_MAX    (115 * 115) /* ... beim groessten Massstab. Die Summe steht
                                 * als BLKSIZE auch in geruest.nasm */

/* Zwei Farben -> Paar */
#define PairOf(c)   ((c)[0] | ((c)[1] << 8))

/* Das Stueck, in das gerade gemalt wird */
static word         cvSeg;              /* Speicherblock, siehe GameInit */
static byte __far  *cvP;                /* erster Punkt */
static sword        cvL, cvT, cvR, cvB;    /* Rechteck, r/b ausschliesslich */
static word         cvW;                   /* Breite, r - l */
static word         cvS;                   /* Bytes je Zeile im Speicher */

/* Rechteck l..b fuellen; was ausserhalb liegt, wird abgeschnitten */
static void
FillBox(sword l, sword t, sword r, sword b, word pair)
{
    byte __far *d;
    word  n;

    if (l < cvL) l = cvL;
    if (t < cvT) t = cvT;
    if (r > cvR) r = cvR;
    if (b > cvB) b = cvB;
    if (l >= r || t >= b) return;
    n = r - l;
    d = cvP + (word) (t - cvT) * cvS + (word) (l - cvL);
    if ((l + t) & 1) pair = (pair >> 8) | (pair << 8);
    for (; t < b; t++) {
        FillPair(d, pair, n);
        d += cvS;
        pair = (pair >> 8) | (pair << 8);
    }
}

/***********************************************************************
 *              Schatten und Leuchten
 ***********************************************************************/

/* Jeder zweite Punkt bekommt eine andere Farbe */
#define TONE_DARK   0           /* Schatten */
#define TONE_GLOW   1           /* leuchtet golden */
#define TONE_WAY    2           /* nur der helle Boden der Gaenge leuchtet */
static const byte toneCol[2] = { C_BLACK, C_YELLOW };

/* Punkte l .. r-1 der Zeile y toenen, auf das Stueck begrenzt */
static void
ToneSpan(sword y, sword l, sword r, word tone)
{
    byte __far *d;

    if (y < cvT || y >= cvB) return;
    if (l < cvL) l = cvL;
    if (r > cvR) r = cvR;
    if (l >= r) return;
    d = cvP + (word) (y - cvT) * cvS + (word) (l - cvL);
    if (tone == TONE_WAY) {             /* der Boden ist weiss-gelb gerastert */
        for (; l < r; l++, d++) if (*d == C_WHITE) *d = C_YELLOW;
    } else {
        if ((l + y) & 1) l++, d++;
        for (; l < r; l += 2, d += 2) *d = toneCol[tone];
    }
}

static void
ToneBox(sword l, sword t, sword r, sword b, word tone)
{
    for (; t < b; t++) ToneSpan(t, l, r, tone);
}

/* Halbe Breite eines Kreises vom Radius 255 in der Hoehe 0 .. 63 (von 64) */
static const byte circle[64] = {
    255,255,255,255,255,254,254,253,253,252,252,251,250,250,249,248,
    247,246,245,244,242,241,239,238,236,235,233,231,229,227,225,223,
    221,218,216,213,211,208,205,202,199,196,192,189,185,181,177,173,
    169,164,159,154,149,143,137,130,123,116,108,99,89,77,63,45
};

/* Ellipse toenen, Mitte x, y */
static void
ToneOval(sword x, sword y, sword rx, sword ry, word tone)
{
    sword i, w;

    if (rx < 1 || ry < 1) return;
    for (i = -ry; i <= ry; i++) {
        if (y + i < cvT || y + i >= cvB) continue;
        w = (sword) ((word) (i < 0 ? -i : i) * 63 / (word) ry);
        w = (sword) ((word) circle[w] * (word) rx / 255);
        ToneSpan(y + i, x - w, x + w + 1, tone);
    }
}

/***********************************************************************
 *              DrawRuns
 ***********************************************************************
 * ZWECK:       Eine Zeile eines Bildes malen, auf das Stueck begrenzt.
 * PARAMETER:   p     die Zeile. Ein Lauf ist ein Byte: oben fuenf Bit Farbe
 *                    (sprPal, 0 = durchsichtig), unten drei Bit Laenge; ist
 *                    sie 7, steht sie im naechsten Byte. 0 = Ende.
 *              d     Anfang der Zeile im Stueck
 *              x     wo die Zeile beginnt, ab der linken Kante des Stuecks
 *              odd   Rasterung um einen Punkt verschoben
 * HINWEIS:     spMirror: von rechts nach links, x = rechter Rand
 ***********************************************************************/
static Boolean spMirror;                /* naechstes Bild gespiegelt malen */

static void
DrawRuns(const byte __far *p, byte __far *d, sword x, word odd)
{
    sword n, a, e, w = (sword) cvW, x0 = x;
    word  k, pair;

    while ((k = *p++) != 0) {
        n = k & 7;
        if (n == 7) n = *p++;
        k >>= 3;
        if (spMirror) {
            e = x;
            a = x -= n;
            if (e <= 0) return;
        } else {
            a = x;
            e = x += n;
            if (a >= w) return;
        }
        if (!k) continue;
        if (a < 0) a = 0;
        if (e > w) e = w;
        if (a >= e) continue;
        pair = sprPal[k];
        if ((a - x0 + odd) & 1) pair = (pair >> 8) | (pair << 8);
        FillPair(d + a, pair, e - a);
    }
}

/* Bild nr so malen, dass sein Bezugspunkt auf x, y liegt. Sein Block wird nur
 * dafuer gesperrt; GEOS darf ihn danach wieder auslagern. */
static void
DrawSprite(word nr, sword x, sword y)
{
    const Spr  *s = &sprTab[szi][nr];
    const word __far *row;
    byte __far *d;
    sword       t, b;
    word        seg;

    x -= s->ax;
    y -= s->ay;
    t = y;
    b = y + s->h;
    if (t < cvT) t = cvT;
    if (b > cvB) b = cvB;
    if (t >= b || x >= cvR || x + s->w <= cvL) return;
    seg = KLock(IMG_RES + s->blk);
    row = MK_FP(seg, s->off + (word) (t - y) * 2);
    d = cvP + (word) (t - cvT) * cvS;
    if (spMirror) x += s->w;
    for (; t < b; t++) {
        /* am Anfang steht die Lage der Zeilen, je ein Wort */
        DrawRuns(MK_FP(seg, *row), d, x - cvL, t - y);
        row++;
        d += cvS;
    }
    KUnlock(IMG_RES + s->blk);
}

/* Rechteck, das Bild nr dabei bedeckt */
static void
SpriteBox(word nr, sword x, sword y, Box *b)
{
    b->l = x - SPR_X(nr);
    b->t = y - SPR_Y(nr);
    b->r = b->l + SPR_W(nr);
    b->b = b->t + SPR_H(nr);
}

/* Stueck beginnen */
static void
CanvasOpen(sword l, sword t, sword r, sword b)
{
    cvP = MK_FP(cvSeg, BM_HEAD);
    cvL = l;
    cvT = t;
    cvR = r;
    cvB = b;
    cvW = cvS = r - l;
}

/* Bis CanvasUnclip nur im Rechteck l..b malen. RUECKGABE: FALSE = davon ist
 * hier nichts zu sehen, dann bleibt alles, wie es war. */
static byte __far *cvKeepP;
static sword cvKeep[4];
static Boolean
CanvasClip(sword l, sword t, sword r, sword b)
{
    if (l < cvL) l = cvL;
    if (t < cvT) t = cvT;
    if (r > cvR) r = cvR;
    if (b > cvB) b = cvB;
    if (l >= r || t >= b) return FALSE;
    cvKeepP = cvP;
    cvKeep[0] = cvL;
    cvKeep[1] = cvT;
    cvKeep[2] = cvR;
    cvKeep[3] = cvB;
    cvP += (word) (t - cvT) * cvS + (word) (l - cvL);
    cvL = l;
    cvT = t;
    cvR = r;
    cvB = b;
    cvW = r - l;
    return TRUE;
}
static void
CanvasUnclip(void)
{
    cvP = cvKeepP;
    cvL = cvKeep[0];
    cvT = cvKeep[1];
    cvR = cvKeep[2];
    cvB = cvKeep[3];
    cvW = cvR - cvL;
}

/***********************************************************************
 *              Gedrehte Erdstuecke
 ***********************************************************************/

/* Bild zu den Gaengen eines Stuecks (wgregel.c) */
static const byte tileSpr[16] = {
    SP_TILE15, SP_TILE15, SP_TILE15, SP_TILE3, SP_TILE15, SP_TILE5, SP_TILE6, SP_TILE7,
    SP_TILE15, SP_TILE9, SP_TILE10, SP_TILE11, SP_TILE12, SP_TILE13, SP_TILE14, SP_TILE15
};

static byte sTileMask;                  /* dieses Stueck ist ausgepackt, 0 = keins */

/* Stueck mask hinter die Zeichenflaeche auspacken (TILE_OFF) */
static void
UnpackTile(byte mask)
{
    byte __far *p = cvP;
    sword l = cvL, t = cvT, r = cvR, b = cvB;
    word  w = cvW, s = cvS;

    if (sTileMask == mask) return;
    /* einfach so tun, als waere das Stueck Spielfeld dort */
    cvP = MK_FP(cvSeg, TILE_OFF);
    cvL = cvT = 0;
    cvR = cvB = cell;
    cvW = cvS = cell;
    DrawSprite(tileSpr[mask], cell / 2, cell / 2);
    sTileMask = mask;
    cvP = p;
    cvL = l;
    cvT = t;
    cvR = r;
    cvB = b;
    cvW = w;
    cvS = s;
}

/***********************************************************************
 *              DrawTurned
 ***********************************************************************
 * ZWECK:       Ein Stueck gedreht und verkleinert malen.
 * PARAMETER:   x, y   Mitte
 *              angle  Winkel, 65536 = volle Drehung im Uhrzeigersinn
 *              size   Groesse in 1/256; 0 = so gross, dass es beim Drehen
 *                     genau in sein Feld passt
 ***********************************************************************/
static void
DrawTurned(byte mask, sword x, sword y, word angle, word size)
{
    sword s = Sin(angle), c = Sin(angle + 0x4000), as, ac;
    sword half, dx, dy, l, r, t, b;
    word  n, u, v, us, vs, cl = cell;
    byte __far *d, __far *q;

    as = (s < 0) ? -s : s;
    ac = (c < 0) ? -c : c;
    if (!size) size = (word) (256L * EINS / ((dword) (word) as + (word) ac));
    if (size < 24) return;
    /* so weit reicht es von der Mitte nach allen Seiten */
    half = (sword) (((dword) cl * size >> 9) * ((dword) (word) as + (word) ac) / EINS) + 1;
    l = x - half;
    r = x + half + 1;
    t = y - half;
    b = y + half + 1;
    if (l < cvL) l = cvL;
    if (t < cvT) t = cvT;
    if (r > cvR) r = cvR;
    if (b > cvB) b = cvB;
    if (l >= r || t >= b) return;
    UnpackTile(mask);

    /* Schritt im Stueck fuer einen Punkt nach rechts, in 1/256 */
    c = (sword) ((sdword) (c >> 6) * 256 / (sword) size);
    s = (sword) ((sdword) (s >> 6) * 256 / (sword) size);
    dx = l - x;
    dy = t - y;
    us = (word) (cl * 128 + 128) + (word) (dx * c + dy * s);
    vs = (word) (cl * 128 + 128) + (word) (dy * c - dx * s);
    d = cvP + (word) (t - cvT) * cvS + (word) (l - cvL);
    for (; t < b; t++, d += cvS) {
        u = us;
        v = vs;
        for (q = d, n = r - l; n; n--, q++) {
            /* links und oben vom Stueck laufen u, v unter 0 und werden als
             * word sehr gross; so genuegt je ein Vergleich */
            if ((u >> 8) < cl && (v >> 8) < cl) {
                *q = *(byte __far *) MK_FP(cvSeg, TILE_OFF + (v >> 8) * cl + (u >> 8));
            }
            u += (word) c;
            v -= (word) s;
        }
        us += (word) s;
        vs += (word) c;
    }

}

/* Stueck ohne Drehung, x, y = linke obere Ecke */
static void
DrawTile(byte mask, sword x, sword y)
{
    DrawSprite(tileSpr[mask], x + cell / 2, y + cell / 2);
}

/* Fertiges Stueck auf den Bildschirm bringen; seine Breite ist gerade */
static void
CanvasShow(void)
{
    word __far *head = MK_FP(cvSeg, 0);

    head[0] = cvW;
    head[1] = cvB - cvT;
    head[2] = 0x0100;                   /* ungepackt, BMF_4BIT */
    PackNibbles(cvP, cvW / 2 * (word) (cvB - cvT));
    KDrawBitmap(cvL, cvT, cvSeg);
}
