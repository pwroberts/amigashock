/* SPDX-License-Identifier: GPL-3.0-or-later
   Based on the Mac source, Copyright (C) 2015-2018 Night Dive Studios, LLC. */
/* The background music: files made by makemus.c (with src/makemusic) from the player's own copy of the game. The names are
   those of the Mac's player, which the game's code calls. Without the files there is no music. */
#ifndef MACTUNE_H
#define MACTUNE_H

extern Boolean gTuneDone;        /* there was nothing to play */
extern Boolean gReadyToQueue;    /* time to choose the next piece */
extern Boolean gReadyForLayer;   /* time to choose what goes over the second half of this one */

#define MUSIC_MENU    20         /* for MacTuneLoadTheme, besides the levels' */
#define MUSIC_CREDITS 21         /* from the menu: the elevator's */
#define MUSIC_ENDING  22         /* the credits after winning */
#define MUSIC_NONE    255

int  MacTuneInit(void);          /* 0 if it worked */
void MacTuneShutdown(void);
int  MacTuneLoadTheme(int theme);   /* 1 if it worked */
void MacTuneStartCurrentTheme(void);
void MacTuneKillCurrentTheme(void);
void MacTuneQueueTune(int tune);
void MacTunePrimeTimer(void);
void MacTuneSetVolume(int percent);

void MacTuneQueue(int tune, int layer);
void MacTuneLayer(int layer);
/* Once per frame: sets the flags above. */
void MacTunePoll(void);
int  MacTunePlaying(void);       /* the piece, MUSIC_NONE for silence, or -1 */
/* Plays one of the three above until something else is played. */
void MacTunePlayAlone(int theme);

extern bool music_in_scripts;    /* scripts have no music, unless they ask for it */

#endif
