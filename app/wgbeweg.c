/***********************************************************************
 *
 *  PROJEKT:   Wuehlgaenge 1.0.1 fuer GeoWorks 1.*
 *  DATEI:     wgbeweg.c  -  alles, was sich bewegt
 *
 *  Tiere in den Gaengen und auf ihren Karten, das fliegende Erdstueck,
 *  gesammelte Vorraete, Schmetterling, Sterne, Kruemel und Konfetti. Die
 *  Funktionen Step... rechnen jeweils 1/30 Sekunde weiter; gezeichnet wird
 *  in wgbild.c. Orte sind in 1/16 Bildpunkt.
 *
 ***********************************************************************/


/***********************************************************************
 *              Winkel
 ***********************************************************************/

/* Viertelkreis in 16 Schritten, mal EINS */
static const sword quarter[17] = {
    0,1606,3196,4756,6270,7723,9102,10394,11585,12665,13623,14449,15137,15679,
    16069,16305,16384
};

/* Sinus; der volle Kreis hat 65536 Schritte */
static sword
Sin(word a)
{
    word  i;
    sword v;

    i = a & 0x7fff;
    if (i > 0x4000) i = 0x8000 - i;
    v = quarter[i >> 10];
    if (i & 1023) {             /* zwischen zwei Stuetzstellen */
        v += (sword) (((sdword) (quarter[(i >> 10) + 1] - v) * (sword) (i & 1023)) >> 10);
    }
    return (a & 0x8000) ? -v : v;
}

/***********************************************************************
 *              Sterne, Konfetti
 ***********************************************************************/

/* n Sterne spruehen von x, y weg (1/16 Punkt) */
static void
Sparkle(sword x, sword y, word n)
{
    Star *s;

    for (s = stars; s < stars + NUM_STARS && n; s++) {
        if (s->on) continue;
        s->on = TRUE;
        s->size = 2;
        s->t = 10 + Rnd(10);
        s->x = x;
        s->y = y;
        s->vx = Z((sword) Rnd(101) - 50);
        s->vy = Z(-(sword) Rnd(56) - 10);
        n--;
    }
}

static void
Confetti(word count)
{
    Bit *c;

    for (c = bits; c < bits + NUM_BITS && count; c++) {
        if (c->on) continue;
        c->on = TRUE;
        c->col = (byte) Rnd(COL_CRUMB);
        c->x = FIX(Z(10) + (sword) Rnd(W - Z(30)));
        c->y = FIX(hudH - (sword) Rnd(H / 3));      /* nach und nach */
        c->vx = Z((sword) Rnd(33) - 16);
        c->vy = Z(24 + Rnd(28));
        c->turn = Rnd(32768U) * 2;
        c->spin = 1800 + Rnd(4000);
        count--;
    }
}

/* n Erdkruemel spritzen bei x, y hoch (Bildpunkte) */
static void
Crumbs(sword x, sword y, word n)
{
    Bit *c;

    for (c = bits; c < bits + NUM_BITS && n; c++) {
        if (c->on) continue;
        c->on = TRUE;
        c->col = COL_CRUMB;
        c->x = FIX(x);
        c->y = FIX(y);
        c->vx = Z((sword) Rnd(61) - 30);
        c->vy = Z(-(sword) Rnd(40) - 22);
        c->turn = Rnd(32768U) * 2;
        c->spin = 3000 + Rnd(4000);
        c->life = 14 + Rnd(8);
        n--;
    }
}

static void
StepBits(void)
{
    Bit  *c;
    Star *s;

    for (c = bits; c < bits + NUM_BITS; c++) {
        if (!c->on) continue;
        c->y += c->vy;
        c->turn += c->spin;
        if (c->col == COL_CRUMB) {                  /* faellt und liegt */
            c->x += c->vx;
            c->vy += Z(7);
            if (!--c->life) c->on = FALSE;
            continue;
        }
        c->x += c->vx + Z(Sin(c->turn / 2) >> 10);  /* schaukelt */
        if (c->y > FIX(H)) c->on = FALSE;
    }
    for (s = stars; s < stars + NUM_STARS; s++) {
        if (!s->on) continue;
        s->x += s->vx;
        s->y += s->vy;
        s->vy += Z(5);
        if (!--s->t) s->on = FALSE;
        else if (s->t < 10) s->size = s->t / 5;
    }
}

/***********************************************************************
 *              Tiere in den Gaengen
 ***********************************************************************/

/* Hoehe beim Fallen, 0 .. EINS; p = 0 .. EINS: faellt und huepft noch
 * zweimal */
static sword
Fall(word p)
{
    word q;

    if (p < 9800) return EINS - (sword) ((dword) p * p / 5862);
    if (p < 13800) {
        q = p - 9800;
        return (sword) ((dword) q * (4000 - q) / 3000);
    }
    q = p - 13800;
    return (sword) ((dword) q * (2584 - q) / 4000);
}

/* Weich anfahren und bremsen: 3p^2 - 2p^3 */
static sword
Smooth(word p)
{
    sword e = Mul14(p, p);
    return e + 2 * Mul14(e, EINS - p);
}

/* Bei kurzer Animation dauert alles halb so lange */
static word
Steps(word n)
{
    return (sOpts & OPT_QUICK) ? n / 2 + 1 : n;
}

/* Wo steht Tier who in Ruhe? Teilen sich mehrere ein Stueck, ruecken sie
 * auseinander. (1/16 Punkt) */
static void
FigHome(word who, sword *x, sword *y)
{
    word i, n = 0, me = 0;
    static Box  b;

    for (i = 0; i < NUM_SEATS; i++) {
        if (sGame.pos[i] != sGame.pos[who]) continue;
        if (i < who) me++;
        n++;
    }
    CellBox(sGame.pos[who], &b);
    *x = FIX((b.l + b.r) / 2 + Z(7) * ((sword) (2 * me) - (sword) (n - 1)));
    *y = FIX((b.t + b.b) / 2 + Z(12) + Z(2) * (sword) me);
}

/* Alle ruhenden Tiere an ihren Platz stellen */
static void
PlaceFigs(void)
{
    static sword x, y;
    word  i;
    Fig  *f;

    for (i = 0; i < NUM_SEATS; i++) {
        f = &figs[i];
        f->vis = (sGame.pos[i] != NO_CELL);
        if (!f->vis || f->anim) continue;
        FigHome(i, &x, &y);
        if (x == f->x && y == f->y && !f->z && !f->step) continue;
        f->x = x;
        f->y = y;
        f->z = 0;
        f->step = 0;
        f->moved = TRUE;
    }
}

/* Tier who von da, wo es ist, zu seinem Stueck laufen oder springen lassen */
static void
MoveFig(word who, byte kind, word steps)
{
    Fig *f = &figs[who];

    FigHome(who, &f->ex, &f->ey);
    f->anim = kind;
    f->t = 0;
    f->dur = steps;
    f->sx = f->x;
    f->sy = f->y;
    if (f->ex != f->sx) f->left = (f->ex < f->sx);
}

static void
StepFig(word who)
{
    Fig  *f = &figs[who];
    word  q;
    sword e;

    if (!f->anim) return;
    f->moved = TRUE;
    if (++f->t >= f->dur) {
        f->anim = FA_NONE;
        f->x = f->ex;
        f->y = f->ey;
        f->z = 0;
        f->step = 0;
        return;
    }
    q = (word) ((dword) f->t * EINS / f->dur);
    /* Laufen geht gleichmaessig, Springen faehrt weich an */
    e = (f->anim == FA_WALK) ? (sword) q : Smooth(q);
    f->x = f->sx + Mul14(f->ex - f->sx, e);
    f->y = f->sy + Mul14(f->ey - f->sy, e);
    if (f->anim == FA_WALK) {
        f->step = 1 + ((sStepNo + (q > EINS / 2)) & 1);
        f->z = Mul14(Mul14(q, EINS - q), Z(4 * 16) * 4);
    } else {
        f->step = 1;
        f->z = Mul14(Mul14(q, EINS - q),
                     Z((f->anim == FA_JUMP ? 46 : 14) * 16) * 4);
    }
}

static Boolean
FigsMoving(void)
{
    return figs[0].anim || figs[1].anim || figs[2].anim || figs[3].anim;
}

/***********************************************************************
 *              Das freie Stueck in der Luft
 ***********************************************************************/

/* Von x1, y1 nach x2, y2 (Bildpunkte, linke obere Ecke) */
static void
FlyTile(sword x1, sword y1, sword x2, sword y2, word steps)
{
    tile.on = TRUE;
    tile.t = 0;
    tile.dur = steps;
    tile.x = tile.sx = FIX(x1);
    tile.y = tile.sy = FIX(y1);
    tile.z = 0;
    tile.ex = FIX(x2);
    tile.ey = FIX(y2);
    sTrayIn = FALSE;
    sTrayNew = TRUE;
}

static void
StepTile(void)
{
    word  q;
    sword e;

    if (!tile.on) return;
    if (++tile.t >= tile.dur) {
        tile.on = FALSE;
        return;
    }
    q = (word) ((dword) tile.t * EINS / tile.dur);
    e = Smooth(q);
    /* halbe Wege addieren: der ganze passt nicht immer in ein sword */
    tile.x = tile.sx + Mul14(tile.ex / 2 - tile.sx / 2, e) * 2;
    tile.y = tile.sy + Mul14(tile.ey / 2 - tile.sy / 2, e) * 2;
    tile.z = Mul14(Mul14(q, EINS - q), Z(18 * 16) * 4);
}

/***********************************************************************
 *              Gesammelte Vorraete fliegen zur Karte
 ***********************************************************************/

static void
Collect(byte kind, byte who, sword x, sword y)
{
    Loot *o;

    for (o = loot; o < loot + NUM_LOOT - 1 && o->on; o++) ;
    if (o->on) sGame.score[o->who] += WORTH(o->kind);   /* keiner mehr frei */
    o->on = TRUE;
    o->kind = kind;
    o->who = who;
    o->t = 0;
    o->x = o->sx = FIX(x);
    o->y = o->sy = FIX(y);
    o->ex = FIX(signs[who].l + Z(14));
    o->ey = FIX(signs[who].b + Z(11));
}

static void
StepLoot(void)
{
    Loot *o;
    word  q, dur = Steps(26);
    sword e;

    for (o = loot; o < loot + NUM_LOOT; o++) {
        if (!o->on) continue;
        if (++o->t >= dur) {                    /* angekommen: zaehlt */
            o->on = FALSE;
            sGame.score[o->who] += WORTH(o->kind);
            animals[o->who].card = TRUE;
            Sparkle(o->ex, o->ey, 4);
            continue;
        }
        q = (word) ((dword) o->t * EINS / dur);
        e = Smooth(q);
        o->x = o->sx + Mul14(o->ex / 2 - o->sx / 2, e) * 2;
        o->y = o->sy + Mul14(o->ey / 2 - o->sy / 2, e) * 2 -
               Mul14(Mul14(q, EINS - q), Z(40 * 16) * 4);
    }
}

static Boolean
LootFlying(void)
{
    const Loot *o;
    for (o = loot; o < loot + NUM_LOOT; o++) if (o->on) return TRUE;
    return FALSE;
}

/***********************************************************************
 *              Die Tiere auf ihren Karten
 ***********************************************************************/

/* Laune eines Tiers fuer so viele Schritte */
static void
SetMood(byte who, byte mood, word steps)
{
    animals[who].mood = mood;
    animals[who].moodT = steps;
}

/* Sprechblase fuer so viele Schritte */
static void
Say(byte who, const char *text, word steps)
{
    const Animal *a = &animals[who];

    if (sGame.kind[who] == PL_NONE) return;
    if (sBubShown.on) {                 /* die alte Stelle nicht vergessen */
        Dirty(&sBubShown.box);
        sBubShown.on = FALSE;
    }
    bubT = a->y - Z(70);
    bubB = bubT + Z(22);
    sBubText = text;
    sBubT = steps;
    sBubNew = TRUE;
}
static void
Hush(void)
{
    if (!sBubText) return;
    sBubText = NULL;
    sBubNew = TRUE;
}

/* Einen von drei aufeinander folgenden Spruechen */
static void
SayOne(byte who, const char *const *text, word steps)
{
    Say(who, text[Rnd(3)], steps);
}
static const char *const sayFound[3] = { StrLecker, StrHab, StrSchmatz };
static const char *const sayRide[3]  = { StrHui, StrUiui, StrFestH };

/* Wohin schaut es, wenn dort etwas passiert? */
static byte
EyesTo(const Animal *a, sword x, sword y)
{
    if (x < a->x - Z(34)) return EY_LEFT;
    if (x > a->x + Z(34)) return EY_RIGHT;
    return (y > a->y - Z(30)) ? EY_DOWN : EY_FRONT;
}

/***********************************************************************
 *              StepAnimal
 ***********************************************************************
 * ZWECK:       Gesicht und Haltung eines Tiers fuer diesen Schritt
 *              bestimmen. Neu gezeichnet wird nur, was sich aendert.
 ***********************************************************************/
static void
StepAnimal(Animal *a)
{
    byte    eye, mouth = MO_NORMAL;
    Boolean up = FALSE;
    sword   hop = 0, q;

    if (a->moodT && !--a->moodT) a->mood = MD_NONE;
    a->t++;
    if (!a->glanceT--) {                        /* mal hierhin, mal dorthin */
        a->glanceT = 50 + Rnd(110);
        a->glance = (Rnd(4) == 0);
    }
    if (!a->blinkT--) a->blinkT = 60 + Rnd(120);

    eye = a->glance ? EY_FRONT : EyesTo(a, sFocusX, sFocusY);
    if (a->who == sGame.turn && sMode == M_GAME) {      /* ist dran: wippt */
        hop = Z((Sin(a->t * 1500) >> 7) + 128) / 100;
    }
    switch (a->mood) {
    case MD_CHEER:                              /* huepft und winkt */
        up = TRUE;
        q = a->t & 15;
        hop = Z(q * (16 - q)) / 8;
        eye = EY_HAPPY;
        mouth = MO_OPEN;
        break;
    case MD_HAPPY:
        eye = EY_HAPPY;
        mouth = MO_OPEN;
        break;
    case MD_SAD:
        eye = EY_SAD;
        mouth = MO_SAD;
        break;
    case MD_THINK:
        eye = ((a->t / 28) & 1) ? EY_LEFT : EY_DOWN;
        break;
    case MD_SLEEP:
        eye = EY_CLOSED;
        break;
    }
    if (a->blinkT < 4 && eye < EY_CLOSED) eye = EY_CLOSED;
    if (up != a->up || hop != a->hop) a->moved = TRUE;
    if (eye != a->eye || mouth != a->mouth) a->face = TRUE;
    a->up = up;
    a->hop = hop;
    a->eye = eye;
    a->mouth = mouth;
}

/***********************************************************************
 *              Schmetterling
 ***********************************************************************/

/* Der Falter flattert in Schlangenlinien von rechts nach links */
static void
StepFly(void)
{
    static const byte wing[4] = { 0, 1, 2, 1 };

    if (!fly.on) {
        if (fly.wait) {
            fly.wait--;
            return;
        }
        fly.on = TRUE;
        fly.t = 0;
        fly.x = FIX(W + Z(12));
        fly.ground = hudH + Z(60) + (sword) Rnd(H - hudH - Z(120));
    }
    fly.t++;
    fly.x -= Z(24) + Z(Sin(fly.t * 900) >> 10);
    fly.y = FIX(fly.ground) + Z(Sin(fly.t * 1300) >> 4) / 2 + Z(Sin(fly.t * 4100) >> 6);
    fly.dir = wing[(fly.t >> 1) & 3];
    if (fly.x < -FIX(Z(14))) {
        fly.on = FALSE;
        fly.wait = 700 + Rnd(1500);
    }
}
