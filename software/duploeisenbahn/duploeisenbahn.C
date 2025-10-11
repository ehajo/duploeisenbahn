#include "extern.h"

/* ------- Pin-Aliase (Mini-C .bit) ------- */
#define SPK      PA.3     /* Lautsprecher-Ausgang        */
#define BTN_PWR  PA.6     /* Ein/Aus-Taste, aktiv low    */
#define BTN_TANK PA.7     /* Tank-Taste, aktiv low       */
#define REED_IN  PA.4     /* Reed-Eingang, aktiv low     */
#define MOTOR    PA.0     /* Motor-Ausgang               */

/* ---- Konstanten (=>), KEINE #define für Werte ---- */
/* Reed-Timeout: Startwert für ~4 s (je nach Loop-Dauer feintunen) */
REED_WD_LIMIT      => 24000;

/* Puff-Hüllkurve (größere Zahlen = länger/langsamer) */
PH1_COUNT          => 80;    /* Attack 1 */   PH1_WAIT  => 8;
PH2_COUNT          => 80;    /* Attack 2 */   PH2_WAIT  => 10;
PH3_COUNT          => 110;   /* Decay  1 */   PH3_WAIT  => 12;
PH4_COUNT          => 150;   /* Decay  2 */   PH4_WAIT  => 16;
PUFF_GAP_WAIT      => 120;   /* Lücke zw. 1. und evtl. 2. Stoß */

/* Tank-Pitch-Ramp (langsames Hochlaufen) */
TANK_PERIOD_MIN    => 6;
TANK_PERIOD_MAX    => 64;
TANK_RAMP_DIV_MAX  => 18;

/* Arpeggio-Gluckern: Halbwellen pro Note */
GL_CYC_HI          => 12;
GL_CYC_MID         => 12;
GL_CYC_LO          => 10;
GL_CYC_DEEP        => 8;

/* Gap zwischen „Blasen“ (Busy-Warte-Ticks) */
TANK_GAP_WAIT      => 25;

/* ------- Globale Variablen ------- */
BYTE  lfsr;          /* 8-bit LFSR für Noise */
BYTE  tmp;           /* Wartezeit-Register für Busyloop */

BYTE  power_on;      /* 0/1 – Ein/Aus-Zustand */
BYTE  pwr_block;     /* 1 = Taste-Toggle gesperrt, bis losgelassen */

BYTE  reed_cnt;      /* 0..20 Integrator zum Entprellen */
BYTE  reed_state;    /* stabiler Reed-Zustand (0/1) */
BYTE  reed_edge;     /* 1 = gerade Flanke erkannt */
WORD  reed_wd;       /* Watchdog-Zähler (gegen Stillstand) */

BYTE  tank_on;       /* 1 = Tanktaste gedrückt (Sound immer erlaubt) */
BYTE  tank_period;   /* 6..64: kleiner = schneller = höherer Pitch */
BYTE  tank_ramp_div; /* teilt die Ramprate */

/* ------- Busy-Warte ------- */
static void wait_cycles(void)
{
    BYTE n; n = tmp; while (n) { n--; }
}

/* ------- Noise-Schritt (8-bit LFSR) ------- */
static void noise_step(void)
{
    BYTE fb, v1, v2, v3;
    v1 = lfsr >> 6; v2 = lfsr >> 5; v3 = lfsr >> 4;
    fb = (lfsr ^ v1) ^ (v2 ^ v3); fb = fb & 1;
    lfsr = (lfsr >> 1) | (fb << 7);
    if (lfsr & 1) SPK = 1; else SPK = 0;
}

/* ------- Ein/Aus-Taste (PA6) – toggelt Status & Motor ------- */
static void power_button_update(void)
{
    BYTE pressed; pressed = 0; if (!BTN_PWR) pressed = 1;  /* aktiv-low */
    if (pressed) {
        if (!pwr_block) {
            if (power_on) power_on = 0; else power_on = 1;
            pwr_block = 1;
            if (power_on) {
                reed_wd = 0;
            } else {
                SPK = 0;
            }
        }
    } else {
        pwr_block = 0;
    }
}

/* ------- Reed entprellen + Flanke erkennen ------- */
static void reed_update(void)
{
    BYTE now; now = 0; if (!REED_IN) now = 1;       /* aktiv-low */
    if (now) { if (reed_cnt < 20) reed_cnt++; } else { if (reed_cnt > 0) reed_cnt--; }
    now = 0; if (reed_cnt >= 15) now = 1;
    reed_edge = 0;
    if (now != reed_state) { reed_edge = 1; reed_state = now; }
}

/* ------- 1 Puff (Rausch-Hüllkurve) ------- */
static void do_single_puff(void)
{
    BYTE i;
    i = PH1_COUNT; while (i) { noise_step(); tmp = PH1_WAIT; wait_cycles(); i--; }
    i = PH2_COUNT; while (i) { noise_step(); tmp = PH2_WAIT; wait_cycles(); i--; }
    i = PH3_COUNT; while (i) { noise_step(); tmp = PH3_WAIT; wait_cycles(); i--; }
    i = PH4_COUNT; while (i) { noise_step(); tmp = PH4_WAIT; wait_cycles(); i--; }
    SPK = 0;
}

/* ------- 1–2 Puffs je Reed-Flanke ------- */
static void do_puffs_from_reed(void)
{
    BYTE do_second; do_single_puff();
    tmp = PUFF_GAP_WAIT; wait_cycles();
    do_second = lfsr & 1; if (do_second) do_single_puff();
    SPK = 0;
}

/* ------- Tank-Taste lesen + langsame Pitch-Rampe ------- */
static void tank_ramp_tick(void)
{
    BYTE pressed; pressed = 0; if (!BTN_TANK) pressed = 1;  /* aktiv-low */
    tank_on = 0; if (pressed) tank_on = 1;                  /* Tanken immer erlaubt */

    if (tank_on) {
        tank_ramp_div++;
        if (tank_ramp_div >= TANK_RAMP_DIV_MAX) {
            tank_ramp_div = 0;
            if (tank_period > TANK_PERIOD_MIN) tank_period--;
        }
    } else {
        if (tank_period < TANK_PERIOD_MAX) tank_period++;
        tank_ramp_div = 0;
    }
}

/* ------- eine „Gluckerblase“ – 8-bit Arpeggio (Square) ------- */
static void tank_bubble(void)
{
    BYTE base, w, c;
    base = tank_period;

    w = base;        c = GL_CYC_HI;  while (c) { SPK=1; tmp=w; wait_cycles(); SPK=0; tmp=w; wait_cycles(); c--; }
    w = base + 4;    c = GL_CYC_MID; while (c) { SPK=1; tmp=w; wait_cycles(); SPK=0; tmp=w; wait_cycles(); c--; }
    w = base + 8;    c = GL_CYC_LO;  while (c) { SPK=1; tmp=w; wait_cycles(); SPK=0; tmp=w; wait_cycles(); c--; }
    w = base + 12;   c = GL_CYC_DEEP;while (c) { SPK=1; tmp=w; wait_cycles(); SPK=0; tmp=w; wait_cycles(); c--; }

    tmp = TANK_GAP_WAIT; wait_cycles();
}

/* ------- Motor nach Regeln setzen ------- */
static void motor_update(void)
{
    /* Motor EIN nur wenn: power_on==1 UND NICHT tank_on */
    if (power_on) {
        if (tank_on) MOTOR = 0; else MOTOR = 1;
    } else {
        MOTOR = 0;
    }
}

/* ===================================================== */

void FPPA0 (void)
{
    .ADJUST_IC  SYSCLK=IHRC/4

    /* I/O-Richtungen (ohne PADIER) */
    PAC.3 = 1;     /* SPK out  */
    PAC.0 = 1;     /* MOTOR out*/
    PAC.6 = 0;     /* PWR in   */
    PAC.7 = 0;     /* TANK in  */
    PAC.4 = 0;     /* REED in  */

    /* Pull-Ups für Eingänge */
    PAPH.6 = 1; PAPH.7 = 1; PAPH.4 = 1;

    SPK = 0; MOTOR = 0;

    /* Init */
    lfsr = 0xA7;

    power_on = 0; pwr_block = 0;

    reed_cnt = 0; reed_state = 0; reed_edge = 0; reed_wd = 0;

    tank_on = 0; tank_period = TANK_PERIOD_MAX; tank_ramp_div = 0;

    while (1)
    {
        /* Bedienung einlesen/ableiten */
        power_button_update();
        reed_update();
        tank_ramp_tick();

        /* TANK: Sound IMMER erlauben (unabhängig von power_on) */
        if (tank_on) {
            tank_bubble();
        }

        if (power_on) {
            /* Watchdog hochzählen (gegen Stillstand ~4 s) */
            if (reed_wd < 65535) reed_wd++;

            /* Reed-Impuls → 1–2 PUFFs; nur auf Flanke */
            if (reed_edge) {
                reed_wd = 0;             /* Bewegung erkannt → Watchdog reset */
                do_puffs_from_reed();
            }

            /* Auto-Off, wenn zu lange kein Reed-Impuls */
            if (reed_wd > REED_WD_LIMIT) {
                power_on = 0;
                SPK = 0;
            }
        } else {
            /* Aus → stumm (Tanken darf trotzdem blubbern), kleine Entlastungswarte */
            if (!tank_on) { SPK = 0; tmp = 40; wait_cycles(); }
        }

        /* Motor-Logik zuletzt anwenden */
        motor_update();
    }
}

void Interrupt (void)
{
    /* keine ISR nötig; Stub bleibt für später */
    pushaf;
    if (Intrq.T16) { Intrq.T16 = 0; }
    popaf;
}
