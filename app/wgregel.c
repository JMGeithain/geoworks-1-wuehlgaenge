/***********************************************************************
 *
 *  PROJEKT:   Wuehlgaenge 1.0.1 fuer GeoWorks 1.*
 *  DATEI:     wgregel.c  -  Spielregeln und Computergegner
 *
 *  Reines Rechnen, ohne GEOS. Die Regeln sind dieselben wie in der Fassung
 *  fuer FreeGEOS; nur der Computer denkt hier in kleinen Schritten nach
 *  (ThinkSome), damit sich derweil alles weiter bewegt.
 *
 *  Das Feld hat COLS x ROWS Erdstuecke, Nummer = Zeile * COLS + Spalte.
 *  Stueck SPARE liegt daneben; damit wird geschoben.
 *
 ***********************************************************************/


#define COLS        8
#define ROWS        7
#define NUM_CELLS   56
#define SPARE       56          /* das Stueck neben dem Feld */
#define NO_CELL     255
#define NUM_SEATS   4

/* Gaenge eines Stuecks: Bits */
#define G_N         1
#define G_E         2
#define G_S         4
#define G_W         8

/* Reihen zum Schieben: 0-7 Spalte nach unten, 8-15 Spalte nach oben,
 * 16-22 Zeile nach rechts, 23-29 Zeile nach links */
#define LN_UP       8
#define LN_RIGHT    16
#define LN_LEFT     23
#define NUM_LINES   30
#define NO_LINE     255

/* Vorraete: 0 = keiner, sonst Bild + 1. Die goldene Nuss zaehlt 3. */
#define NUM_ITEMS   8
#define IT_GOLD     8
#define WORTH(i)    ((i) == IT_GOLD ? 3 : (i) ? 1 : 0)

typedef struct {
    byte m[NUM_CELLS + 1];      /* Gaenge, G_... */
    byte it[NUM_CELLS + 1];     /* Vorrat darauf */
} Board;

static dword sSeed;             /* Zustand; der Start kommt von der Uhr */

/* Zufallszahl 0 .. n-1 */
static word
Rnd(word n)
{
    sSeed = sSeed * 1664525L + 1013904223L;
    return (word) (((sSeed >> 17) * n) >> 15);
}

/* Stueck um k Vierteldrehungen im Uhrzeigersinn drehen */
static byte
Turned(byte m, word k)
{
    word v = m;

    for (; k; k--) v = ((v << 1) | (v >> 3)) & 15;
    return (byte) v;
}

/* Reihe ln: Anfang (dort kommt das neue Stueck hinein), Schritt, Laenge */
static void
LineOf(byte ln, byte *start, sbyte *step, byte *num)
{
    if (ln < LN_UP) {
        *start = ln;
        *step = COLS;
        *num = ROWS;
    } else if (ln < LN_RIGHT) {
        *start = (byte) ((ROWS - 1) * COLS + ln - LN_UP);
        *step = -COLS;
        *num = ROWS;
    } else if (ln < LN_LEFT) {
        *start = (byte) ((ln - LN_RIGHT) * COLS);
        *step = 1;
        *num = COLS;
    } else {
        *start = (byte) ((ln - LN_LEFT) * COLS + COLS - 1);
        *step = -1;
        *num = COLS;
    }
}

/* Dieselbe Reihe von der anderen Seite */
static byte
Opposite(byte ln)
{
    if (ln == NO_LINE) return NO_LINE;
    if (ln < LN_RIGHT) return (byte) (ln < LN_UP ? ln + LN_UP : ln - LN_UP);
    return (byte) (ln < LN_LEFT ? ln + ROWS : ln - ROWS);
}

/***********************************************************************
 *              Push
 ***********************************************************************
 * ZWECK:       Das freie Stueck in Reihe ln schieben. Was am anderen Ende
 *              herausfaellt, ist danach das freie Stueck. Tiere fahren mit;
 *              wer herausfaellt, klettert am Anfang wieder hinein.
 * PARAMETER:   pos  Stueck, auf dem jedes Tier steht (NO_CELL = keins)
 ***********************************************************************/
static void
Push(Board *bd, byte *pos, byte ln)
{
    static byte  start, num;
    static sbyte step;
    byte  c, i, last, m, it;

    LineOf(ln, &start, &step, &num);
    last = (byte) (start + step * (num - 1));
    for (i = 0; i < NUM_SEATS; i++) {
        c = pos[i];
        if (c == NO_CELL) continue;
        if ((step == 1 || step == -1) ? (c / COLS != start / COLS)
                                      : (c % COLS != start % COLS)) continue;
        pos[i] = (c == last) ? start : (byte) (c + step);
    }
    m = bd->m[last];
    it = bd->it[last];
    for (c = last; c != start; c = (byte) (c - step)) {
        bd->m[c] = bd->m[c - step];
        bd->it[c] = bd->it[c - step];
    }
    bd->m[start] = bd->m[SPARE];
    bd->it[start] = bd->it[SPARE];
    bd->m[SPARE] = m;
    bd->it[SPARE] = it;
}

/***********************************************************************
 *              Reach
 ***********************************************************************
 * ZWECK:       Alle Stuecke suchen, die von from aus zu erreichen sind, das
 *              naechste zuerst.
 * PARAMETER:   prev   je Stueck: von wo kommt man dorthin? NO_CELL = gar
 *                     nicht; from zeigt auf sich selbst
 *              order  die erreichbaren in der Reihenfolge des Findens
 * RUECKGABE:   wie viele
 ***********************************************************************/
static word
Reach(const Board *bd, byte from, byte *prev, byte *order)
{
    word i, head = 0, tail = 1;
    byte c, m;

    for (i = 0; i < NUM_CELLS; i++) prev[i] = NO_CELL;
    prev[from] = from;
    order[0] = from;
    while (head < tail) {
        c = order[head++];
        m = bd->m[c];
#define TRY(n)  if (prev[n] == NO_CELL) { prev[n] = c; order[tail++] = (byte) (n); }
        if ((m & G_N) && c >= COLS && (bd->m[c - COLS] & G_S)) TRY(c - COLS)
        if ((m & G_E) && (c & (COLS - 1)) != COLS - 1 && (bd->m[c + 1] & G_W)) TRY(c + 1)
        if ((m & G_S) && c < NUM_CELLS - COLS && (bd->m[c + COLS] & G_N)) TRY(c + COLS)
        if ((m & G_W) && (c & (COLS - 1)) && (bd->m[c - 1] & G_E)) TRY(c - 1)
#undef TRY
    }
    return tail;
}

/* Weg von from nach to in path eintragen, ohne from. RUECKGABE: Laenge */
static word
PathTo(const byte *prev, byte from, byte to, byte *path)
{
    word n = 0, i;
    byte c;

    for (c = to; c != from; c = prev[c]) n++;
    for (i = n, c = to; i; c = prev[c]) path[--i] = c;
    return n;
}

/* Ein neues Feld: 16 gerade, 19 Kurven, 18 Abzweige, 4 Kreuzungen */
static void
MakeBoard(Board *bd)
{
    static const byte kinds[4] = { 5, 3, 7, 15 };
    static const byte nums[4] = { 16, 19, 18, 4 };
    word i, k, n = 0;
    byte t;

    for (k = 0; k < 4; k++) {
        for (i = 0; i < nums[k]; i++) bd->m[n++] = Turned(kinds[k], Rnd(4));
    }
    for (i = NUM_CELLS; i; i--) {
        k = Rnd(i + 1);
        t = bd->m[i];
        bd->m[i] = bd->m[k];
        bd->m[k] = t;
    }
    for (i = 0; i <= NUM_CELLS; i++) bd->it[i] = 0;
}

/* Freies Stueck fuer einen neuen Vorrat: nichts darauf und kein Tier
 * hoechstens zwei Schritte daneben, solange sich so eins findet */
static byte
FreeCell(const Board *bd, const byte *pos)
{
    word  tries, i;
    byte  c;
    sword dx, dy;

    for (tries = 0; tries < 300; tries++) {
        c = (byte) Rnd(NUM_CELLS);
        if (bd->it[c]) continue;
        for (i = 0; i < NUM_SEATS; i++) {
            if (pos[i] == NO_CELL) continue;
            dx = (sword) (pos[i] % COLS) - (sword) (c % COLS);
            dy = (sword) (pos[i] / COLS) - (sword) (c / COLS);
            if (dx < 0) dx = -dx;
            if (dy < 0) dy = -dy;
            if (dx + dy == 0 || (tries < 100 && dx + dy < 3)) break;
        }
        if (i == NUM_SEATS) return c;
    }
    return NO_CELL;
}

/***********************************************************************
 *              Der Computer
 ***********************************************************************/

/* Auftrag */
typedef struct {
    Board bd;
    byte  pos[NUM_SEATS];
    byte  score[NUM_SEATS];
    byte  turn;
    byte  ban;                  /* Reihe, die gerade gesperrt ist */
    byte  goal;
    byte  level;
} Job;

/* Antwort: freies Stueck so oft drehen, in Reihe schieben, dorthin gehen */
typedef struct {
    byte  turns;
    byte  line;
    byte  to;
} Plan;

/* Staerken: Streuung der Bewertung, wie oft irgendetwas gemacht wird (in
 * Prozent), wie viele gute Zuege auch gegen den naechsten Spieler geprueft
 * werden */
typedef struct {
    word noise;
    byte slip, look;
} Level;
#define NUM_LEVELS  4
static const Level levelTab[NUM_LEVELS] = {
    { 260, 45, 0 }, { 110, 15, 0 }, { 12, 0, 0 }, { 0, 0, 10 }
};

/* Wie gut steht es sich auf c? Je naeher am Rest der Vorraete, desto
 * besser: 0 .. 40 */
static sword
Near(const Board *bd, byte c)
{
    word  i;
    sword dx, dy, d, best = 40, v = 0;

    for (i = 0; i < NUM_CELLS; i++) {
        if (!bd->it[i] || i == c) continue;
        dx = (sword) (i & (COLS - 1)) - (sword) (c & (COLS - 1));
        dy = (sword) (i / COLS) - (sword) (c / COLS);
        if (dx < 0) dx = -dx;
        if (dy < 0) dy = -dy;
        d = (dx + dy) * 3;
        if (d < best) best = d;
        v += (40 - d) / 8;
    }
    v = 40 - best + v / 4;
    return v;
}

/***********************************************************************
 *              BestWalk
 ***********************************************************************
 * ZWECK:       Das beste Ziel fuer einen Gang ab from.
 * PARAMETER:   need  so viele Punkte fehlen noch zum Sieg
 *              to    hier kommt das Ziel hinein, NULL = nur bewerten
 * RUECKGABE:   Wert: 100 je Punkt, dazu die Lage danach
 ***********************************************************************/
static sword
BestWalk(const Board *bd, byte from, word need, byte *to)
{
    static byte prev[NUM_CELLS], order[NUM_CELLS], got[NUM_CELLS];
    word  n, i;
    byte  c;
    sword v, best = -1;

    n = Reach(bd, from, prev, order);
    for (i = 0; i < n; i++) {
        c = order[i];
        got[c] = (byte) ((i ? got[prev[c]] : 0) + WORTH(bd->it[c]));
        v = (sword) got[c] * 100;
        if (got[c] >= need) v += 10000;
        if (v + 60 < best) continue;            /* lohnt nicht mehr */
        if (to) v += Near(bd, c);
        if (v > best) {
            best = v;
            if (to) *to = c;
        }
    }
    return best;
}

/* So viele verschiedene Lagen hat ein Stueck */
static word
NumTurns(byte m)
{
    return (m == 15) ? 1 : (m == 5 || m == 10) ? 2 : 4;
}

/***********************************************************************
 *              Nachdenken in Schritten
 ***********************************************************************
 * ZWECK:       Fuer den Spieler sJob.turn alle Reihen und Lagen ausprobieren
 *              und die beste nehmen (T_TRY). "Meisterhaft" sieht sich die
 *              zehn besten Zuege noch einmal an: Was koennte der naechste
 *              Spieler danach holen (T_LOOK)?
 * ABLAUF:      ThinkStart, dann ThinkSome, bis es TRUE liefert; das Ergebnis
 *              steht in sAnswer. Jeder Aufruf bewertet genau eine Stellung.
 ***********************************************************************/
#define T_NONE      0           /* es gibt nichts zu tun */
#define T_TRY       1
#define T_LOOK      2           /* naechsten guten Zug vornehmen */
#define T_THREAT    3           /* ... und die Antworten darauf pruefen */
#define MAX_LOOK    10

static Job     sJob;            /* Auftrag an den Computer */
static Plan    sAnswer;         /* seine Antwort */
static byte    tkState;         /* T_... */
static byte    tkLine;          /* so weit ist er: Reihe und Drehung */
static word    tkTurn;
static word    tkTurns;         /* so viele Lagen hat das freie Stueck */
static Boolean tkSlip;          /* er macht irgendetwas */
static word    tkNeed;          /* so viel fehlt noch zum Sieg */
static Plan    tkTop[MAX_LOOK]; /* die besten Zuege, der beste zuerst */
static sword   tkVal[MAX_LOOK];
static word    tkNum, tkK;
static sword   tkBest, tkThreat;
static Board   tkBd, tkB2;      /* Stellung nach dem Zug, zum Rechnen */
static byte    tkPos[NUM_SEATS], tkP2[NUM_SEATS];
static byte    tkNext;          /* der naechste Spieler */

/* Stellung aus from/pos nach to/p kopieren, das freie Stueck t-mal drehen
 * und in Reihe ln schieben */
static void
TryMove(const Board *from, const byte *pos, Board *to, byte *p, word t, byte ln)
{
    word i;

    *to = *from;
    for (i = 0; i < NUM_SEATS; i++) p[i] = pos[i];
    to->m[SPARE] = Turned(to->m[SPARE], t);
    Push(to, p, ln);
}

static void
ThinkStart(void)
{
    tkState = T_TRY;
    tkLine = 0;
    tkTurn = 0;
    tkTurns = NumTurns(sJob.bd.m[SPARE]);
    tkSlip = (Rnd(100) < levelTab[sJob.level].slip);
    tkNeed = (sJob.goal > sJob.score[sJob.turn]) ? sJob.goal - sJob.score[sJob.turn] : 1;
    tkNum = 0;
}

/* Naechste Lage, naechste Reihe; ban wird ausgelassen. RUECKGABE: FALSE =
 * alle durch */
static Boolean
NextTry(byte ban)
{
    if (++tkTurn >= tkTurns) {
        tkTurn = 0;
        tkLine++;
    }
    if (tkLine == ban) tkLine++;
    return tkLine < NUM_LINES;
}

/* Einen Zug bewerten und einsortieren, die besten zuerst */
static void
ThinkTry(void)
{
    static byte to;
    const Level *lv = &levelTab[sJob.level];
    word  keep = lv->look ? lv->look : 1, k;
    sword v;

    TryMove(&sJob.bd, sJob.pos, &tkBd, tkPos, tkTurn, tkLine);
    v = BestWalk(&tkBd, tkPos[sJob.turn], tkNeed, &to);
    if (tkSlip) v = (sword) Rnd(1000);
    else if (lv->noise) v += (sword) Rnd(lv->noise);
    if (tkNum == keep && v <= tkVal[tkNum - 1]) return;
    if (tkNum < keep) tkNum++;
    for (k = tkNum - 1; k && tkVal[k - 1] < v; k--) {
        tkVal[k] = tkVal[k - 1];
        tkTop[k] = tkTop[k - 1];
    }
    tkVal[k] = v;
    tkTop[k].turns = (byte) tkTurn;
    tkTop[k].line = tkLine;
    tkTop[k].to = to;
}

/* Den guten Zug tkK ausfuehren und einsammeln, was auf dem Weg liegt.
 * Danach steht in tkBd und tkPos, was der naechste Spieler vorfindet. */
static void
ThinkApply(void)
{
    static byte prev[NUM_CELLS], order[NUM_CELLS], path[NUM_CELLS];
    word i;
    byte me = sJob.turn;

    TryMove(&sJob.bd, sJob.pos, &tkBd, tkPos, tkTop[tkK].turns, tkTop[tkK].line);
    Reach(&tkBd, tkPos[me], prev, order);
    i = PathTo(prev, tkPos[me], tkTop[tkK].to, path);
    tkBd.it[tkPos[me]] = 0;
    while (i) tkBd.it[path[--i]] = 0;
    tkPos[me] = tkTop[tkK].to;
    tkNeed = (sJob.goal > sJob.score[tkNext]) ? sJob.goal - sJob.score[tkNext] : 1;
    tkThreat = 0;
    tkTurns = NumTurns(tkBd.m[SPARE]);
    tkTurn = 0;
    tkLine = (Opposite(tkTop[tkK].line) == 0) ? 1 : 0;
}

/* RUECKGABE: TRUE = fertig, sAnswer gilt */
static Boolean
ThinkSome(void)
{
    sword v;

    switch (tkState) {
    case T_TRY:
        if (tkLine == sJob.ban) tkLine++;       /* nur beim ersten Mal */
        ThinkTry();
        if (NextTry(sJob.ban)) return FALSE;
        sAnswer = tkTop[0];
        if (!levelTab[sJob.level].look) break;
        tkNext = sJob.turn;
        do {
            tkNext = (tkNext + 1) % NUM_SEATS;
        } while (sJob.pos[tkNext] == NO_CELL);
        tkBest = -32000;
        tkK = 0;
        tkState = T_LOOK;
        return FALSE;

    case T_LOOK:
        if (tkK >= tkNum) break;
        if (tkVal[tkK] >= 10000) {              /* gewinnt */
            sAnswer = tkTop[tkK];
            break;
        }
        ThinkApply();
        tkState = T_THREAT;
        return FALSE;

    case T_THREAT:
        TryMove(&tkBd, tkPos, &tkB2, tkP2, tkTurn, tkLine);
        v = BestWalk(&tkB2, tkP2[tkNext], tkNeed, NULL);
        if (v > tkThreat) tkThreat = v;
        if (NextTry(Opposite(tkTop[tkK].line))) return FALSE;
        v = tkVal[tkK] - ((tkThreat >= 10000) ? 5000 : tkThreat / 2);
        if (v > tkBest) {
            tkBest = v;
            sAnswer = tkTop[tkK];
        }
        tkK++;
        tkState = T_LOOK;
        return FALSE;
    }
    tkState = T_NONE;
    return TRUE;
}
