#include "extern.h"

/* ==== Konstanten für .Delay (nur =>, reine Konstanten) ==== */
/* System_Clock kommt aus extern.h (EQU 4000000). */
FPPA_Duty   => _SYS(INC.FPPA_NUM);                 /* 1 oder 2 */
FPPA_Clock  => System_Clock / FPPA_Duty;
MS_Delay    => (FPPA_Clock + 500) / 1000;          /* grob ~1 ms */

/* Rausch-Schrittzeiten für die PUFF-Hüllkurve */
NS0 => 4;      /* Attack schnell   */
NS1 => 6;
NS2 => 8;
NS3 => 12;     /* Decay langsamer  */

/* --- 8-bit "Glug" – Tonleiter (halbperioden) --- */
/* Frequenzen (Hz) -> Half-Periods in CPU-Zyklen: */
GL0_HZ   => 1400;
GL1_HZ   => 1100;
GL2_HZ   => 900;
GL3_HZ   => 700;
GL4_HZ   => 520;
GL5_HZ   => 400;

/* Half-Periods (nur Konstanten → .Delay-tauglich) */
GL0_HALF => FPPA_Clock / (2 * GL0_HZ);
GL1_HALF => FPPA_Clock / (2 * GL1_HZ);
GL2_HALF => FPPA_Clock / (2 * GL2_HZ);
GL3_HALF => FPPA_Clock / (2 * GL3_HZ);
GL4_HALF => FPPA_Clock / (2 * GL4_HZ);
GL5_HALF => FPPA_Clock / (2 * GL5_HZ);

/* Zyklen je Note (wie lange der Ton gehalten wird) */
GL0_CYC  => 18;
GL1_CYC  => 16;
GL2_CYC  => 14;
GL3_CYC  => 12;
GL4_CYC  => 10;
GL5_CYC  =>  8;

/* Pause zwischen "Blubbs" (ms) */
GLUG_GAP_MS => 25;

/* --- längere Puff-Hüllkurve (mehr „Zisch“) --- */
PUFF0_TICKS => 90;     /* NS0 */
PUFF1_TICKS => 90;     /* NS1 */
PUFF2_TICKS => 120;    /* NS2 */
PUFF3_TICKS => 160;    /* NS3 */



/* Bitmasken (keine ~, ^= etc. nötig) */
MASK_MOTOR  => 0x01;   /* PA0 */
MASK_AUDIO  => 0x08;   /* PA3 */
MASK_START  => 0x40;   /* PA6 (neu) */
MASK_FUEL   => 0x80;   /* PA7 (neu) */

/* für „Bit löschen“ weiterverwenden: */
CLEAR_MOTOR_MASK => 0xFE;   /* ~PA0 */
CLEAR_AUDIO_MASK => 0xF7;   /* ~PA3 */


/* === Galois-LFSR Taps: x^16 + x^14 + x^13 + x^11 + 1 === */
LFSR_TAPS => 0xB400;

void FPPA0 (void)
{
    .ADJUST_IC  SYSCLK=IHRC/4     // System_Clock = 4 MHz (passt zu extern.h)

    /* ---------- GPIO ---------- */
    /* Digitale Eingänge aktivieren */
    PADIER = 0xFF;

	/* PAC: 1=Output, 0=Input — PA0/PA3 Out, alle anderen In */
	PAC = 0x09;                  /* 0000 1001b */

	/* Pull-Ups jetzt für PA6 und PA7 */
	PAPH = PAPH | 0x40;          /* PA6 */
	PAPH = PAPH | 0x80;          /* PA7 */

    /* Outputs initial low */
    PA = PA & CLEAR_MOTOR_MASK;
    PA = PA & CLEAR_AUDIO_MASK;

    /* ---------- lokale Variablen ---------- */
    WORD lfsr;      /* 16-bit LFSR-Zustand */
    BYTE motor_on;  /* 0/1 */
    BYTE tmp;       /* Hilfsbyte */
    BYTE i, j, k;   /* Zähler */

    /* LFSR-Seed (≠0) */
    lfsr     = 0xA5ED;
    motor_on = 0;

    /* ===== kurzer Start-Hiss (sanftes Rauschen) ===== */
    i = 6;
    while (i) {
        k = 80;
        while (k) {
            /* Galois-LFSR Schritt */
            tmp = lfsr & 1;
            lfsr = lfsr >> 1;
            if (tmp) { lfsr = lfsr ^ LFSR_TAPS; }

            /* aktuelles Rausch-Bit ausgeben */
            tmp = lfsr & 1;
            if (tmp) { PA = PA | MASK_AUDIO; } else { PA = PA & CLEAR_AUDIO_MASK; }
            .Delay NS1;
            k--;
        }
        i--;
    }
    PA = PA & CLEAR_AUDIO_MASK;

    /* ============================ MAIN LOOP ============================ */
    while (1)
    {
        /* ---------- START/STOP (PA1, gedrückt = 0) ---------- */
        tmp = PA & MASK_START;
        if (tmp == 0) {
            /* Debounce */
            .Delay MS_Delay;
            .Delay MS_Delay;
            tmp = PA & MASK_START;
            if (tmp == 0) {
                if (motor_on) {
                    motor_on = 0;
                    PA = PA & CLEAR_MOTOR_MASK;   /* Motor AUS */

                    /* Hiss Stop: NS2 -> NS3 */
                    i = 3; while (i) {
                        k = 60; while (k) {
                            tmp = lfsr & 1; lfsr = lfsr >> 1; if (tmp) { lfsr = lfsr ^ LFSR_TAPS; }
                            tmp = lfsr & 1; if (tmp) { PA = PA | MASK_AUDIO; } else { PA = PA & CLEAR_AUDIO_MASK; }
                            .Delay NS2; k--;
                        }
                        i--;
                    }
                    i = 2; while (i) {
                        k = 60; while (k) {
                            tmp = lfsr & 1; lfsr = lfsr >> 1; if (tmp) { lfsr = lfsr ^ LFSR_TAPS; }
                            tmp = lfsr & 1; if (tmp) { PA = PA | MASK_AUDIO; } else { PA = PA & CLEAR_AUDIO_MASK; }
                            .Delay NS3; k--;
                        }
                        i--;
                    }
                    PA = PA & CLEAR_AUDIO_MASK;
                } else {
                    motor_on = 1;
                    PA = PA | MASK_MOTOR;        /* Motor EIN */

                    /* Hiss Start (kurz, NS1) */
                    i = 4; while (i) {
                        k = 70; while (k) {
                            tmp = lfsr & 1; lfsr = lfsr >> 1; if (tmp) { lfsr = lfsr ^ LFSR_TAPS; }
                            tmp = lfsr & 1; if (tmp) { PA = PA | MASK_AUDIO; } else { PA = PA & CLEAR_AUDIO_MASK; }
                            .Delay NS1; k--;
                        }
                        i--;
                    }
                    PA = PA & CLEAR_AUDIO_MASK;
                }

                /* Warten bis losgelassen */
                /* START: warten bis losgelassen */
				do {
				    .Delay MS_Delay;
				    tmp = PA;
				    tmp = tmp & MASK_START;   /* bitweise UND außerhalb der Bedingung */
				} while (tmp == 0);
            }
        }

		/* ---------- FUEL (PA7, gedrückt = 0): 8-bit Gluckern ---------- */
		tmp = PA & MASK_FUEL;
		if (tmp == 0) {
		    /* Debounce */
		    .Delay MS_Delay; .Delay MS_Delay;
		    tmp = PA & MASK_FUEL;
		    if (tmp == 0) {
		        motor_on = 0;
		        PA = PA & CLEAR_MOTOR_MASK;   /* Motor AUS */
		        PA = PA & CLEAR_AUDIO_MASK;

		        /* so lange gluckern, wie Taste gehalten wird */
		        do {
		            /* ============== eine "Blase" ==============
		               Arpeggio abwärts (NES-like Pulse, 50% Duty)
		               – jede Note: k Zyklen Square @ GLx_HALF   */

		            /* Note 0 */
		            k = GL0_CYC; while (k) {
		                PA = PA | MASK_AUDIO; .Delay GL0_HALF;
		                PA = PA & CLEAR_AUDIO_MASK; .Delay GL0_HALF;
		                k--;
		            }
		            /* Note 1 */
		            k = GL1_CYC; while (k) {
		                PA = PA | MASK_AUDIO; .Delay GL1_HALF;
		                PA = PA & CLEAR_AUDIO_MASK; .Delay GL1_HALF;
		                k--;
		            }
		            /* Note 2 */
		            k = GL2_CYC; while (k) {
		                PA = PA | MASK_AUDIO; .Delay GL2_HALF;
		                PA = PA & CLEAR_AUDIO_MASK; .Delay GL2_HALF;
		                k--;
		            }
		            /* Note 3 */
		            k = GL3_CYC; while (k) {
		                PA = PA | MASK_AUDIO; .Delay GL3_HALF;
		                PA = PA & CLEAR_AUDIO_MASK; .Delay GL3_HALF;
		                k--;
		            }
		            /* Note 4 (dumpfer) */
		            k = GL4_CYC; while (k) {
		                PA = PA | MASK_AUDIO; .Delay GL4_HALF;
		                PA = PA & CLEAR_AUDIO_MASK; .Delay GL4_HALF;
		                k--;
		            }
		            /* Note 5 (sehr dumpf, kurzer Ausklang) */
		            k = GL5_CYC; while (k) {
		                PA = PA | MASK_AUDIO; .Delay GL5_HALF;
		                PA = PA & CLEAR_AUDIO_MASK; .Delay GL5_HALF;
		                k--;
		            }

		            /* kurze Stille zwischen den Blasen */
		            j = GLUG_GAP_MS; while (j) { .Delay MS_Delay; j--; }

		            /* Taste erneut prüfen (UND nicht im while!) */
		            tmp = PA; tmp = tmp & MASK_FUEL;

		        } while (tmp == 0);

		        PA = PA & CLEAR_AUDIO_MASK;

		        /* Sicherheits-„losgelassen“ */
		        do { .Delay MS_Delay; tmp = PA; tmp = tmp & MASK_FUEL; } while (tmp == 0);
		    }
		}



        /* ---------- Laufgeräusch: PUFF-PUFF, solange Motor läuft ---------- */
        if (motor_on) {
            /* PUFF #1 – Attack → Decay */
			/* NS0 */
			i = PUFF0_TICKS; while (i) {
			    tmp = lfsr & 1; lfsr = lfsr >> 1; if (tmp) { lfsr = lfsr ^ LFSR_TAPS; }
			    tmp = lfsr & 1; if (tmp) { PA = PA | MASK_AUDIO; } else { PA = PA & CLEAR_AUDIO_MASK; }
			    .Delay NS0; i--;
			}
			/* NS1 */
			i = PUFF1_TICKS; while (i) {
			    tmp = lfsr & 1; lfsr = lfsr >> 1; if (tmp) { lfsr = lfsr ^ LFSR_TAPS; }
			    tmp = lfsr & 1; if (tmp) { PA = PA | MASK_AUDIO; } else { PA = PA & CLEAR_AUDIO_MASK; }
			    .Delay NS1; i--;
			}
			/* NS2 */
			i = PUFF2_TICKS; while (i) {
			    tmp = lfsr & 1; lfsr = lfsr >> 1; if (tmp) { lfsr = lfsr ^ LFSR_TAPS; }
			    tmp = lfsr & 1; if (tmp) { PA = PA | MASK_AUDIO; } else { PA = PA & CLEAR_AUDIO_MASK; }
			    .Delay NS2; i--;
			}
			/* NS3 – länger für mehr „Zisch“ */
			i = PUFF3_TICKS; while (i) {
			    tmp = lfsr & 1; lfsr = lfsr >> 1; if (tmp) { lfsr = lfsr ^ LFSR_TAPS; }
			    tmp = lfsr & 1; if (tmp) { PA = PA | MASK_AUDIO; } else { PA = PA & CLEAR_AUDIO_MASK; }
			    .Delay NS3; i--;
			}
			PA = PA & CLEAR_AUDIO_MASK;

			PA = PA & CLEAR_AUDIO_MASK;


            /* kurze Stille */
            j = 10; while (j) { .Delay MS_Delay; j--; }

            /* kleine Lücke zwischen den beiden Schlägen */
            j = 20; while (j) { .Delay MS_Delay; j--; }

            /* PUFF #2 – identisch */
			/* Attack schnell (NS0) */
			/* NS0 */
			i = PUFF0_TICKS; while (i) {
			    tmp = lfsr & 1; lfsr = lfsr >> 1; if (tmp) { lfsr = lfsr ^ LFSR_TAPS; }
			    tmp = lfsr & 1; if (tmp) { PA = PA | MASK_AUDIO; } else { PA = PA & CLEAR_AUDIO_MASK; }
			    .Delay NS0; i--;
			}
			/* NS1 */
			i = PUFF1_TICKS; while (i) {
			    tmp = lfsr & 1; lfsr = lfsr >> 1; if (tmp) { lfsr = lfsr ^ LFSR_TAPS; }
			    tmp = lfsr & 1; if (tmp) { PA = PA | MASK_AUDIO; } else { PA = PA & CLEAR_AUDIO_MASK; }
			    .Delay NS1; i--;
			}
			/* NS2 */
			i = PUFF2_TICKS; while (i) {
			    tmp = lfsr & 1; lfsr = lfsr >> 1; if (tmp) { lfsr = lfsr ^ LFSR_TAPS; }
			    tmp = lfsr & 1; if (tmp) { PA = PA | MASK_AUDIO; } else { PA = PA & CLEAR_AUDIO_MASK; }
			    .Delay NS2; i--;
			}
			/* NS3 – länger für mehr „Zisch“ */
			i = PUFF3_TICKS; while (i) {
			    tmp = lfsr & 1; lfsr = lfsr >> 1; if (tmp) { lfsr = lfsr ^ LFSR_TAPS; }
			    tmp = lfsr & 1; if (tmp) { PA = PA | MASK_AUDIO; } else { PA = PA & CLEAR_AUDIO_MASK; }
			    .Delay NS3; i--;
			}
			PA = PA & CLEAR_AUDIO_MASK;



            /* Abstand bis zum nächsten Puff-Paar (später Reed-Sync) */
            j = 80; while (j) { .Delay MS_Delay; j--; }
        }

        // wdreset;    // optional, wenn aktiviert
    }
}