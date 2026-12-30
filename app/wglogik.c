/***********************************************************************
 *
 *  PROJEKT:   Wuehlgaenge 1.0.1 fuer GeoWorks 1.*
 *  DATEI:     wglogik.c  -  Spielablauf und Eingaben
 *
 *  Step() rechnet 1/30 Sekunde weiter. Nichts hier zeichnet: Geaenderte
 *  Teile der Leiste bekommen ein Bit in sHudDirty, leuchtende Stuecke
 *  stehen in cellMark, und was sich bewegt, regelt wgbeweg.c.
 *
 *  Ein Zug laeuft durch diese Abschnitte (sPhase):
 *      PH_POP      das Feld baut sich auf (nur am Anfang)
 *      PH_IDLE     freies Stueck drehen und eine Reihe waehlen
 *      PH_FETCH    das Stueck fliegt zu dieser Reihe
 *      PH_SHIFT    die Reihe schiebt sich um ein Feld weiter
 *      PH_JUMP     wer herausgefallen ist, springt vorn wieder hinein
 *      PH_PICK     Ziel waehlen
 *      PH_GO       das Tier laeuft und sammelt ein
 *      PH_WAIT     die Vorraete kommen auf der Karte an
 *      PH_WORM     nach jeder Runde: der Regenwurm dreht ein Stueck
 *      PH_GROW     neue Vorraete fallen auf das Feld; dann NextTurn
 *
 ***********************************************************************/


/***********************************************************************
 *              Auskuenfte ueber das Spiel
 ***********************************************************************/

/* Ist ein Mensch am Zug und darf jetzt schieben oder ein Ziel waehlen? */
static Boolean
HumanTurn(byte phase)
{
    return sMode == M_GAME && sPhase == phase && !sPanel &&
           sGame.kind[sGame.turn] == PL_HUMAN;
}

/* Text fuer die Leiste; davor steht der Name des Spielers, der dran ist,
 * wenn name gesetzt ist */
static void
SetMsg(Boolean name, const char *text, Boolean loud)
{
    sMsgName = name;
    sMsg = text;
    sMsgLoud = loud;
    sHudDirty |= HUD_ALL;
}

/* Die Tafel sitzt mitten auf dem Feld. Links und rechts durch 8 teilbar:
 * alles wird in ganzen Bytes des Bildschirms gezeichnet. */
static void
PlacePanel(void)
{
    Box  *b = &solid[SOLID_PANEL];
    sword h = Z(sPanel == PN_SETUP ? SETUP_H : PANEL_H);

    b->l = (brdX + COLS / 2 * cell - Z(PANEL_W) / 2) & ~7;
    b->r = (b->l + Z(PANEL_W)) & ~7;
    b->t = brdY + ROWS * cell / 2 - h / 2;
    b->b = b->t + h;
}

static void
SetPanel(byte kind)
{
    /* Eine Tafel anderer Groesse stand da: alles darunter erneuern */
    if ((kind == PN_SETUP) != (sPanel == PN_SETUP)) sFull = TRUE;
    sPanel = kind;
    if (sLaidW) PlacePanel();
    sPanelNew = TRUE;
    sHudDirty |= HUD_ALL;
}

/***********************************************************************
 *              Decorate
 ***********************************************************************
 * ZWECK:       Blumen, Klee und Pilze auf der freien Wiese verteilen:
 *              zufaellige Stellen ausprobieren und die nehmen, die nichts
 *              verdecken. Bei gleicher Fenstergroesse immer gleich.
 ***********************************************************************/
static void
Decorate(void)
{
    static const byte kinds[8] = { 0, 4, 1, 0, 2, 4, 3, 0 };
    dword keep = sSeed;
    word  i, k, tries, n = 0;
    static Box b, o[4 + NUM_SEATS * 2];     /* o: hier nicht */
    static Deco  d;

    sSeed = 4711;
    memset(o, 0, sizeof(o));
    o[0].l = brdX - Z(RIM);                     /* Feld und Pfeile */
    o[0].t = brdY - Z(RIM);
    o[0].r = brdX + COLS * cell + Z(RIM);
    o[0].b = brdY + ROWS * cell + Z(RIM);
    TrayBox(&o[1]);
    o[2] = solid[0];
    o[3] = solid[1];
    for (i = 0; i < NUM_SEATS; i++) {
        if (sGame.kind[i] == PL_NONE) continue;
        PortraitBox(&animals[i], &o[4 + i]);
        o[4 + NUM_SEATS + i] = signs[i];
        o[4 + NUM_SEATS + i].b += Z(22);
    }
    for (tries = 0; tries < 260 && n < NUM_DECO; tries++) {
        d.kind = kinds[Rnd(8)];
        d.x = Rnd(W);
        d.y = hudH + Z(20) + (sword) Rnd(H - hudH - Z(21));
        SpriteBox(SP_DECO0 + d.kind, d.x, d.y, &b);
        if (b.l < 0 || b.r > W) continue;
        for (i = 0; i < 4 + NUM_SEATS * 2; i++) {
            if (OVERLAP(b.l, b.t, b.r, b.b, o[i].l, o[i].t, o[i].r, o[i].b)) break;
        }
        if (i < 4 + NUM_SEATS * 2) continue;
        for (i = 0; i < n; i++) {               /* nicht dicht an dicht */
            if (OVERLAP(b.l - Z(8), b.t - Z(4), b.r + Z(8), b.b + Z(4), deco[i].x - Z(8),
                        deco[i].y - Z(16), deco[i].x + Z(8), deco[i].y)) break;
        }
        if (i < n) continue;
        for (k = n++; k && deco[k - 1].y > d.y; k--) deco[k] = deco[k - 1];
        deco[k] = d;                            /* hintere zuerst */
    }
    sDecoN = n;
    sSeed = keep;
}

/***********************************************************************
 *              Layout
 ***********************************************************************
 * ZWECK:       Alles nach der Fenstergroesse W x H einteilen: Massstab,
 *              Feld links, rechts oben das freie Stueck, darunter die
 *              Karten der Spieler.
 * AUFGERUFEN:  TakeSize, NewGame, wenn sich die Groesse aendert
 ***********************************************************************/
static void
Layout(void)
{
    static const byte scales[NUM_SIZES] = { SIZE_LIST };
    word  i;
    sword bw, bh, side, l, r, high;
    Box  *b;

    sLaidW = W;
    sLaidH = H;
    /* der groesste Massstab, der passt */
    for (szi = NUM_SIZES - 1; ; szi--) {
        sz = scales[szi];
        hudH = Z(20);
        cell = Z(46);
        bw = COLS * cell + 2 * Z(RIM);
        bh = ROWS * cell + 2 * Z(RIM);
        if (!szi || (bw + Z(SIDE_W) <= W && bh + hudH <= H)) break;
    }
    sTileMask = 0;
    side = W - bw - Z(6);
    if (side > Z(220)) side = Z(220);
    l = (W - bw - side) / 2;
    brdX = (l + Z(RIM) + 4) & ~7;       /* der Tisch wird in ganzen Bytes gezeichnet */
    brdY = hudH + (H - hudH - bh) / 2 + Z(RIM);

    /* rechts daneben: oben der Kasten und die beiden Knoepfe */
    l = brdX + COLS * cell + Z(RIM + 2);
    r = l + side;
    if (r > W - Z(2)) r = W - Z(2);
    trayX = l + Z(5);
    trayY = hudH + Z(7);
    for (i = 0; i < 2; i++) {
        b = &solid[i];
        b->l = (trayX + cell + Z(8) + 7) & ~7;
        b->r = (r - Z(2)) & ~7;
        if (b->r > b->l + Z(110)) b->r = (b->l + Z(110)) & ~7;
        b->t = trayY - Z(3) + (sword) i * Z(27);
        b->b = b->t + Z(23);
    }

    /* darunter je Spieler ein Tier, links davon Schild und Punkte */
    high = (H - trayY - cell - Z(4)) / NUM_SEATS;
    bubL = l + Z(1);
    bubR = r - Z(78 + 8);
    for (i = 0; i < NUM_SEATS; i++) {
        animals[i].who = (byte) i;
        animals[i].x = r - Z(38);
        animals[i].y = H - (sword) (NUM_SEATS - 1 - i) * high - Z(1);
        animals[i].hop = 0;
        animals[i].shown.on = FALSE;
        animals[i].moved = TRUE;
        signs[i].l = l + Z(1);
        signs[i].r = r - Z(74);
        signs[i].t = animals[i].y - Z(44);
        signs[i].b = signs[i].t + Z(20);
    }

    PlacePanel();

    for (i = 0; i < NUM_BITS; i++) bits[i].on = bits[i].shown.on = FALSE;
    for (i = 0; i < NUM_STARS; i++) stars[i].on = stars[i].shown.on = FALSE;
    for (i = 0; i < NUM_LOOT; i++) {            /* gleich gutschreiben */
        if (loot[i].on) sGame.score[loot[i].who] += WORTH(loot[i].kind);
        loot[i].on = loot[i].shown.on = FALSE;
    }
    for (i = 0; i < NUM_CELLS; i++) {           /* Vorraete: Stelle neu bestimmen */
        itemLift[i] = -1;
        itemShown[i].on = FALSE;
    }
    for (i = 0; i < sGrowN; i++) if (growZ[i]) growZ[i] = Z(60);
    fly.on = fly.shown.on = FALSE;
    /* Was sich gerade bewegt, springt an sein Ziel */
    if (tile.on) tile.t = tile.dur;
    tile.shown.on = FALSE;
    sBubText = NULL;
    sBubShown.on = FALSE;
    sWormShown.on = FALSE;
    for (i = 0; i < NUM_SEATS; i++) {
        figs[i].anim = FA_NONE;
        figs[i].shown.on = FALSE;
    }
    PlaceFigs();
    Decorate();
    sFull = TRUE;
}

/***********************************************************************
 *              Leuchtende Stuecke und Pfeile
 ***********************************************************************/

static void
RefreshMarks(void)
{
    word i;
    byte line = NO_LINE;

    for (i = 0; i < NUM_CELLS; i++) cellMark[i] = 0;
    for (i = 0; i < NUM_LINES; i++) arMark[i] = (i == sGame.ban) ? 2 : 0;
    if (HumanTurn(PH_IDLE)) {
        line = (sHot != NO_LINE) ? sHot : (sTipOn ? sTip.line : NO_LINE);
        if (line == sGame.ban) line = NO_LINE;
        if (line != NO_LINE) arMark[line] = 1;
    }
    if (sPeek != line) sPeekNew = TRUE;
    sPeek = line;
    if (HumanTurn(PH_PICK)) {
        for (i = 0; i < NUM_CELLS; i++) {
            if ((sOpts & OPT_HINTS) && sPrev[i] != NO_CELL) cellMark[i] |= MK_WAY;
        }
        if (sTipOn) cellMark[sTip.to] |= MK_TIP;
        if (sCursor != NO_CELL) cellMark[sCursor] |= MK_CURSOR;
    }
}

/***********************************************************************
 *              Der Computer
 ***********************************************************************/

/* Stellung zum Nachdenken festhalten; ThinkFrame rechnet dann nach und nach */
static void
AskComputer(byte level)
{
    word i;

    sJob.bd = sGame.bd;
    for (i = 0; i < NUM_SEATS; i++) {
        sJob.pos[i] = sGame.pos[i];
        sJob.score[i] = sGame.score[i];
    }
    sJob.turn = sGame.turn;
    sJob.ban = sGame.ban;
    sJob.goal = sGame.goal;
    sJob.level = level;
    sHave = FALSE;
    ThinkStart();
    tkFrames = 0;
}

/***********************************************************************
 *              ThinkFrame
 ***********************************************************************
 * ZWECK:       Einen Teil der Stellungen bewerten: hoechstens THINK_MAX und
 *              hoechstens, bis die BIOS-Uhr weiterspringt. So bleibt auch
 *              auf langsamen Rechnern alles in Bewegung.
 * AUFGERUFEN:  GameStep, einmal je Bild
 ***********************************************************************/
#define THINK_MAX   24
#define THINK_LONG  240         /* so viele Bilder; dann gilt das Beste bisher */
static void
ThinkFrame(void)
{
    word now = KTicks(), n;

    if (tkState == T_NONE) return;
    tkFrames++;
    for (n = 0; n < THINK_MAX && KTicks() == now; n++) {
        if (ThinkSome()) {
            sHave = TRUE;
            return;
        }
    }
    if (tkState != T_TRY && tkFrames > THINK_LONG) {
        tkState = T_NONE;
        sHave = TRUE;
    }
}

/* Was gerade ueberlegt wird, hat sich erledigt */
static void
Forget(void)
{
    tkState = T_NONE;
    sHave = FALSE;
    sAsked = FALSE;
    sTipWait = FALSE;
    sTipOn = FALSE;
}

/***********************************************************************
 *              Schieben
 ***********************************************************************/

/* Freies Stueck eine Vierteldrehung weiter; sSpin zaehlt die Schritte, bis
 * es auch so aussieht */
static void
TurnSpare(void)
{
    sGame.bd.m[SPARE] = Turned(sGame.bd.m[SPARE], 1);
    sSpin = SPIN_STEPS;
    sTrayNew = TRUE;
    sPeekNew = TRUE;
    Snd(SND_TURN);
}

/* Wo liegt das freie Stueck, bevor (in = TRUE) oder nachdem Reihe ln
 * geschoben ist? Linke obere Ecke */
static void
OutsidePos(byte ln, Boolean in, sword *x, sword *y)
{
    static byte  start, num;
    static sbyte step;
    static sword dx, dy;
    static Box   b;

    LineOf(ln, &start, &step, &num);
    LineDir(ln, &dx, &dy);
    CellBox(in ? start : (byte) (start + step * (num - 1)), &b);
    *x = in ? b.l - dx * cell : b.l + dx * cell;
    *y = in ? b.t - dy * cell : b.t + dy * cell;
    /* weiter als bis hier ragt es nicht ueber den Rand (LineBox) */
    if (*y < hudH) *y = hudH;
}

/* Der Spieler hat Reihe ln gewaehlt */
static void
StartPush(byte ln)
{
    static sword x, y;

    sTipOn = FALSE;
    sHot = NO_LINE;
    sPush = ln;
    sSpin = 0;
    sPhase = PH_FETCH;
    sPhaseT = 0;
    sHudDirty |= HUD_BUTTON;
    OutsidePos(ln, TRUE, &x, &y);
    FlyTile(trayX, trayY, x, y, Steps(16));
    RefreshMarks();
}

/* Die Tiere, die auf der Reihe stehen, fahren mit */
static void
CarryFigs(sword by)
{
    static sword dx, dy, x, y;
    word  i;

    LineDir(sLine, &dx, &dy);
    for (i = 0; i < NUM_SEATS; i++) {
        if (sGame.pos[i] == NO_CELL || !InLine(sGame.pos[i], sLine)) continue;
        FigHome(i, &x, &y);
        figs[i].x = x + FIX(dx * by);
        figs[i].y = y + FIX(dy * by);
        figs[i].moved = TRUE;
    }
}

/***********************************************************************
 *              EndShift
 ***********************************************************************
 * ZWECK:       Die Reihe ist angekommen: Feld nachfuehren, das heraus-
 *              gefallene Stueck zum Kasten fliegen lassen. Tiere, die
 *              darauf standen, springen vorn wieder hinein.
 ***********************************************************************/
static void
EndShift(void)
{
    static byte  start, num;
    static sbyte step;
    static sword x, y;
    byte  old[NUM_SEATS], last;
    word  i;

    for (i = 0; i < NUM_SEATS; i++) old[i] = sGame.pos[i];
    LineOf(sLine, &start, &step, &num);
    last = (byte) (start + step * (num - 1));
    Push(&sGame.bd, sGame.pos, sLine);
    sGame.ban = Opposite(sLine);
    OutsidePos(sLine, FALSE, &x, &y);
    FlyTile(x, y, trayX, trayY, Steps(20));
    sLineNew = sLine + 1;
    sLine = NO_LINE;
    sPhase = PH_JUMP;
    sPhaseT = 0;
    for (i = 0; i < NUM_SEATS; i++) {
        if (old[i] != last) continue;
        MoveFig(i, FA_JUMP, Steps(22));
        SayOne((byte) i, sayRide, 40);
        Snd(SND_JUMP);
    }
    PlaceFigs();
    RefreshMarks();
}

/***********************************************************************
 *              Laufen
 ***********************************************************************/

/* Was auf dem Stueck des Spielers liegt, wird aufgesammelt */
static void
TakeItem(void)
{
    byte who = sGame.turn, c = sGame.pos[who], kind = sGame.bd.it[c];
    static Box  b;

    if (!kind) return;
    sGame.bd.it[c] = 0;
    CellBox(c, &b);
    Collect(kind, who, (b.l + b.r) / 2, (b.t + b.b) / 2);
    Sparkle(FIX((b.l + b.r) / 2), FIX((b.t + b.b) / 2), kind == IT_GOLD ? 9 : 5);
    SetMood(who, MD_CHEER, 45);
    if (kind == IT_GOLD) Say(who, StrGold, 60);
    else SayOne(who, sayFound, 40);
    Snd(kind == IT_GOLD ? SND_GOLD : SND_EAT);
}

/* Naechstes Stueck des Wegs */
static void
NextStep(void)
{
    sGame.pos[sGame.turn] = sPath[sPathI++];
    MoveFig(sGame.turn, FA_WALK, Steps(9));
    sStepNo++;
    SndSoft(SND_STEP0 + (sStepNo & 1));
}

/* Zum Stueck to laufen; to = eigenes Stueck heisst stehen bleiben */
static void
StartWalk(byte to)
{
    byte who = sGame.turn;

    sPathN = PathTo(sPrev, sGame.pos[who], to, sPath);
    sPathI = 0;
    sTipOn = FALSE;
    sPhase = PH_GO;
    sPhaseT = 0;
    sHudDirty |= HUD_BUTTON;
    RefreshMarks();
    TakeItem();
    if (sPathN) NextStep();
}

/***********************************************************************
 *              Vorraete, Regenwurm
 ***********************************************************************/

/* Fehlende Vorraete auf das Feld fallen lassen */
static void
Plant(void)
{
    word i, n = 0;
    byte c;

    for (i = 0; i <= NUM_CELLS; i++) if (sGame.bd.it[i]) n++;
    sGrowN = 0;
    for (; n < NUM_FOOD; n++) {
        c = FreeCell(&sGame.bd, sGame.pos);
        if (c == NO_CELL) break;
        sGame.bd.it[c] = Rnd(9) ? (byte) (1 + Rnd(NUM_ITEMS - 1)) : IT_GOLD;
        growC[sGrowN] = c;
        growZ[sGrowN] = Z(60);
        sGrowN++;
    }
    sGrowT = 0;
    sPhase = PH_GROW;
    sPhaseT = 0;
}

/* Ein Stueck fuer den Wurm suchen, auf dem niemand steht. RUECKGABE:
 * FALSE = keins gefunden */
static Boolean
StartWorm(void)
{
    word tries, i;
    byte c;

    for (tries = 0; tries < 60; tries++) {
        c = (byte) Rnd(NUM_CELLS);
        if (sGame.bd.m[c] == 15 || sGame.bd.it[c]) continue;
        for (i = 0; i < NUM_SEATS && sGame.pos[i] != c; i++) ;
        if (i < NUM_SEATS) continue;
        sWormC = c;
        sWormUp = 0;
        sWormTurn = 0;
        sPhase = PH_WORM;
        sPhaseT = 0;
        SetMsg(FALSE, StrWurm, FALSE);
        return TRUE;
    }
    return FALSE;
}

/* Ein Schritt des Regenwurms. RUECKGABE: TRUE = fertig */
static Boolean
StepWorm(void)
{
    word up, t = sPhaseT, turn = 0;
    static Box  b;

    CellBox(sWormC, &b);
    sFocusX = (b.l + b.r) / 2;
    sFocusY = (b.t + b.b) / 2;
    if (t == 2) Crumbs(sFocusX, sFocusY + Z(4), 7);
    up = (t < 3) ? 0 : (t < 7) ? 1 : (t < 11) ? 2 : 3;
    if (t == 20) {                              /* Schwung holen und drehen */
        sGame.bd.m[sWormC] = Turned(sGame.bd.m[sWormC], 1);
        Snd(SND_WORM);
        Crumbs(sFocusX, sFocusY, 5);
    }
    if (t >= 20 && t < 20 + WORM_TURN) turn = 20 + WORM_TURN - t;
    if (t >= 42) up = (t < 46) ? 2 : (t < 50) ? 1 : 0;
    if (turn != sWormTurn || t == 20) cellNew[sWormC] = TRUE;
    sWormTurn = turn;
    if (up != sWormUp || t == 0) sWormNew = TRUE;
    sWormUp = (byte) up;
    if (t < 51) return FALSE;
    sWormUp = 0;
    sWormNew = TRUE;
    return TRUE;
}

/***********************************************************************
 *              Ende eines Zuges
 ***********************************************************************/

static void
GameOver(void)
{
    byte who = sGame.turn, i;
    Boolean man = FALSE;

    sMode = M_OVER;
    sEndT = 0;
    sWinner = who;
    sGame.running = FALSE;
    sGame.wins[who]++;
    SetMsg(TRUE, StrGewinnt, TRUE);
    figs[who].moved = TRUE;             /* der Ring darunter verschwindet */
    for (i = 0; i < NUM_SEATS; i++) {
        animals[i].card = TRUE;
        if (sGame.kind[i] == PL_HUMAN) man = TRUE;
        if (i == who) SetMood(i, MD_CHEER, 0);
        else SetMood(i, MD_SAD, 110);
    }
    Say(who, StrHurra, 80);
    Confetti(NUM_BITS);
    Snd(sGame.kind[who] == PL_COMP && man ? SND_LOSE : SND_WIN);
    RefreshMarks();
}

/* sGame.turn ist jetzt dran */
static void
BeginTurn(void)
{
    word i;

    sPhase = PH_IDLE;
    sPhaseT = 0;
    Forget();
    sHot = NO_LINE;
    sCurLine = NO_LINE;
    sCursor = NO_CELL;
    for (i = 0; i < NUM_SEATS; i++) {
        animals[i].card = TRUE;
        figs[i].moved = TRUE;           /* der Ring darunter wechselt */
        if (animals[i].mood == MD_THINK) SetMood((byte) i, MD_NONE, 0);
    }
    sSave = sGame;
    SetMsg(TRUE, sGame.kind[sGame.turn] == PL_COMP ? StrDenkt : StrSchieb, FALSE);
    RefreshMarks();
}

static void
NextTurn(void)
{
    byte old = sGame.turn;

    do {
        sGame.turn = (sGame.turn + 1) % NUM_SEATS;
    } while (sGame.kind[sGame.turn] == PL_NONE && sGame.turn != old);
    if (sGame.turn <= old) sGame.round++;
    BeginTurn();
}

/* Ist nach diesem Zug die Runde zu Ende? */
static Boolean
LastOfRound(void)
{
    word i;

    for (i = sGame.turn + 1; i < NUM_SEATS; i++) {
        if (sGame.kind[i] != PL_NONE) return FALSE;
    }
    return TRUE;
}

/***********************************************************************
 *              Spielbeginn
 ***********************************************************************/

/* Feld und Tiere so, wie das Spiel anfaengt. Mitspieler und Ziel stehen
 * schon in sGame. */
static void
SetupBoard(void)
{
    static const byte home[NUM_SEATS] = { 0, COLS - 1, NUM_CELLS - COLS, NUM_CELLS - 1 };
    word i;

    MakeBoard(&sGame.bd);
    for (i = 0; i < NUM_SEATS; i++) {
        sGame.pos[i] = (sGame.kind[i] == PL_NONE) ? NO_CELL : home[i];
        sGame.score[i] = 0;
        figs[i].anim = FA_NONE;
        figs[i].left = i & 1;
        figs[i].moved = TRUE;
    }
    sGame.ban = NO_LINE;
    sGame.round = 1;
    sGame.turn = 0;
    while (sGame.kind[sGame.turn] == PL_NONE) sGame.turn++;
    sLine = NO_LINE;
    sPeek = NO_LINE;
    sWormC = NO_CELL;
    sGrowN = 0;
    tile.on = FALSE;
    sTrayIn = TRUE;
    sSpin = 0;
}

static void
NewGame(void)
{
    word i;

    for (i = 0; i < NUM_LOOT; i++) loot[i].on = FALSE;
    SetupBoard();
    Forget();
    sGame.version = GAME_VERSION;
    sGame.running = TRUE;
    sGame.fresh = TRUE;
    sMode = M_GAME;
    sPhase = PH_POP;
    sPhaseT = 0;
    for (i = 0; i < NUM_CELLS; i++) cellPop[i] = 0;
    for (i = 0; i < NUM_SEATS; i++) SetMood((byte) i, MD_HAPPY, 60);
    if (sLaidW) Layout();
    for (i = 0; i < NUM_SEATS; i++) figs[i].vis = FALSE;
    SetPanel(PN_NONE);
    SetMsg(FALSE, StrLos, FALSE);
    RefreshMarks();
}

/* Gesichertes Spiel fortsetzen. RUECKGABE: FALSE = keins da oder kaputt */
static Boolean
ResumeGame(void)
{
    word i, n = 0;

    if (!sGame.running || sGame.turn >= NUM_SEATS) return FALSE;
    for (i = 0; i < NUM_SEATS; i++) {
        if (sGame.kind[i] == PL_NONE) sGame.pos[i] = NO_CELL;
        else if (sGame.pos[i] >= NUM_CELLS) return FALSE;
        else n++;
    }
    for (i = 0; i <= NUM_CELLS; i++) {
        if (sGame.bd.m[i] > 15 || sGame.bd.it[i] > NUM_ITEMS) return FALSE;
    }
    if (n < 2 || sGame.kind[sGame.turn] == PL_NONE) return FALSE;
    for (i = 0; i < NUM_CELLS; i++) cellPop[i] = POP_DONE;
    sMode = M_GAME;
    sPanel = PN_NONE;
    sGame.fresh = FALSE;
    BeginTurn();
    return TRUE;
}

/***********************************************************************
 *              Step
 ***********************************************************************
 * ZWECK:       Alles 1/30 Sekunde weiter bewegen und den Spielablauf
 *              vorantreiben.
 ***********************************************************************/

/* Der Computer (oder ein Tipp) in PH_IDLE */
static void
StepIdle(void)
{
    byte who = sGame.turn;

    if (sPanel) return;
    if (sGame.kind[who] != PL_COMP) {
        if (sTipWait && sHave) {                /* der Tipp ist fertig */
            sTipWait = FALSE;
            sHave = FALSE;
            sTip = sAnswer;
            sTipOn = TRUE;
            while (sTip.turns) {
                sTip.turns--;
                TurnSpare();
            }
            Say(who, StrDaRein, 60);
            Snd(SND_TIP);
            RefreshMarks();
        }
        return;
    }
    if (sPhaseT == 4 && !sAsked) {
        sAsked = TRUE;
        SetMood(who, MD_THINK, 60000U);
        AskComputer(sGame.level);
    }
    if (sPhaseT == 40) Say(who, StrHmm, 50);
    if (!sHave || sPhaseT < Steps(24) || sSpin) return;
    if (sAnswer.turns) {                        /* sichtbar drehen */
        sAnswer.turns--;
        TurnSpare();
        return;
    }
    if (animals[who].mood == MD_THINK) SetMood(who, MD_NONE, 0);
    StartPush(sAnswer.line);
}

/* Der Weg ist zu Ende oder geht weiter */
static void
StepGo(void)
{
    if (FigsMoving()) return;
    if (sPathI) TakeItem();
    if (sPathI < sPathN) {
        NextStep();
        return;
    }
    PlaceFigs();
    sPhase = PH_WAIT;
    sPhaseT = 0;
}

static void
Step(void)
{
    word  i, t;
    byte  who = sGame.turn;
    sword x, y;
    static Box   b;

    if (sQuiet) sQuiet--;
    sClock++;
    sPulse = (byte) ((sClock >> 3) & 3);
    if (sPulse == 3) sPulse = 1;                /* 0 1 2 1 0 1 ... */
    sBob = (byte) (sClock >> 2);
    for (i = 0; i < NUM_SEATS; i++) StepFig(i);
    StepTile();
    StepLoot();
    StepBits();
    if (sSpin) {
        sSpin--;
        sTrayNew = TRUE;
    }
    if (sOpts & OPT_GUESTS) StepFly();
    if (sBubText && !--sBubT) Hush();

    if (sPhase == PH_GO || sPhase == PH_JUMP) { /* alle schauen dem Tier nach */
        sFocusX = PIX(figs[who].x);
        sFocusY = PIX(figs[who].y);
    }
    for (i = 0; i < NUM_SEATS; i++) StepAnimal(&animals[i]);

    if (sMode == M_OVER) {
        sEndT++;
        if (sEndT < 400 && sEndT % 40 == 0) MoveFig(sWinner, FA_HOP, 16);
        if (sEndT == 60) Confetti(NUM_BITS);
        if (sEndT == OVER_T && sPanel != PN_SETUP) SetPanel(PN_OVER);
        return;
    }
    if (sMode != M_GAME) return;

    if (sPhaseT < 60000U) sPhaseT++;
    switch (sPhase) {
    case PH_POP:                                /* wie eine Welle von der Ecke */
        t = sPhaseT;
        for (i = 0; i < NUM_CELLS; i++) {
            x = (sword) t - (sword) (i % COLS + i / COLS) * 2 - 4;
            if (x < 0 || cellPop[i] >= POP_DONE) continue;
            cellPop[i] = (x > POP_DONE) ? POP_DONE : (sbyte) x;
            cellNew[i] = TRUE;
            if (cellPop[i] == POP_DONE && !(i % 5)) SndSoft(SND_STEP0 + (i & 1));
        }
        if (t < (COLS + ROWS) * 2 + POP_DONE + 4) break;
        PlaceFigs();
        for (i = 0; i < NUM_SEATS; i++) {       /* die Tiere tauchen auf */
            if (!figs[i].vis) continue;
            MoveFig(i, FA_HOP, 16);
            Crumbs(PIX(figs[i].x), PIX(figs[i].y), 5);
        }
        Plant();
        break;

    case PH_IDLE:
        StepIdle();
        break;

    case PH_FETCH:
        if (tile.on) break;
        sLine = sPush;
        sShift = 0;
        sPhase = PH_SHIFT;
        sPhaseT = 0;
        sLineNew = sLine + 1;
        Snd(SND_PUSH);
        break;

    case PH_SHIFT:
        t = Steps(24);
        if (sPhaseT >= t) {
            EndShift();
            break;
        }
        sShift = Mul14(cell, Smooth((word) ((dword) sPhaseT * EINS / t)));
        sLineNew = sLine + 1;
        CarryFigs(sShift);
        if (!(sPhaseT & 7)) {                   /* es broeckelt */
            LineBox(sLine, &b);
            Crumbs(b.l + (sword) Rnd(b.r - b.l), b.t + (sword) Rnd(b.b - b.t), 2);
        }
        break;

    case PH_JUMP:
        if (tile.on || FigsMoving()) break;
        PlaceFigs();
        Reach(&sGame.bd, sGame.pos[who], sPrev, sOrder);
        sPhase = PH_PICK;
        sPhaseT = 0;
        if (sGame.kind[who] == PL_HUMAN) SetMsg(TRUE, StrLauf, FALSE);
        RefreshMarks();
        break;

    case PH_PICK:
        if (sGame.kind[who] == PL_COMP && sPhaseT >= Steps(8) && !sPanel) {
            StartWalk(sPrev[sAnswer.to] == NO_CELL ? sGame.pos[who] : sAnswer.to);
        }
        break;

    case PH_GO:
        StepGo();
        break;

    case PH_WAIT:
        if (LootFlying()) break;
        if (sGame.score[who] >= sGame.goal) GameOver();
        else if (!(sGame.worm && LastOfRound() && StartWorm())) Plant();
        break;

    case PH_WORM:
        if (!StepWorm()) break;
        sWormC = NO_CELL;
        Plant();
        break;

    case PH_GROW:
        sGrowT++;
        for (i = 0; i < sGrowN; i++) {          /* einer nach dem anderen */
            x = (sword) sGrowT - (sword) i * 5;
            if (x < 0) continue;
            t = Steps(20);
            y = growZ[i];
            growZ[i] = ((word) x >= t) ? 0 :
                       Mul14(Z(60), Fall((word) ((dword) (word) x * EINS / t)));
            if ((word) x == t * 6 / 10) SndSoft(SND_STEP0 + (i & 1));
            if (y && !growZ[i] && (word) x >= t) {
                CellBox(growC[i], &b);
                Sparkle(FIX((b.l + b.r) / 2), FIX((b.t + b.b) / 2), 3);
            }
        }
        if (sGrowT < (sGrowN ? sGrowN * 5 + Steps(20) : 1) || FigsMoving()) break;
        sGrowN = 0;
        if (sGame.fresh) {                      /* das Spiel faengt an */
            sGame.fresh = FALSE;
            BeginTurn();
            Say(who, StrIchFang, 50);
        } else NextTurn();
        break;
    }
    /* Das freie Stueck ist wieder im Kasten */
    if (!tile.on && !sTrayIn && sPhase != PH_FETCH && sPhase != PH_SHIFT) {
        sTrayIn = TRUE;
        sTrayNew = TRUE;
    }
}

/***********************************************************************
 *              Eingaben, von Maus und Tastatur
 ***********************************************************************/

/* Erdstueck unter dem Punkt x, y */
static byte
CellAt(sword x, sword y)
{
    if (x < brdX || y < brdY || x >= brdX + COLS * cell || y >= brdY + ROWS * cell) {
        return NO_CELL;
    }
    return (byte) ((y - brdY) / cell * COLS + (x - brdX) / cell);
}

/* Reihe, deren Pfeil dort liegt; der ganze Rand davor zaehlt */
static byte
LineAt(sword x, sword y)
{
    sword rim = Z(RIM + 2);
    sword c = x - brdX, r = y - brdY, w = COLS * cell, h = ROWS * cell;

    if (c >= 0 && c < w) {
        if (r < 0 && r >= -rim) return (byte) (c / cell);
        if (r >= h && r < h + rim) return (byte) (LN_UP + c / cell);
    }
    if (r >= 0 && r < h) {
        if (c < 0 && c >= -rim) return (byte) (LN_RIGHT + r / cell);
        if (c >= w && c < w + rim) return (byte) (LN_LEFT + r / cell);
    }
    return NO_LINE;
}

/* Das geht nicht: sagen, warum */
static void
Refuse(const char *why)
{
    Say(sGame.turn, why, 50);
    Snd(SND_NO);
}

/* Reihe ln schieben, wenn ein Mensch das jetzt darf */
static void
TryPush(byte ln)
{
    if (!HumanTurn(PH_IDLE)) return;
    if (ln == sGame.ban) Refuse(StrGesperrt);
    else {
        Forget();
        StartPush(ln);
    }
}

/* Zum Stueck c laufen, wenn ein Mensch das jetzt darf */
static void
TryWalk(byte c)
{
    if (!HumanTurn(PH_PICK)) return;
    if (sPrev[c] == NO_CELL) {
        Refuse(StrKeinWeg);
        MoveFig(sGame.turn, FA_HOP, 10);
        return;
    }
    StartWalk(c);
}

/* Drehen; wer einen Tipp bekam und doch dreht, will es selbst wissen */
static void
TryTurn(void)
{
    if (!HumanTurn(PH_IDLE)) return;
    sTipOn = FALSE;
    TurnSpare();
    RefreshMarks();
}

static void
TryStay(void)
{
    if (HumanTurn(PH_PICK)) TryWalk(sGame.pos[sGame.turn]);
}

static void
TryTip(void)
{
    byte who = sGame.turn;
    word need = sGame.goal - sGame.score[who];

    if (HumanTurn(PH_IDLE) && !sTipWait) {
        Forget();
        sTipWait = TRUE;
        SetMood(who, MD_THINK, 40);
        AskComputer(TIP_LEVEL);
        RefreshMarks();
    } else if (HumanTurn(PH_PICK)) {            /* geht sofort */
        BestWalk(&sGame.bd, sGame.pos[who], need, &sTip.to);
        sTipOn = TRUE;
        Snd(SND_TIP);
        RefreshMarks();
    }
}

/***********************************************************************
 *              MoveCursor
 ***********************************************************************
 * ZWECK:       Auswahl mit den Pfeiltasten: beim Schieben rund um das Feld
 *              von Pfeil zu Pfeil, beim Laufen von Stueck zu Stueck.
 * PARAMETER:   dx, dy   Richtung der Taste, -1 .. 1
 ***********************************************************************/
static void
MoveCursor(sword dx, sword dy)
{
    word n;
    sword x, y;

    if (HumanTurn(PH_IDLE)) {
        /* Nummer im Uhrzeigersinn: oben 0-7, rechts 8-14, unten 15-22,
         * links 23-29 */
        if (sCurLine == NO_LINE) n = 0;
        else {
            n = (sCurLine < LN_UP) ? sCurLine : (sCurLine < LN_RIGHT) ? 22 - (sCurLine - LN_UP) :
                (sCurLine < LN_LEFT) ? 29 - (sCurLine - LN_RIGHT) : sCurLine - LN_LEFT + 8;
            /* rechts herum: oben mit Rechts, rechts mit Runter, ... */
            x = (n < 8) ? dx : (n < 15) ? dy : (n < 23) ? -dx : -dy;
            if (!x) {                   /* zum Feld hin geht es um die Ecke */
                x = (n < 8) ? dy : (n < 15) ? -dx : (n < 23) ? -dy : dx;
                if (x < 0) x = -1;
            }
            n = (n + NUM_LINES + x) % NUM_LINES;
        }
        sCurLine = (byte) ((n < 8) ? n : (n < 15) ? n - 8 + LN_LEFT :
                           (n < 23) ? 22 - n + LN_UP : 29 - n + LN_RIGHT);
        sHot = sCurLine;
    } else if (HumanTurn(PH_PICK)) {
        if (sCursor == NO_CELL) sCursor = sGame.pos[sGame.turn];
        x = sCursor % COLS + dx;
        y = sCursor / COLS + dy;
        if (x >= 0 && x < COLS && y >= 0 && y < ROWS) sCursor = (byte) (y * COLS + x);
    }
    RefreshMarks();
}

/* Eingabetaste */
static void
PressEnter(void)
{
    if (sPanel) NewGame();
    else if (sPhase == PH_IDLE && sCurLine != NO_LINE) TryPush(sCurLine);
    else if (sPhase == PH_IDLE && sTipOn) TryPush(sTip.line);
    else if (sPhase == PH_PICK && sCursor != NO_CELL) TryWalk(sCursor);
    else if (sPhase == PH_PICK && sTipOn) TryWalk(sTip.to);
}

/* Maustaste gedrueckt */
static void
ClickAt(sword x, sword y)
{
    word i;
    byte c;
    static Box t;
    const Box *b;

    sCurLine = NO_LINE;
    sCursor = NO_CELL;
    for (i = BTN_TURN; i <= BTN_TIP; i++) {
        b = &solid[i];
        if (x < b->l || x >= b->r || y < b->t || y >= b->b) continue;
        if (HumanTurn(PH_IDLE) || HumanTurn(PH_PICK)) {
            sBtnDown = i + 1;
            sHudDirty |= HUD_BUTTON;
        }
        if (sBtnDown || !sPanel) return;
    }
    if (sPanel == PN_SETUP) {
        SetupClick(x, y);
        return;
    }
    if (sPanel) {
        NewGame();
        return;
    }
    TrayBox(&t);
    if (x >= t.l && x < t.r && y >= t.t && y < t.b) {
        TryTurn();
        return;
    }
    for (i = 0; i < NUM_SEATS; i++) {           /* ein Tier streicheln */
        if (sGame.kind[i] != PL_NONE && x > animals[i].x - Z(30) &&
            x < animals[i].x + Z(30) && y > animals[i].y - Z(62) && y < animals[i].y) {
            SetMood((byte) i, MD_CHEER, 32);
            if (!sBubText) Say((byte) i, StrHihi, 35);
            return;
        }
    }
    c = LineAt(x, y);
    if (c != NO_LINE) {
        if (HumanTurn(PH_PICK)) Refuse(StrLaufErst);
        else TryPush(c);
        return;
    }
    c = CellAt(x, y);
    if (c == NO_CELL) return;
    if (HumanTurn(PH_IDLE)) Refuse(StrSchiebErst);
    else TryWalk(c);
}

/* Zeiger bewegt: Pfeil darunter hervorheben */
static void
PointAt(sword x, sword y)
{
    byte ln;

    if (sPhase != PH_GO && sPhase != PH_JUMP && sPhase != PH_WORM) {
        sFocusX = x;
        sFocusY = y;
    }
    if (!HumanTurn(PH_IDLE)) return;
    ln = LineAt(x, y);
    if (ln == sHot || (ln == NO_LINE && sCurLine != NO_LINE)) return;
    sCurLine = NO_LINE;
    sHot = ln;
    RefreshMarks();
}

/* ... und losgelassen */
static void
ReleaseAt(sword x, sword y)
{
    const Box *b;
    word  n = sBtnDown;

    if (!sBtnDown) return;              /* Knopf: wirkt erst jetzt */
    b = &solid[n - 1];
    sBtnDown = 0;
    sHudDirty |= HUD_BUTTON;
    if (x < b->l || x >= b->r || y < b->t || y >= b->b) return;
    if (n == BTN_TIP + 1) TryTip();
    else if (sPhase == PH_PICK) TryStay();
    else TryTurn();
}
