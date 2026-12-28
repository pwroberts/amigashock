/* SPDX-License-Identifier: GPL-3.0-or-later
   Based on the Mac source, Copyright (C) 2015-2018 Night Dive Studios, LLC. */
/* The player for the background music. There is none yet: MacTuneInit fails, and then
   the game turns its music off. */
#ifndef MACTUNE_H
#define MACTUNE_H

extern Boolean gTuneDone;        /* a tune has finished */
extern Boolean gReadyToQueue;    /* time to choose the next one */

int  MacTuneInit(void);          /* 0 if it worked */
void MacTuneShutdown(void);
int  MacTuneLoadTheme(int theme);   /* 1 if it worked */
void MacTuneStartCurrentTheme(void);
void MacTuneKillCurrentTheme(void);
void MacTuneQueueTune(int tune);
void MacTunePrimeTimer(void);

void MacTuneSetVolume(int percent);

#endif
