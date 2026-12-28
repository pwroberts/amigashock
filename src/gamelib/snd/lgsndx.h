/* SPDX-License-Identifier: GPL-3.0-or-later
   Based on the Mac source, Copyright (C) 2015-2018 Night Dive Studios, LLC. */
/* Digital sound: the interface that the game uses, without the drivers of the PC or
   the Mac. See src/game/port/sound.c. */

#ifndef __LGSNDX_H
#define __LGSNDX_H

#include "lg.h"

typedef struct snd_digi_parms
{
   uchar    pan;        /* 1 is left, 64 the middle, 127 right */
   uchar    pri;
   ushort   vol;        /* up to 127 */
   uchar    flags;
   int      snd_ref;
   int      loops;      /* 0: until it's stopped */
   longptr  data;       /* where it is: see set_sample_pan_gain */
   int      len;
} snd_digi_parms;

/* Called when a sample is done. */
extern void (*snd_finish)(snd_digi_parms *dprm);
extern int  snd_error;

/* The samples that can play at once. */
extern snd_digi_parms _snd_smp_prm[];
extern int            _snd_smp_cnt;

int  snd_start_digital(void);
int  snd_stop_digital(void);

/* smp: a Creative Voice File, which has to stay where it is until snd_finish.
   Returns the number of the sample, or SND_PERROR. */
int  snd_sample_play(int snd_ref, int len, uchar *smp, snd_digi_parms *dprm);
bool snd_sample_busy(int hnd_id);
void snd_end_sample(int hnd_id);
void snd_kill_all_samples(void);
int  snd_find_free_handle(uchar smp_pri, bool check_only);
snd_digi_parms *snd_sample_parms(int hnd_id);
void snd_sample_reload_parms(snd_digi_parms *sdp);

#define SND_DEF_PRI     0x3f
#define SND_DEF_PAN     64
#define SND_FLG_INUSE   0x08
#define SND_MAX_SAMPLES 8

#define SND_OK              0
#define SND_OUT_OF_MEMORY   2
#define SND_NO_DRIVER       3
#define SND_NO_HANDLE       0x0200
#define SND_PERROR          -1

/* How many samples may play at once, and whether left and right are swapped. */
void snd_set_digital_channels(int count);
extern uchar snd_stereo_reverse;

#endif
