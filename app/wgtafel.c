/***********************************************************************
 *
 *  PROJEKT:   Wuehlgaenge 1.0.1 fuer GeoWorks 1.*
 *  DATEI:     wgtafel.c  -  Leiste, Knoepfe, Schilder und Tafel
 *
 *  Alles mit Schrift zeichnet GEOS direkt. Die Leiste oben sagt, wer am
 *  Zug ist; die Tafel liegt ueber dem Feld: Titel und Spielende.
 *
 ***********************************************************************/


/***********************************************************************
 *              Farben
 ***********************************************************************/

/* Farbnamen: Index in colTab */
#define CL_BLACK    0
#define CL_WHITE    1
#define CL_BAR      2           /* GEOS-Grau */
#define CL_BARD     3           /* Schattenkante */
#define CL_TITLE    4           /* Kopfzeilen */
#define CL_ACCENT   5           /* hervorgehobener Text */
#define CL_BROWN    6           /* Schrift auf Holz */
#define CL_CREAM    7           /* ... und auf dunklem Holz */
#define CL_EDIT     8           /* Zeile, in der getippt wird */
#define NUM_CL      9

static const byte colTab[NUM_CL] = {
    C_BLACK, C_WHITE, C_LIGHT_GRAY, C_DARK_GRAY, C_BLUE, C_RED, C_BLACK, C_YELLOW, C_YELLOW
};

static void
TextColor(word c)
{
    KTextColor(colTab[c]);
}
static void
Fill(word c, sword l, sword t, sword r, sword b)
{
    if (l >= r || t >= b) return;
    KAreaColor(colTab[c]);
    KFillRect(l, t, r - 1, b - 1);      /* GeoWorks 1 zaehlt den Rand mit */
}

/***********************************************************************
 *              Text
 ***********************************************************************/

static char  tBuf[100];                  /* hier werden Texte zusammengesetzt */
static word  tLen;

static void
TNew(void)
{
    tLen = 0;
    tBuf[0] = 0;
}

/* Text anhaengen */
static void
TStr(const char *s)
{
    while (*s && tLen < sizeof(tBuf) - 1) tBuf[tLen++] = *s++;
    tBuf[tLen] = 0;
}

/* Zahl anhaengen */
static void
TNum(word v)
{
    static char d[6];
    word n = 5;

    d[5] = 0;
    do {
        d[--n] = (char) ('0' + v % 10);
        v /= 10;
    } while (v);
    TStr(d + n);
}

/***********************************************************************
 *              Font
 ***********************************************************************
 * ZWECK:       Schrift Berkeley einstellen; sie waechst mit dem Fenster.
 * PARAMETER:   size    Punktgroesse beim Massstab 8/8
 * HINWEIS:     Berkeley gibt es nur fertig gezeichnet mit 10, 12, 14 und 18
 *              Punkt. Die Breiten der Zeichen stehen in berkwidth.inc.
 *              fontDy rueckt den Text in die Mitte seiner Zeile.
 ***********************************************************************/
static const byte *fontW;               /* Breiten der Zeichen ab ' ' */
static sword       fontDy;

static void
Font(word size)
{
    static const byte *const widths[4] = { bw10, bw12, bw14, bw18 };
    static const byte points[4] = { 10, 12, 14, 18 };
    word n, want = Z(size);

    for (n = 3; n && points[n] > want; n--) ;   /* groesste, die passt */
    fontW = widths[n];
    fontDy = ((sword) want - (sword) points[n]) / 2;
    KSetFont(points[n]);
}

/* Breite von tBuf */
static sword
TWidth(void)
{
    word i, w = 0;

    for (i = 0; i < tLen; i++) w += fontW[(byte) tBuf[i] - ' '];
    return (sword) w;
}

/* tBuf zeichnen: ab x, um x zentriert oder bis x */
#define AT_LEFT     0
#define AT_MID      1
#define AT_RIGHT    2
static void
TDraw(word how, sword x, sword y)
{
    sword w = TWidth();

    if (how == AT_MID) x -= w / 2;
    if (how == AT_RIGHT) x -= w;
    if (tLen) KDrawText(x, y + fontDy, tBuf, tLen);
}

/* tBuf kuerzen, bis er in die Breite passt; vorher kleiner schreiben */
static void
TFit(sword width, word size)
{
    while (size > 5 && TWidth() > width) Font(--size);
    while (tLen > 1 && TWidth() > width) tBuf[--tLen] = 0;
}

/* Einen Text zeichnen */
static void
TLine(word how, sword x, sword y, word col, const char *text)
{
    TextColor(col);
    TNew();
    TStr(text);
    TDraw(how, x, y);
}

/***********************************************************************
 *              Leiste oben und Knoepfe
 ***********************************************************************/

/* Kasten mit Kante wie die GEOS-Bedienelemente: raised = erhaben,
 * sonst eingelassen; fill = Farbe innen */
static void
Bevel(sword l, sword t, sword r, sword b, Boolean raised, word fill)
{
    Fill(raised ? CL_WHITE : CL_BARD, l, t, r, b);
    Fill(raised ? CL_BARD : CL_WHITE, l + 1, t + 1, r, b);
    Fill(fill, l + 1, t + 1, r - 1, b - 1);
}

static void
PaintButton(word n)
{
    const Box *b = &solid[n];
    Boolean can = HumanTurn(PH_IDLE) || HumanTurn(PH_PICK);
    const char *   text = (n == BTN_TIP) ? StrTipp : HumanTurn(PH_PICK) ? StrBleiben : StrDrehen;
    sword   x = (b->l + b->r) / 2, y = (b->t + b->b) / 2 - Z(6);
    sword   i = (sBtnDown == n + 1) ? 1 : 0;

    Fill(CL_BLACK, b->l, b->t, b->r, b->b);
    Bevel(b->l + 1, b->t + 1, b->r - 1, b->b - 1, !i, CL_BAR);
    Font(10);
    if (!can) TLine(AT_MID, x + 1, y + 1, CL_WHITE, text);  /* nicht waehlbar */
    TLine(AT_MID, x + i, y + i, can ? CL_BLACK : CL_BARD, text);
}

/* Teile von HUD_... neu zeichnen */
static void
PaintHud(word parts)
{
    sword x = W - Z(8);

    if (parts & HUD_MSG) {
        Fill(CL_BAR, 0, 0, W, hudH - 1);
        Fill(CL_WHITE, 0, 0, W, 1);
        Fill(CL_BLACK, 0, hudH - 1, W, hudH);
        Font(12);
        if (sMode != M_TITLE) {                 /* rechts das Ziel */
            TNew();
            TStr(StrZiel);
            TNum(sGame.goal);
            TextColor(CL_TITLE);
            TDraw(AT_RIGHT, x, Z(3));
            x -= Z(60);
        }
        TNew();
        if (sNoteT) {                           /* kurzer Hinweis */
            TStr(sNote);
            TextColor(CL_TITLE);
        } else {
            if (sMsgName) TStr(sGame.name[sGame.turn]);
            TStr(sMsg);
            TextColor(sMsgLoud ? CL_ACCENT : CL_BLACK);
        }
        TFit(x - Z(10), 12);
        TDraw(AT_LEFT, Z(8), Z(3));
    }
    if (parts & HUD_BUTTON) {
        PaintButton(BTN_TURN);
        PaintButton(BTN_TIP);
    }
}

/***********************************************************************
 *              Schilder und Sprechblase beschriften
 ***********************************************************************/

/* where = nur, was dieses Rechteck beruehrt; NULL = alles */
static void
PaintSigns(const Box *where)
{
    word       i;
    const Box *s;

    for (i = 0; i < NUM_SEATS; i++) {
        s = &signs[i];
        if (sGame.kind[i] == PL_NONE) continue;
        if (where && !OVERLAP(where->l, where->t, where->r, where->b,
                              s->l, s->t, s->r, s->b + Z(21))) continue;
        Font(10);
        TNew();
        TStr(sGame.name[i]);
        TFit(s->r - s->l - Z(10), 10);
        TextColor(CL_BROWN);
        TDraw(AT_MID, (s->l + s->r) / 2 + Z(2), (s->t + s->b) / 2 - Z(6));
        Font(12);                         /* so viel ist gesammelt */
        TNew();
        TNum(sGame.score[i]);
        TStr(" / ");
        TNum(sGame.goal);
        TextColor(CL_CREAM);
        TDraw(AT_MID, (s->l + s->r) / 2, s->b + Z(4));
    }
    if (!sBubText) return;
    if (where && !OVERLAP(where->l, where->t, where->r, where->b,
                          bubL, bubT, bubR, bubB)) return;
    Font(10);
    TNew();
    TStr(sBubText);
    TFit(bubR - bubL - Z(6), 10);
    TextColor(CL_BLACK);
    TDraw(AT_MID, (bubL + bubR) / 2, (bubT + bubB) / 2 - Z(6));
}

/***********************************************************************
 *              Tafel: Titel und Spielende
 ***********************************************************************/

/* Grundplatte wie ein GEOS-Dialog: erhabene graue Flaeche mit Kopfzeile */
static void
PanelFrame(const char *head)
{
    const Box *p = &solid[SOLID_PANEL];

    Fill(CL_BLACK, p->l, p->t, p->r, p->b);
    Bevel(p->l + 1, p->t + 1, p->r - 1, p->b - 1, TRUE, CL_BAR);
    Bevel(p->l + 5, p->t + 5, p->r - 5, p->b - 5, FALSE, CL_BAR);
    Fill(CL_TITLE, p->l + 6, p->t + 6, p->r - 6, p->t + Z(25));
    Font(12);
    TLine(AT_MID, (p->l + p->r) / 2, p->t + Z(9), CL_WHITE, head);
}

static void
PaintPanel(void)
{
    const Box *p = &solid[SOLID_PANEL];
    sword mid = (p->l + p->r) / 2, y = p->t + Z(32);
    word  i;

    if (sPanel == PN_SETUP) {
        PaintSetup();
        return;
    }
    if (sPanel == PN_TITLE) {
        PanelFrame(StrWillkommen);
        Font(18);
        TLine(AT_MID, mid + 1, y + 1, CL_WHITE, StrName);
        TLine(AT_MID, mid, y, CL_TITLE, StrName);
        Font(10);
        TLine(AT_MID, mid, y + Z(24), CL_BLACK, StrTitel1);
        TLine(AT_MID, mid, y + Z(37), CL_BLACK, StrTitel2);
        Font(10);
        TLine(AT_MID, mid, y + Z(56), CL_ACCENT, StrTitel3);
        return;
    }
    /* Spielende: wer hat gewonnen, wie steht es insgesamt? */
    PanelFrame(StrEnde);
    Font(14);
    TNew();
    TStr(sGame.name[sWinner]);
    TStr(StrGewinnt);
    TFit(p->r - p->l - Z(24), 14);
    TextColor(CL_ACCENT);
    TDraw(AT_MID, mid, y);
    Font(10);
    TNew();
    TStr(StrSiege);
    for (i = 0; i < NUM_SEATS; i++) {
        if (sGame.kind[i] == PL_NONE) continue;
        TStr(" ");
        TStr(sGame.name[i]);
        TStr(" ");
        TNum(sGame.wins[i]);
    }
    TFit(p->r - p->l - Z(20), 10);
    TextColor(CL_BLACK);
    TDraw(AT_MID, mid, y + Z(30));
    Font(10);
    TLine(AT_MID, mid, y + Z(56), CL_ACCENT, StrNochmal);
}
