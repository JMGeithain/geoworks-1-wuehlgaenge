/***********************************************************************
 *
 *  PROJEKT:   Wuehlgaenge 1.0.1 fuer GeoWorks 1.*
 *  DATEI:     wgneu.c  -  die Tafel "Neues Spiel"
 *
 *  Vier Zeilen, je ein Name zum Eintippen und ein Knopf, der zwischen
 *  Mensch, Computer und fehlt wechselt; darunter Staerke, Ziel, Regenwurm
 *  und zwei Knoepfe. Das Programm zeichnet die Tafel selbst und wertet
 *  Klicks und Tasten selbst aus. Geaendert wird sEdit; erst SetupDone
 *  uebernimmt es.
 *
 ***********************************************************************/

typedef struct {
    char  name[NUM_SEATS][NAME_LEN + 1];
    byte  kind[NUM_SEATS];              /* PL_... */
    byte  level, goal, worm;
} Setup;
static Setup   sEdit;
static word    sEditRow;                /* in dieser Zeile wird getippt */
static Boolean sEditNew;                /* noch nichts: das erste Zeichen ersetzt
                                         * den alten Namen */

/* Alles, was sich anklicken laesst */
#define SU_NAME     0                   /* + Tier: Name */
#define SU_KIND     4                   /* + Tier: Mensch, Computer, fehlt */
#define SU_LEVEL    8                   /* Staerke des Computers */
#define SU_GOAL     9                   /* + Index in goalTab */
#define SU_WORM     12
#define SU_START    13
#define SU_CANCEL   14
#define NUM_SU      15

static const byte goalTab[3] = { 8, 12, 18 };
static const char *const levelName[NUM_LEVELS] = { StrLevel0, StrLevel1, StrLevel2, StrLevel3 };
static const char *const seatName[NUM_SEATS] = { StrSeat1, StrSeat2, StrSeat3, StrSeat4 };

/* Lage der Teile ab SU_LEVEL in der Tafel: links, oben, rechts */
static const word setupPos[NUM_SU - SU_LEVEL][3] = {
    { 92, 121, 276 },
    { 92, 143, 148 }, { 156, 143, 212 }, { 220, 143, 276 },
    { 92, 165, 276 },
    { 12, 189, 140 }, { 148, 189, 276 }
};

/* Rechteck von SU_... */
static void
SetupBox(word n, Box *b)
{
    const Box  *p = &solid[SOLID_PANEL];
    const word *q;

    if (n < SU_LEVEL) {
        b->t = p->t + Z(29) + (sword) (n & 3) * Z(22);
        b->l = p->l + Z(n < SU_KIND ? 26 : 164);
        b->r = p->l + Z(n < SU_KIND ? 158 : 276);
    } else {
        q = setupPos[n - SU_LEVEL];
        b->l = p->l + Z(q[0]);
        b->t = p->t + Z(q[1]);
        b->r = p->l + Z(q[2]);
    }
    b->b = b->t + Z(19);
}

/* Den Teil n der Tafel zeichnen */
static void
PaintSetupPart(word n)
{
    static Box b;
    sword   x, y;
    byte    kind;
    Boolean on;

    SetupBox(n, &b);
    x = (b.l + b.r) / 2;
    y = (b.t + b.b) / 2 - Z(7);
    Font(12);
    TNew();
    TextColor(CL_BLACK);
    if (n < SU_KIND) {                          /* Name, mit Schreibmarke */
        Bevel(b.l, b.t, b.r, b.b, FALSE, n == sEditRow ? CL_EDIT : CL_WHITE);
        if (sEdit.kind[n] == PL_NONE) TextColor(CL_BARD);
        TStr(sEdit.name[n]);
        TFit(b.r - b.l - Z(16), 12);
        if (n == sEditRow) TStr("_");
        TDraw(AT_LEFT, b.l + Z(5), y);
        return;
    }
    if (n >= SU_GOAL && n < SU_WORM) {          /* das gewaehlte Ziel: blau */
        on = (sEdit.goal == goalTab[n - SU_GOAL]);
        Bevel(b.l, b.t, b.r, b.b, !on, on ? CL_TITLE : CL_BAR);
        TNum(goalTab[n - SU_GOAL]);
        TextColor(on ? CL_WHITE : CL_BLACK);
        TDraw(AT_MID, x, y);
        return;
    }
    Bevel(b.l, b.t, b.r, b.b, TRUE, CL_BAR);
    if (n < SU_LEVEL) {
        kind = sEdit.kind[n - SU_KIND];
        TStr(kind == PL_HUMAN ? StrMensch : kind == PL_COMP ? StrComputer : StrFehlt);
        if (kind == PL_NONE) TextColor(CL_BARD);
    } else if (n == SU_LEVEL) TStr(levelName[sEdit.level]);
    else if (n == SU_WORM) TStr(sEdit.worm ? StrGraebt : StrSchlaeft);
    else {
        TStr(n == SU_START ? StrStart : StrAbbruch);
        if (n == SU_START) TextColor(CL_ACCENT);
    }
    TDraw(AT_MID, x, y);
}

/* Die ganze Tafel; ruft PaintPanel auf */
static void
PaintSetup(void)
{
    static Box b;
    static const char *const labels[3] = { StrStaerke, StrSammeln, StrWurmTxt };
    static const byte rows[3] = { SU_LEVEL, SU_GOAL, SU_WORM };
    word n;

    PanelFrame(StrNeu);
    for (n = 0; n < NUM_SEATS; n++) {           /* Farbe des Halstuchs */
        SetupBox(n, &b);
        Fill(CL_BLACK, b.l - Z(14), b.t + Z(3), b.l - Z(4), b.b - Z(3));
        KAreaColor(seatCol[n]);
        KFillRect(b.l - Z(14) + 1, b.t + Z(3) + 1, b.l - Z(4) - 2, b.b - Z(3) - 2);
    }
    Font(12);
    for (n = 0; n < 3; n++) {
        SetupBox(rows[n], &b);
        TLine(AT_LEFT, solid[SOLID_PANEL].l + Z(12), (b.t + b.b) / 2 - Z(7), CL_BLACK, labels[n]);
    }
    for (n = 0; n < NUM_SU; n++) PaintSetupPart(n);
}

/* Tafel zeigen, mit den letzten Einstellungen */
static void
AskNew(void)
{
    if (sPanel == PN_SETUP) return;
    memcpy(sEdit.name, sGame.name, sizeof(sEdit.name));
    memcpy(sEdit.kind, sGame.kind, NUM_SEATS);
    sEdit.level = sGame.level;
    sEdit.goal = sGame.goal;
    sEdit.worm = sGame.worm;
    sEditRow = 0;
    sEditNew = TRUE;
    SetPanel(PN_SETUP);
    RefreshMarks();
}

/* Abbrechen: zurueck zu dem, was vorher zu sehen war */
static void
SetupCancel(void)
{
    SetPanel(sMode == M_TITLE ? PN_TITLE :
             sMode == M_OVER && sEndT >= OVER_T ? PN_OVER : PN_NONE);
    RefreshMarks();
}

/***********************************************************************
 *              SetupDone
 ***********************************************************************
 * ZWECK:       "Los geht's!": Mitspieler uebernehmen, neues Spiel anfangen.
 * HINWEIS:     Ein leerer Name wird durch den des Tiers ersetzt. Heisst
 *              jemand anders, zaehlen die Siege von vorn. Spielt niemand
 *              oder nur einer mit, springt der Computer ein.
 ***********************************************************************/
static void
SetupDone(void)
{
    word i, n = 0;

    for (i = 0; i < NUM_SEATS; i++) {
        if (!sEdit.name[i][0]) strcpy(sEdit.name[i], seatName[i]);
        if (sEdit.kind[i] != PL_NONE) n++;
    }
    for (i = 0; i < NUM_SEATS && n < 2; i++) {
        if (sEdit.kind[i] != PL_NONE) continue;
        sEdit.kind[i] = PL_COMP;
        n++;
    }
    for (i = 0; i < NUM_SEATS; i++) {
        for (n = 0; sEdit.name[i][n] && sEdit.name[i][n] == sGame.name[i][n]; n++) ;
        if (sEdit.name[i][n] != sGame.name[i][n]) memset(sGame.wins, 0, sizeof(sGame.wins));
    }
    memcpy(sGame.name, sEdit.name, sizeof(sGame.name));
    memcpy(sGame.kind, sEdit.kind, NUM_SEATS);
    sGame.level = sEdit.level;
    sGame.goal = sEdit.goal;
    sGame.worm = sEdit.worm;
    NewGame();
}

/* Der Knopf der Zeile r wechselt weiter: Mensch, Computer, fehlt */
static void
NextKind(word r)
{
    byte *k = &sEdit.kind[r];

    *k = (*k == PL_HUMAN) ? PL_COMP : (*k == PL_COMP) ? PL_NONE : PL_HUMAN;
    sSetupDirty |= (1 << r) | (1 << (SU_KIND + r));
}

static void
SetEditRow(word r)
{
    sSetupDirty |= (1 << sEditRow) | (1 << r);
    sEditRow = r;
    sEditNew = TRUE;
}

static void
SetupClick(sword x, sword y)
{
    static Box b;
    word n;

    for (n = 0; n < NUM_SU; n++) {
        SetupBox(n, &b);
        if (x >= b.l && x < b.r && y >= b.t && y < b.b) break;
    }
    if (n < SU_KIND) SetEditRow(n);
    else if (n < SU_LEVEL) {
        SetEditRow(n - SU_KIND);
        NextKind(n - SU_KIND);
    } else if (n == SU_LEVEL) {
        sEdit.level = (byte) ((sEdit.level + 1) % NUM_LEVELS);
        sSetupDirty |= 1 << SU_LEVEL;
    } else if (n < SU_WORM) {
        sEdit.goal = goalTab[n - SU_GOAL];
        sSetupDirty |= 7 << SU_GOAL;
    } else if (n == SU_WORM) {
        sEdit.worm = !sEdit.worm;
        sSetupDirty |= 1 << SU_WORM;
    } else if (n == SU_START) SetupDone();
    else if (n == SU_CANCEL) SetupCancel();
}

/* Taste, solange die Tafel steht. RUECKGABE: TRUE = verbraucht */
static Boolean
SetupKey(word key)
{
    char *s = sEdit.name[sEditRow];
    word  n;

    for (n = 0; s[n]; n++) ;
    switch (key) {
    case KEY_ENTER:     SetupDone(); return TRUE;
    case KEY_ESC:       SetupCancel(); return TRUE;
    case KEY_UP:        SetEditRow((sEditRow + NUM_SEATS - 1) % NUM_SEATS); return TRUE;
    case KEY_TAB:
    case KEY_DOWN:      SetEditRow((sEditRow + 1) % NUM_SEATS); return TRUE;
    case KEY_LEFT:
    case KEY_RIGHT:     NextKind(sEditRow); return TRUE;
    case KEY_BACK:
        if (n) s[n - 1] = 0;
        break;
    default:
        if (key < ' ' || key > 0xff || key == 0x7f) return FALSE;
        if (sEditNew) n = 0;
        if (n < NAME_LEN) {
            s[n] = (char) key;
            s[n + 1] = 0;
        }
    }
    sEditNew = FALSE;
    sSetupDirty |= 1 << sEditRow;
    return TRUE;
}
