/***********************************************************************
 *
 *  PROJEKT:   Wuehlgaenge 1.0.1 fuer GeoWorks 1.*
 *  DATEI:     wgton.c  -  Klaenge ueber den Lautsprecher
 *
 *  Snd(SND_...) beginnt eine Tonfolge, SndStep() spielt sie weiter. Es
 *  gibt nur eine Stimme: Ein neuer Klang bricht den vorigen ab.
 *
 ***********************************************************************/

/* Ein Ton: Hoehe in Hertz, Dauer in Schritten zu 1/30 s. PAUSE = Stille */
#define NOTE(hz, n)     (word) (1193182L / (hz)), (n)
#define PAUSE(n)        1, (n)
#define SONG_END        0

static const word sndStep0[] = { NOTE(330, 1), SONG_END };      /* Trippeln im Gang */
static const word sndStep1[] = { NOTE(392, 1), SONG_END };
static const word sndTurn[]  = { NOTE(523, 1), NOTE(659, 1), SONG_END };
static const word sndPush[]  = {                /* Erde rumpelt */
    NOTE(65, 3), NOTE(73, 2), NOTE(65, 3), NOTE(73, 2), NOTE(65, 4), SONG_END
};
static const word sndEat[]   = { NOTE(784, 1), NOTE(1047, 1), NOTE(1319, 3), SONG_END };
static const word sndGold[]  = {                /* die goldene Nuss */
    NOTE(1047, 2), NOTE(1319, 2), NOTE(1568, 2), NOTE(1319, 2), NOTE(1568, 6), SONG_END
};
static const word sndNo[]    = { NOTE(131, 3), NOTE(98, 4), SONG_END };
static const word sndJump[]  = { NOTE(262, 1), NOTE(392, 1), NOTE(523, 2), SONG_END };
static const word sndWorm[]  = {                /* der Regenwurm graebt */
    NOTE(262, 2), NOTE(294, 2), NOTE(330, 2), NOTE(294, 2), NOTE(262, 3), SONG_END
};
static const word sndTip[]   = { NOTE(659, 2), NOTE(1047, 4), SONG_END };
static const word sndWin[]   = {                /* gewonnen */
    NOTE(784, 3), NOTE(1047, 3), NOTE(784, 2), NOTE(1047, 2), NOTE(1319, 5),
    NOTE(1175, 2), NOTE(1319, 3), NOTE(1568, 11), SONG_END
};
static const word sndLose[]  = {                /* der Computer war schneller */
    NOTE(392, 5), NOTE(330, 5), NOTE(294, 5), NOTE(262, 11), SONG_END
};

/* Reihenfolge wie SND_... */
static const word *const sndTab[NUM_SND] = {
    sndStep0, sndStep1, sndTurn, sndPush, sndEat, sndGold, sndNo, sndJump,
    sndWorm, sndTip, sndWin, sndLose
};
static const word *sSong;               /* naechster Ton, NULL = Ruhe */
static word        sSongT;              /* so lange klingt der jetzige noch */

static void
SndOff(void)
{
    sSong = NULL;
    KSpeaker(0);
}

/* Einen Schritt weiter; ruft GameStep auf */
static void
SndStep(void)
{
    if (!sSong) return;
    if (sSongT && --sSongT) return;
    if (*sSong == SONG_END) {
        SndOff();
        return;
    }
    KSpeaker(*sSong == 1 ? 0 : *sSong);
    sSongT = sSong[1];
    sSong += 2;
}

/* sQuiet haelt leise Klaenge (SndSoft) zurueck, solange ein wichtigerer
 * klingt */
static void
Snd(word snd)
{
    if (sOpts & OPT_SOUND) {
        sSong = sndTab[snd];
        sSongT = 0;
    }
    sQuiet = 3;
}
static void
SndSoft(word snd)
{
    if (!sQuiet) Snd(snd);
}
