/* -------------------------------------------------------------
 * PMS150C – Soft Steam Chuff (PA3 -> Transistor -> Elko -> 30O)
 * Weiche Hüllkurve ohne harte Pausen, „schnaufen“ statt „klacken“.
 * Striktes Mini-C: => Konstanten, .Delay nur mit Konstanten,
 * keine Funktionsparameter, BYTE/WORD, BIT-Aliasse.
 * ------------------------------------------------------------- */

System_Clock    => 8000000;
FPPA_Duty       => _SYS(INC.FPPA_NUM);
.errnz  FPPA_Duty > 2

/* Zeitbasis */
FPPA_Clock      => System_Clock / FPPA_Duty;
MS_Delay        => (FPPA_Clock + 500) / 1000;      // ~1 ms

/* Teilfrequenzen (hell -> dunkel) */
F_1500 => 1500;  F_1200 => 1200;
F_900  => 900;   F_700  => 700;    F_520  => 520;
F_420  => 420;   F_340  => 340;    F_280  => 280;

/* Halbe Perioden (nur Konstanten) */
H_1500 => FPPA_Clock / (2 * F_1500);
H_1200 => FPPA_Clock / (2 * F_1200);
H_900  => FPPA_Clock / (2 * F_900 );
H_700  => FPPA_Clock / (2 * F_700 );
H_520  => FPPA_Clock / (2 * F_520 );
H_420  => FPPA_Clock / (2 * F_420 );
H_340  => FPPA_Clock / (2 * F_340 );
H_280  => FPPA_Clock / (2 * F_280 );

/* Mini-Pausen (nur für Atem zwischen Chuffs) */
static void REST_12ms (void) { BYTE i=12;  do { .Delay MS_Delay; } while(--i); }
static void REST_25ms (void) { BYTE i=25;  do { .Delay MS_Delay; } while(--i); }
static void REST_45ms (void) { BYTE i=45;  do { .Delay MS_Delay; } while(--i); }

/* Pin-Aliasse – wie bei dir */
AUDIO       BIT PA.3;     // Basis wird gegen GND gesenkt
AUDIO_MODE  BIT PAC.3;    // 1 = (dein Aufbau) „Ausgang“ für Sinkbetrieb

/* ===== Weiche Segmente (ohne Stille im Segment!) ==================== */
/* Jedes Segment ist „körnig“: viele kurze Perioden, Frequenz driftet
   leicht von hell nach dunkel – das fühlt sich nach Dampfstrom an.
   Keine RESTs innerhalb der Segmente.                           */

/* Soft-Attack ~20 ms (helles Anblasen, leise ansteigend) */
static void SOFT_ATTACK (void)
{
    BYTE i,k;

    /* ganz zart: sehr wenige Perioden, höherer Ton */
    i=4; do { k=1; do { AUDIO=1; .Delay H_1500; AUDIO=0; .Delay H_1500; } while(--k); } while(--i);

    /* etwas mehr Druck, minimal tiefer */
    i=6; do { k=2; do { AUDIO=1; .Delay H_1200; AUDIO=0; .Delay H_1200; } while(--k); } while(--i);
}

/* Body ~80 ms (kontinuierlicher Dampf – langsam dunkler werdend) */
static void SOFT_BODY (void)
{
    BYTE i,k;

    /* 900 Hz länger „stehen lassen“ */
    i=12; do { k=2; do { AUDIO=1; .Delay H_900;  AUDIO=0; .Delay H_900;  } while(--k); } while(--i);

    /* sanfter Drift zu 700 Hz – etwas kürzere Körnung (fühlt sich „fließend“ an) */
    i=10; do { k=2; do { AUDIO=1; .Delay H_700;  AUDIO=0; .Delay H_700;  } while(--k); } while(--i);

    /* Hauch tiefer 520 Hz, aber nur kurz, damit es nicht „brummt“ */
    i=6;  do { k=2; do { AUDIO=1; .Delay H_520;  AUDIO=0; .Delay H_520;  } while(--k); } while(--i);
}

/* Decay ~60 ms (Abatmung – dunkler, langsamer, ohne hartes Wegschalten) */
static void SOFT_DECAY (void)
{
    BYTE i,k;

    /* 420 Hz – noch recht präsent */
    i=8;  do { k=2; do { AUDIO=1; .Delay H_420;  AUDIO=0; .Delay H_420;  } while(--k); } while(--i);

    /* 340 Hz – merklich dunkler */
    i=8;  do { k=2; do { AUDIO=1; .Delay H_340;  AUDIO=0; .Delay H_340;  } while(--k); } while(--i);

    /* 280 Hz – langsam ausrollen */
    i=6;  do { k=2; do { AUDIO=1; .Delay H_280;  AUDIO=0; .Delay H_280;  } while(--k); } while(--i);
}

/* Komplettes, weiches Chuff (~160 ms), ohne interne Stille */
static void CHUFF_SOFT (void)
{
    SOFT_ATTACK();
    SOFT_BODY();
    SOFT_DECAY();
}

/* Doppel-Schlag (2 Zylinder) – kleiner Versatz, aber ohne harten Cut */
static void CHUFF_SOFT_PAIR (void)
{
    CHUFF_SOFT();
    /* kurzer Überlappungsversatz – nur minimaler Atem */
    REST_12ms();
    CHUFF_SOFT();
}

/* ===== Hauptprogramm: Idle (langsam) <-> Steigung (dichter) ===== */
void FPPA0 (void) : Stack = 0x10
{
    BYTE n;

    .ADJUST_IC SYSCLK=IHRC/2, IHRC=16MHz, VDD=5V;

    PADIER     = 0xFF;
    AUDIO_MODE = 1;   /* dein Sink-Betrieb */
    AUDIO      = 0;

    /* Anlauf – einmaliger Doppel-Schlag */
    CHUFF_SOFT_PAIR();
    REST_45ms();

    while (1)
    {
        /* --- Schwer arbeitend (Berg hoch): dichtere, weiche Schläge --- */
        n = 4; do {
            CHUFF_SOFT_PAIR();
            REST_25ms();        /* enger Takt, aber nicht ganz ohne Atem */
        } while(--n);

        /* --- Leichtes Schnaufen (langsamer) --------------------------- */
        n = 3; do {
            CHUFF_SOFT_PAIR();
            REST_45ms();        /* längerer Atem zwischen Paaren */
        } while(--n);
    }
}