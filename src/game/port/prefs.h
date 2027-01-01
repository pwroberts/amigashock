/* SPDX-License-Identifier: GPL-3.0-or-later
   Based on the Mac source, Copyright (C) 2015-2018 Night Dive Studios, LLC. */
/* Choices that belong to the machine, not to a saved game. */
#ifndef PREFS_H
#define PREFS_H

typedef struct
{
   short   goMsgLength;      /* 0: normal, 1: brief */
   Boolean goPopupLabels;
   Boolean goOnScreenHelp;
   short   goLanguage;       /* 0: English */
   Boolean soBackMusic;
   Boolean soSoundFX;
   short   soMusicVolume;
   short   doDetail;         /* 0 to 3 */
   Boolean doWidePixels;     /* the 3d view with half as many pixels across */
   short   doTextures;       /* 0: by the free memory, 1: 64x64, 2: 128x128 */
   short   doPlainFrom;      /* walls and floors this many tiles away and farther have one colour; 0: none */
   short   doDrawDistance;   /* nothing is drawn beyond this many tiles; 0: all that is in sight */
   Boolean doKeepView;       /* the 3d view is not drawn again while nothing in it changes */
   Boolean doFps;            /* frames per second at the top left */
   Boolean doForce15kHz;     /* always a 15 kHz screen, even if the Workbench uses a 31 kHz one */
   short doAkiko;            /* the CD32's Akiko chip for the bitplanes: 0 never, 1 if it is faster, 2 always */
   short doRtg;              /* a graphics card: 0 never, 1 if the Workbench is on it or there is no AGA, 2 always */
   short doRtgWidth;         /* and there only modes of this width; 0: the best one */
   Boolean doForcePal;       /* a 50 Hz screen; else it has 60 Hz, as on the PC (nearly: 70) */
} ShockPrefs;

extern ShockPrefs gShockPrefs;

void LoadPrefs(void);
void SavePrefs(void);

#endif
