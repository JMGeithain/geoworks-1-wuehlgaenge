/***********************************************************************
 *
 *  PROJEKT:   Wuehlgaenge 1.0.1 fuer GeoWorks 1.*
 *  DATEI:     wuehl.c  -  Hauptdatei: Zustand, Eingaben, Spielstand
 *
 *  Ein Schiebespiel unter der Erde: Maulwurf, Hamster, Kaninchen und
 *  Dachs sammeln Vorraete fuer den Winter. Wer dran ist, schiebt ein
 *  Erdstueck in eine Reihe, dadurch aendern sich die Gaenge, und laeuft
 *  dann los. Jedes Tier spielt ein Mensch oder der Computer.
 *
 *  SPDX-License-Identifier: Apache-2.0
 *  2026 (c) Johannes Moeller, Syhra
 *
 ***********************************************************************/

/* So liest sich das Programm:
 *   wuehl.c       diese Datei: Konstanten, Texte, globaler Zustand, ganz
 *                 unten alles, was geruest.nasm aufruft (Game...)
 *   wglogik.c     der Spielablauf: schieben, laufen, sammeln
 *   wgbeweg.c     alles, was sich bewegt: Tiere, Erdstueck, Konfetti
 *   wgregel.c     die Spielregeln und der Computergegner
 *   wgbild.c      Wiese, Gaenge, Tiere und was sich geaendert hat
 *   wgtafel.c     Leiste, Knoepfe, Schilder und Tafel
 *   wgneu.c       die Tafel "Neues Spiel"
 *   wgmal.c       Bilder im Speicher zusammensetzen
 *   wgton.c       die Klaenge
 *   geruest.nasm  die Verbindung zu GEOS: Nachrichten, Kernelaufrufe,
 *                 Info-Dialog; dazu geos.h
 *   bilder.*      alle Bilder (erzeugt, nicht lesen)
 *
 * Ablauf: geruest.nasm schickt sich selbst immer wieder MSG_TICK. Dort
 * rechnet GameStep() weiter (Step in wglogik.c, 30-mal je Sekunde), danach
 * zeichnet GamePaint() nur die Stellen neu, an denen sich etwas geaendert
 * hat; meistens sind das bloss ein paar Augen. Maus, Tasten und Menues
 * aendern nur den Zustand.
 *
 * Speicher: Code und Daten liegen zusammen in einem Segment (hoechstens
 * 64 KB), der Stapel in einem anderen. Ein Zeiger auf eine lokale Variable
 * wuerde also ins falsche Segment zeigen. Darum ist hier alles "static",
 * wovon eine Adresse gebraucht wird. Die Bilder liegen ausserhalb in
 * eigenen Ressourcen, siehe wgmal.c.
 *
 * Groesse: Das Spielfeld W x H ist immer so gross wie das Fenster. Aendert
 * es sich, teilt Layout() alles neu ein. Bilder, Schrift und Abstaende gibt
 * es in sechs Groessen; Z(v) rechnet um.
 */

#include "geos.h"

/***********************************************************************
 *              Konstanten
 ***********************************************************************/

#define MIN_W       424         /* kleinstes Spielfeld */
#define MIN_H       284         /* EGA: 640 x 350 */
#define MAX_W       2000        /* groesstes: 16 * W muss in ein sword passen */
#define MAX_H       1900

/* Abstaende in Einheiten; Z() macht Bildpunkte daraus. Ein Erdstueck ist
 * 46 breit und hoch. */
#define RIM         18          /* Rand um das Feld, dort liegen die Pfeile */
#define SIDE_W      158         /* so breit ist es rechts mindestens */
#define PANEL_W     288         /* Tafel */
#define PANEL_H     112
#define SETUP_H     214         /* ... bei "Neues Spiel" */

/* Zeit: ein Schritt dauert 1/30 Sekunde */
#define MAX_CATCHUP 5           /* langsamer Rechner: so viele Schritte je
                                 * Bild nachholen, darueber laeuft es langsamer */
#define POP_DONE    9           /* so lange waechst ein Erdstueck heran */
#define SPIN_STEPS  8           /* Vierteldrehung des freien Stuecks */
#define OVER_T      110         /* so lange nach dem Spielende kommt die Tafel */
#define WORM_TURN   16          /* ... und durch den Regenwurm */

/* Spiel */
#define NAME_LEN    12
#define NUM_FOOD    5           /* so viele Vorraete liegen bereit */
#define TIP_LEVEL   2           /* Staerke fuer den Tipp */
#define GAME_VERSION 1          /* Aufbau von Game */

/* Mitspieler */
#define PL_HUMAN    1
#define PL_COMP     2
#define PL_NONE     3

/* Spielzustand (sMode) */
#define M_TITLE     0
#define M_GAME      1
#define M_OVER      2

/* Abschnitte eines Zuges (sPhase), siehe wglogik.c */
#define PH_POP      0
#define PH_IDLE     1
#define PH_FETCH    2
#define PH_SHIFT    3
#define PH_JUMP     4
#define PH_PICK     5
#define PH_GO       6
#define PH_WAIT     7
#define PH_WORM     8
#define PH_GROW     9

/* Tafel (sPanel) */
#define PN_NONE     0
#define PN_TITLE    1
#define PN_OVER     2
#define PN_SETUP    3           /* Neues Spiel: Mitspieler, Staerke, Ziel */

/* Optionen: Bits von sOpts */
#define OPT_SOUND   1
#define OPT_HINTS   2           /* erreichbare Gaenge zeigen */
#define OPT_QUICK   4           /* kurze Animation */
#define OPT_GUESTS  8           /* Schmetterling */

/* Leuchtende Erdstuecke: Bits in cellMark */
#define MK_WAY      1           /* dorthin fuehrt ein Weg */
#define MK_TIP      2           /* dorthin zeigt der Tipp */
#define MK_CURSOR   4           /* Auswahl mit den Pfeiltasten */
#define MK_PULSE    5           /* ab diesem Bit: Groesse des Flecks, 0 .. 2 */

/* Rechtecke, die GEOS direkt zeichnet: Index in solid */
#define BTN_TURN    0           /* Drehen, beim Laufen Bleiben */
#define BTN_TIP     1
#define SOLID_PANEL 2
#define NUM_SOLID   3

/* Klaenge, Index in sndTab (wgton.c) */
#define SND_STEP0   0
#define SND_STEP1   1
#define SND_TURN    2
#define SND_PUSH    3
#define SND_EAT     4
#define SND_GOLD    5
#define SND_NO      6
#define SND_JUMP    7
#define SND_WORM    8
#define SND_TIP     9
#define SND_WIN     10
#define SND_LOSE    11
#define NUM_SND     12

/***********************************************************************
 *              Texte
 ***********************************************************************
 * Umlaute im GEOS-Zeichensatz als Oktalzahl: \212 = ae, \232 = oe,
 * \237 = ue, \206 = Ue, \247 = scharfes s.
 ***********************************************************************/

static const char StrName[]        = "W\237hlg\212nge";
static const char StrSeat1[]       = "Maulwurf";
static const char StrSeat2[]       = "Hamster";
static const char StrSeat3[]       = "Kaninchen";
static const char StrSeat4[]       = "Dachs";
/* Leiste oben; vor den meisten steht der Name des Spielers */
static const char StrLos[]         = "Die G\212nge werden gegraben ...";
static const char StrSchieb[]      = ": St\237ck drehen, dann Pfeil klicken";
static const char StrLauf[]        = ": Wohin? Auf einen Gang klicken";
static const char StrDenkt[]       = " \237berlegt ...";
static const char StrWurm[]        = "Der Regenwurm gr\212bt mit!";
static const char StrGewinnt[]     = " hat genug f\237r den Winter!";
static const char StrZiel[]        = "Ziel: ";
/* Knoepfe */
static const char StrDrehen[]      = "Drehen";
static const char StrBleiben[]     = "Bleiben";
static const char StrTipp[]        = "Tipp";
/* Sprechblasen: hoechstens etwa 14 Zeichen */
static const char StrIchFang[]     = "Ich fang an!";
static const char StrLecker[]      = "Lecker!";
static const char StrHab[]         = "Hab dich!";
static const char StrSchmatz[]     = "Schmatz!";
static const char StrGold[]        = "Gold! 3 St\237ck!";
static const char StrHui[]         = "Huiii!";
static const char StrUiui[]        = "Uiuiui!";
static const char StrFestH[]       = "Festhalten!";
static const char StrHmm[]         = "Hmm ...";
static const char StrDaRein[]      = "Da hinein!";
static const char StrGesperrt[]    = "Nicht zur\237ck!";
static const char StrKeinWeg[]     = "Kein Weg!";
static const char StrLaufErst[]    = "Erst laufen!";
static const char StrSchiebErst[]  = "Erst schieben!";
static const char StrHurra[]       = "Hurra!";
static const char StrHihi[]        = "Hihi!";
/* Titeltafel, Spielende */
static const char StrWillkommen[]  = "Willkommen unter der Wiese!";
static const char StrTitel1[]      = "G\212nge schieben, Vorr\212te sammeln";
static const char StrTitel2[]      = "Mitspieler und Ziel: Men\237 Spiel";
static const char StrTitel3[]      = "Klick oder Leertaste: Los geht's!";
static const char StrEnde[]        = "Der Winter kann kommen";
static const char StrSiege[]       = "Siege:";
static const char StrNochmal[]     = "Klick oder Leertaste: noch einmal";

/* Tafel "Neues Spiel" */
static const char StrNeu[]         = "Neues Spiel";
static const char StrMensch[]      = "Mensch";
static const char StrComputer[]    = "Computer";
static const char StrFehlt[]       = "fehlt";
static const char StrStaerke[]     = "Computer:";
static const char StrLevel0[]      = "kinderleicht";
static const char StrLevel1[]      = "leicht";
static const char StrLevel2[]      = "stark";
static const char StrLevel3[]      = "meisterhaft";
static const char StrSammeln[]     = "Vorr\212te:";
static const char StrWurmTxt[]     = "Wurm:";
static const char StrGraebt[]      = "gr\212bt mit";
static const char StrSchlaeft[]    = "schl\212ft";
static const char StrStart[]       = "Los geht's!";
static const char StrAbbruch[]     = "Abbrechen";
/* Hinweise nach einem Menuepunkt */
static const char StrToeneAn[]     = "T\232ne an";
static const char StrToeneAus[]    = "T\232ne aus";
static const char StrHintAn[]      = "Erreichbare G\212nge zeigen: an";
static const char StrHintAus[]     = "Erreichbare G\212nge zeigen: aus";
static const char StrGastAn[]      = "Schmetterling: an";
static const char StrGastAus[]     = "Schmetterling: aus";
static const char StrKurzAn[]      = "Kurze Animation: an";
static const char StrKurzAus[]     = "Kurze Animation: aus";

/***********************************************************************
 *              Globaler Zustand
 ***********************************************************************/

/* Orte auf dem Bild in 1/16 Bildpunkt, damit alles glatt laeuft */
#define FIX(v)      ((sword) ((v) * 16))    /* Punkte -> 1/16 */
#define PIX(v)      ((sword) ((v) >> 4))    /* 1/16 -> Punkte */

/* Sinus, Anteile einer Bewegung: Festkomma, EINS = 1 */
#define EINS        16384

/* Massstab: szi waehlt die Bilder, sz ist er in Achteln */
static word    szi;
static sword   sz = 8;
#define Z(v)        ((sword) ((sword) (v) * sz / 8))
#define SPR_W(n)    ((sword) sprTab[szi][n].w)
#define SPR_H(n)    ((sword) sprTab[szi][n].h)
#define SPR_X(n)    ((sword) sprTab[szi][n].ax)     /* Bezugspunkt */
#define SPR_Y(n)    ((sword) sprTab[szi][n].ay)

/* Rechteck; rechts und unten gehoeren nicht mehr dazu */
typedef struct {
    sword l, t, r, b;
} Box;
#define OVERLAP(l1, t1, r1, b1, l2, t2, r2, b2) \
    ((l1) < (r2) && (l2) < (r1) && (t1) < (b2) && (t2) < (b1))

/* Etwas Bewegliches: wo steht es gerade auf dem Bildschirm? */
typedef struct {
    Boolean on;
    Box     box;
} Shown;

/* Groesse des Spielfelds und die Aufteilung daraus, siehe Layout */
static sword   W = MIN_W, H = MIN_H;       /* W ist durch 8 teilbar */
static sword   sRealW;                     /* so breit ist das Fenster wirklich */
static sword   sLaidW, sLaidH;              /* dafuer wurde gerechnet, 0 = nie */
static sword   hudH;                        /* Hoehe der Leiste */
static sword   brdX, brdY;                  /* Ecke des Felds */
static sword   cell;                        /* Kante eines Erdstuecks */
static sword   trayX, trayY;                /* freies Stueck im Kasten */
static sword   bubL, bubT, bubR, bubB;      /* Sprechblase ohne Spitze */
#include "wgregel.c"

static Box     signs[NUM_SEATS];            /* Namensschilder */
static Box     solid[NUM_SOLID];            /* Knoepfe und Tafel */

/* ---------- Spielstand; steht so auch in WUEHL.SAV ---------- */

/* Die Tiere heissen 0 Maulwurf, 1 Hamster, 2 Kaninchen, 3 Dachs */
typedef struct {
    byte  version;              /* GAME_VERSION */
    byte  running;              /* TRUE = noch nicht zu Ende */
    byte  fresh;                /* TRUE = wird gerade aufgebaut */
    byte  level;                /* Staerke des Computers */
    byte  goal;                 /* so viele Vorraete sind zu sammeln */
    byte  worm;                 /* Regenwurm graebt mit */
    byte  kind[NUM_SEATS];      /* PL_... */
    char  name[NUM_SEATS][NAME_LEN + 1];
    byte  turn;                 /* wer am Zug ist */
    byte  ban;                  /* gesperrte Reihe: macht den letzten Zug
                                 * rueckgaengig */
    word  round;
    byte  score[NUM_SEATS];
    word  wins[NUM_SEATS];      /* gewonnene Spiele */
    Board bd;
    byte  pos[NUM_SEATS];       /* Stueck, NO_CELL = spielt nicht mit */
} Game;
static Game    sGame;
static Game    sSave;                       /* Stand am Anfang des Zuges */

/* ---------- Bewegliche Dinge ---------- */

/* Ein Tier in den Gaengen */
typedef struct {
    Boolean vis;
    sword   x, y, z;            /* Fuesse, 1/16 Punkt; z = Hoehe darueber */
    byte    left;               /* schaut nach links */
    byte    step;               /* Bild: 0 steht, 1 und 2 laeuft */
    byte    anim;               /* FA_... */
    word    t, dur;             /* Schritt und Dauer der Bewegung */
    sword   sx, sy, ex, ey;     /* Anfang und Ende */
    Boolean moved;
    Shown   shown;
} Fig;
#define FA_NONE     0
#define FA_WALK     1           /* laeuft auf das naechste Stueck */
#define FA_HOP      2           /* kleiner Huepfer */
#define FA_JUMP     3           /* weiter Sprung zurueck auf das Feld */
static Fig     figs[NUM_SEATS];

/* Dasselbe Tier gross auf seiner Karte */
typedef struct {
    byte    who;
    sword   x, y, hop;          /* Bildpunkte; hop = so hoch springt es */
    Boolean up;                 /* Pfoten hoch */
    byte    eye, mouth;         /* EY_..., MO_...: Bilder ab SP_EYE_L */
    byte    mood;               /* MD_... */
    word    moodT;              /* so lange noch; 0 = bis auf weiteres */
    word    t, blinkT, glanceT;
    Boolean glance;             /* schaut uns an statt auf das Feld */
    Boolean moved, face, card;  /* neu zeichnen: Tier, Gesicht, Schild */
    Shown   shown;
} Animal;
#define EY_LEFT     0
#define EY_FRONT    1
#define EY_RIGHT    2
#define EY_DOWN     3
#define EY_CLOSED   4
#define EY_HAPPY    5
#define EY_SAD      6
#define MO_NORMAL   0
#define MO_OPEN     1
#define MO_SAD      2
#define MD_NONE     0
#define MD_HAPPY    1
#define MD_SAD      2
#define MD_CHEER    3
#define MD_THINK    4
#define MD_SLEEP    5
static Animal  animals[NUM_SEATS];

/* Gast: der Schmetterling */
typedef struct {
    Boolean on;
    byte    dir;                /* Fluegelstellung */
    word    t, wait;            /* Schritte unterwegs; Pause */
    sword   x, y;               /* 1/16 Punkt */
    sword   ground;             /* mittlere Hoehe im Fenster */
    Shown   shown;
} Guest;
static Guest   fly = { FALSE, 0, 0, 260 };

/* Das freie Stueck auf dem Weg vom Kasten zur Reihe oder zurueck */
static struct {
    Boolean on;
    word    t, dur;
    sword   x, y, z;            /* linke obere Ecke, 1/16 Punkt */
    sword   sx, sy, ex, ey;
    Shown   shown;
} tile;

/* Gesammelte Vorraete auf dem Weg zur Karte */
#define NUM_LOOT    6
typedef struct {
    Boolean on;
    byte    kind, who;
    word    t;
    sword   x, y, sx, sy, ex, ey;       /* 1/16 Punkt */
    Shown   shown;
} Loot;
static Loot    loot[NUM_LOOT];

/* Sterne, Kruemel und Konfetti */
#define NUM_STARS   14
typedef struct {
    Boolean on;
    byte    size;               /* Bild SP_STAR0 + size */
    word    t;                  /* so lange noch */
    sword   x, y, vx, vy;       /* 1/16 Punkt */
    Shown   shown;
} Star;
static Star    stars[NUM_STARS];

#define NUM_BITS    30
#define NUM_BITCOL  7
#define COL_CRUMB   6           /* brauner Erdkruemel, fliegt nur kurz */
typedef struct {
    Boolean on;
    byte    col;
    sword   x, y, vx, vy;       /* 1/16 Punkt */
    word    turn, spin;         /* Winkel und Drehung je Schritt */
    word    life;               /* Kruemel: so lange noch */
    Shown   shown;
} Bit;
static Bit     bits[NUM_BITS];

/* Blumen, Klee, Pilze: stehen fest, siehe Decorate */
#define NUM_DECO    16
typedef struct {
    byte    kind;
    sword   x, y;
} Deco;
static Deco    deco[NUM_DECO];
static word    sDecoN;

/* ---------- Ablauf ---------- */

static byte    sMode = M_TITLE;
static byte    sPhase = PH_IDLE;
static word    sPhaseT;                     /* Schritte seit Beginn der Phase */
static word    sClock;                      /* Schritte seit dem Start */
static byte    sWinner;
static word    sEndT;                       /* Schritte seit dem Spielende */

static byte    sPush;                       /* gewaehlte Reihe */
static byte    sLine = NO_LINE;             /* Reihe, die sich gerade bewegt */
static sword   sShift;                      /* ... um so viele Punkte */
static Boolean sTrayIn = TRUE;              /* freies Stueck liegt im Kasten */
static word    sSpin;                       /* es dreht sich noch so lange */

static byte    sPrev[NUM_CELLS];            /* erreichbar, siehe Reach */
static byte    sOrder[NUM_CELLS];
static byte    sPath[NUM_CELLS];            /* Weg des Tiers, das laeuft */
static word    sPathN, sPathI;              /* Laenge; so weit ist es schon */
static word    sStepNo;                     /* zaehlt alle Schritte */

static byte    sWormC = NO_CELL;            /* dort graebt der Regenwurm */
static byte    sWormUp;                     /* 0 = weg, 1 .. 3 wie weit heraus */
static word    sWormTurn;                   /* das Stueck dreht sich noch so lange */
static byte    growC[NUM_FOOD];             /* neue Vorraete: wo */
static sword   growZ[NUM_FOOD];             /* ... und wie hoch noch darueber */
static word    sGrowN, sGrowT;
static sbyte   cellPop[NUM_CELLS];          /* Aufbau, POP_DONE = fertig */

static Boolean sHave;                       /* sAnswer ist da, siehe wgregel.c */
static word    tkFrames;                    /* so viele Bilder denkt er schon */
static Boolean sAsked;                      /* er ist gefragt worden */
static Boolean sTipWait;                    /* es geht nur um einen Tipp */
static Plan    sTip;                        /* der Tipp */
static Boolean sTipOn;                      /* er wird gezeigt */

/* ---------- Maus und Tastatur ---------- */

static sword   sFocusX, sFocusY;            /* dorthin schauen die Tiere */
static word    sBtnDown;                    /* gedrueckter Knopf + 1 */
static byte    sHot = NO_LINE;              /* Pfeil unter dem Zeiger */
static byte    sCurLine = NO_LINE;          /* Auswahl mit den Pfeiltasten */
static byte    sCursor = NO_CELL;

/* ---------- Zeichnen ---------- */

static Boolean sFull;                       /* beim naechsten Tick alles neu */
static byte    sHudDirty;                   /* HUD_... */
#define HUD_MSG     1
#define HUD_BUTTON  2
#define HUD_ALL     3
static byte    cellMark[NUM_CELLS], cellShown[NUM_CELLS];   /* MK_...: soll, ist */
static Boolean cellNew[NUM_CELLS];          /* sieht jetzt anders aus */
static byte    arMark[NUM_LINES], arShown[NUM_LINES];       /* Pfeile, dito */
static sword   itemLift[NUM_CELLS];         /* gezeichnete Hoehe, -1 = keiner */
static Shown   itemShown[NUM_CELLS];
static byte    sPeek = NO_LINE, sPeekShown = NO_LINE;       /* Vorschau am Rand */
static Boolean sPeekNew, sTrayNew, sWormNew;
static word    sLineNew;                    /* Reihe + 1 neu zeichnen */
static Shown   sWormShown;
static byte    sBob;                        /* Takt der wippenden Vorraete */
static byte    sPulse, sPulseShown;         /* Takt der Zielflecken */

static byte    sPanel = PN_TITLE;
static Boolean sPanelNew;                   /* eben erschienen, verschwunden */
static Boolean sMsgName;                    /* Mitteilung: mit Name; Text */
static const char *   sMsg;
static Boolean sMsgLoud;                    /* hervorgehoben */
static const char *   sBubText;                    /* Sprechblase, NULL = keine */
static word    sBubT;
static Boolean sBubNew;
static Shown   sBubShown;

static word    sQuiet;                      /* siehe Snd */
static const char *sNote;                   /* kurzer Hinweis statt der Mitteilung */
static word    sNoteT;                      /* so viele Schritte noch */
static word    sSetupDirty;                 /* Teile der Tafel "Neues Spiel" */
static byte    sOpts = OPT_SOUND | OPT_HINTS | OPT_GUESTS;

/* ---------- Zeit ---------- */

static word    sLastTick;                   /* KTicks beim letzten GameStep */
static sword   sLate;                       /* so weit geht das Spiel nach,
                                             * in 1/100 Schritten */
static word    sSteps;                      /* Schritte im letzten GameStep */
static Boolean sWantMax;                    /* Fenster vergroessern */

/* ---------- Tasten: was kein Zeichen ist, hat oben 0xff ---------- */

#define KEY_BACK    0xff08
#define KEY_TAB     0xff09
#define KEY_ENTER   0xff0d
#define KEY_ESC     0xff1b
#define KEY_F2      0xff81
#define KEY_UP      0xff90
#define KEY_DOWN    0xff91
#define KEY_RIGHT   0xff92
#define KEY_LEFT    0xff93

/* Funktionen, die schon weiter oben gebraucht werden */
static sword   Sin(word a);
static Boolean HumanTurn(byte phase);
static Boolean InCanvas(const Box *b);
static void    Dirty(const Box *n);
static void    PaintPanel(void);
static void    PaintHud(word parts);
static void    PaintSigns(const Box *where);
static void    PaintSetup(void);
static void    SetupClick(sword x, sword y);

#include "wgton.c"
#include "wgmal.c"
#include "wgbild.c"
#include "wgtafel.c"
#include "wgbeweg.c"
#include "wglogik.c"
#include "wgneu.c"

/***********************************************************************
 *              Spielstand auf der Platte: GEOWORKS\STATE\WUEHL.SAV
 ***********************************************************************/

#define SAVE_MAGIC  0x4857              /* "WH" */

static struct {
    word    magic;
    byte    opts, none;
    Game    game;
} sFile;

/* Ein angefangenes Spiel geht am Anfang des laufenden Zuges weiter (sSave) */
static void
SaveAll(void)
{
    sFile.magic = SAVE_MAGIC;
    sFile.opts = sOpts;
    if (sMode == M_GAME && !sGame.fresh) sFile.game = sSave;
    else {
        sFile.game = sGame;
        sFile.game.running = FALSE;
    }
    KSave(&sFile, sizeof(sFile));
}

/* RUECKGABE: FALSE = es gibt noch keine brauchbare Datei */
static Boolean
LoadAll(void)
{
    word i;

    if (KLoad(&sFile, sizeof(sFile)) != sizeof(sFile) || sFile.magic != SAVE_MAGIC ||
        sFile.game.version != GAME_VERSION || sFile.game.level >= NUM_LEVELS ||
        !sFile.game.goal) return FALSE;
    for (i = 0; i < NUM_SEATS; i++) {
        if (sFile.game.kind[i] < PL_HUMAN || sFile.game.kind[i] > PL_NONE ||
            sFile.game.name[i][NAME_LEN]) return FALSE;
    }
    sOpts = sFile.opts;
    sGame = sFile.game;
    return TRUE;
}

/* Einstellungen beim allerersten Start: ein Mensch gegen zwei Computer */
static void
DefaultGame(void)
{
    memset(&sGame, 0, sizeof(sGame));
    sGame.version = GAME_VERSION;
    sGame.level = 1;
    sGame.goal = 12;
    sGame.worm = 1;
    sGame.kind[0] = PL_HUMAN;
    sGame.kind[1] = PL_COMP;
    sGame.kind[2] = PL_COMP;
    sGame.kind[3] = PL_NONE;
    strcpy(sGame.name[0], StrSeat1);
    strcpy(sGame.name[1], StrSeat2);
    strcpy(sGame.name[2], StrSeat3);
    strcpy(sGame.name[3], StrSeat4);
}

/***********************************************************************
 *              Von hier an: aufgerufen aus geruest.nasm
 ***********************************************************************/

/***********************************************************************
 *              GameInit
 ***********************************************************************
 * ZWECK:       Programmstart: Einstellungen lesen, ein angefangenes Spiel
 *              fortsetzen oder den Titel zeigen.
 * PARAMETER:   seg     Speicherblock fuer das Zusammensetzen der Bilder,
 *                      TILE_OFF + TILE_MAX Bytes
 ***********************************************************************/
void __cdecl
GameInit(word seg)
{
    word w;

    cvSeg = seg;
    sLastTick = KTicks();
    sSeed = (dword) KRandom() * 40503L + sLastTick;
    if (!LoadAll()) DefaultGame();
    if (!ResumeGame()) {
        /* Hinter der Titeltafel liegt schon ein Feld bereit */
        SetupBoard();
        for (w = 0; w < NUM_CELLS; w++) cellPop[w] = POP_DONE;
        Plant();
        sGrowN = 0;
        sPhase = PH_IDLE;
        sMode = M_TITLE;
        sGame.running = FALSE;
        sPanel = PN_TITLE;
        SetMsg(FALSE, StrName, FALSE);
    }
    sWantMax = TRUE;
}

/***********************************************************************
 *              GameStep
 ***********************************************************************
 * ZWECK:       Der Herzschlag: das Spiel um die vergangene Zeit
 *              weiterrechnen.
 * AUFGERUFEN:  MSG_TICK, etwa 30-mal je Sekunde
 * HINWEIS:     Je Aufruf ein Schritt, das laeuft am gleichmaessigsten.
 *              Die grobe BIOS-Uhr (18,2 je Sekunde) sagt nur, ob das Spiel
 *              nachgeht; dann werden Schritte nachgeholt.
 ***********************************************************************/
void __cdecl
GameStep(void)
{
    word now = KTicks(), d = now - sLastTick, n = 1;

    sLastTick = now;
    if (sWantMax) {
        sWantMax = FALSE;
        KMaximize();
    }
    if (d > 10) d = 10;
    sLate += (sword) d * 165;           /* 1,65 Schritte je Zaehlung, mal 100 */
    if (sLate > 250) n = (word) sLate / 100;
    if (sLate < -250) n = 0;
    if (n > MAX_CATCHUP) {
        n = MAX_CATCHUP;
        sLate = MAX_CATCHUP * 100;
    }
    sLate -= (sword) n * 100;
    sSteps = n;
    while (n--) {
        SndStep();
        if (sNoteT && !--sNoteT) sHudDirty |= HUD_MSG;
        if (sLaidW) Step();
    }
    ThinkFrame();
}

/* RUECKGABE: so viele 1/60 s darf das Programm jetzt schlafen */
word __cdecl
GameSleep(void)
{
    return (sSteps > 1) ? 1 : 2;        /* geht es nach: schnell weiter */
}

/* Groesse des Fensters uebernehmen, in den erlaubten Grenzen */
static void
TakeSize(word w, word h)
{
    sRealW = (w > MAX_W) ? MAX_W : (sword) w;
    W = (sRealW < MIN_W) ? MIN_W : sRealW & ~7;
    H = (h < MIN_H) ? MIN_H : (h > MAX_H) ? MAX_H : (sword) h;
    if (W == sLaidW && H == sLaidH) return;
    Layout();
}

/* Nur das Geaenderte zeichnen; w, h = Groesse des Fensters */
void __cdecl
GamePaint(word w, word h)
{
    word n;

    TakeSize(w, h);
    if (sSetupDirty && sPanel == PN_SETUP && !sFull && !sPanelNew) {
        for (n = 0; n < NUM_SU; n++) if (sSetupDirty & (1 << n)) PaintSetupPart(n);
    }
    sSetupDirty = 0;
    DrawChanges();
}

/* GEOS will das Fenster neu gezeichnet haben */
void __cdecl
GameDraw(word w, word h)
{
    sFull = TRUE;
    GamePaint(w, h);
}

/* Fenster zu oder Symbol: Ruhe. Laufende Bewegungen gehen spaeter weiter. */
void __cdecl
GameHide(void)
{
    SndOff();
}

/* Programmende: Lautsprecher aus, Spielstand sichern */
void __cdecl
GameExit(void)
{
    SndOff();
    SaveAll();
}

/***********************************************************************
 *              Maus
 ***********************************************************************/

/* Zeiger bewegt; held = eine Maustaste ist gedrueckt */
void __cdecl
GamePtr(sword x, sword y, word held)
{
    if (sBtnDown && !held) {            /* ausserhalb losgelassen */
        sBtnDown = 0;
        sHudDirty |= HUD_BUTTON;
    }
    PointAt(x, y);
}

void __cdecl
GameClick(sword x, sword y)
{
    ClickAt(x, y);
}

void __cdecl
GameRelease(sword x, sword y)
{
    ReleaseAt(x, y);
}

/* Rechte Maustaste, egal wo */
void __cdecl
GameRight(void)
{
    TryTurn();
}

/***********************************************************************
 *              Menues
 ***********************************************************************/

/* Hinweis in der Leiste, zwei Sekunden lang */
static void
Note(const char *text)
{
    sNote = text;
    sNoteT = 60;
    sHudDirty |= HUD_MSG;
}

static void
ToggleOpt(byte opt, const char *on, const char *off)
{
    sOpts ^= opt;
    Note((sOpts & opt) ? on : off);
    if (!(sOpts & OPT_SOUND)) SndOff();
    if (!(sOpts & OPT_GUESTS)) fly.on = FALSE;
    RefreshMarks();
}

/* cmd = MENU_...; dieselben Nummern stehen in geruest.nasm */
#define MENU_NEW    0
#define MENU_TURN   1
#define MENU_STAY   2
#define MENU_TIP    3
#define MENU_FULL   4
#define MENU_SOUND  5
#define MENU_HINTS  6
#define MENU_GUESTS 7
#define MENU_QUICK  8
void __cdecl
GameMenu(word cmd)
{
    switch (cmd) {
    case MENU_NEW:      AskNew(); break;
    case MENU_TURN:     TryTurn(); break;
    case MENU_STAY:     TryStay(); break;
    case MENU_TIP:      TryTip(); break;
    case MENU_FULL:     sWantMax = TRUE; break;
    case MENU_SOUND:    ToggleOpt(OPT_SOUND, StrToeneAn, StrToeneAus); break;
    case MENU_HINTS:    ToggleOpt(OPT_HINTS, StrHintAn, StrHintAus); break;
    case MENU_GUESTS:   ToggleOpt(OPT_GUESTS, StrGastAn, StrGastAus); break;
    case MENU_QUICK:    ToggleOpt(OPT_QUICK, StrKurzAn, StrKurzAus); break;
    }
}

/***********************************************************************
 *              GameKey
 ***********************************************************************
 * ZWECK:       Taste gedrueckt (auch Wiederholung).
 * PARAMETER:   key     Zeichen oder KEY_...
 *              again   0 = erster Druck, sonst Wiederholung
 * RUECKGABE:   1 = verbraucht, 0 = GEOS soll sie auswerten
 ***********************************************************************/
word __cdecl
GameKey(word key, word again)
{
    if (sPanel == PN_SETUP) return SetupKey(key);
    switch (key) {                              /* auch mit Wiederholung */
    case KEY_UP:        MoveCursor(0, -1); return 1;
    case KEY_DOWN:      MoveCursor(0, 1); return 1;
    case KEY_LEFT:      MoveCursor(-1, 0); return 1;
    case KEY_RIGHT:     MoveCursor(1, 0); return 1;
    }
    if (key >= 'A' && key <= 'Z') key += 'a' - 'A';
    if (again) return key == ' ' || key == KEY_ENTER;
    switch (key) {
    case KEY_ENTER:     PressEnter(); break;
    case KEY_ESC:
        if (!HumanTurn(PH_PICK)) return 0;
        TryStay();
        break;
    case ' ':                                   /* drehen oder loslaufen */
        if (sPanel) NewGame();
        else if (sPhase == PH_PICK) PressEnter();
        else TryTurn();
        break;
    case KEY_F2:
    case 'n':           GameMenu(MENU_NEW); break;
    case 'd':           TryTurn(); break;
    case 'b':           TryStay(); break;
    case 'h':           TryTip(); break;
    case 'v':           GameMenu(MENU_FULL); break;
    case 't':           GameMenu(MENU_SOUND); break;
    default:            return 0;
    }
    return 1;
}

#ifdef TEST
/***********************************************************************
 *              Nur fuer tests/run_tests.py (Bau mit -dTEST)
 ***********************************************************************/

/* Adressen, damit der Test in die Variablen sehen kann; Reihenfolge wie
 * dort in VARS */
const void *const testTab[] = {
    &sMode, &sPhase, &sPanel, &sGame, &sEdit, &sOpts, &W, &H, &sz, &cell,
    &brdX, &brdY, &trayX, &trayY, solid, signs, animals, sPrev, &sHot, &sCursor,
    &sTipOn, &sTip, &sWantMax, &sSeed, &sFull, &sNoteT, &sTrayIn, &sJob, &sAnswer,
    &tkState, &sBubText, &sWormC
};
static byte tP[NUM_SEATS];
byte *__cdecl TestPos(void) { return tP; }
void __cdecl TestPush(word ln) { Push(&sGame.bd, tP, (byte) ln); }
word __cdecl TestReach(word from) { return Reach(&sGame.bd, (byte) from, sPrev, sOrder); }
void __cdecl TestBoard(void) { MakeBoard(&sGame.bd); }
void __cdecl TestThink(void) { ThinkStart(); while (!ThinkSome()) ; }
#endif
