/* SPDX-License-Identifier: GPL-3.0-or-later */
/* What makes the sound: Paula on the Amiga, nothing on the Mac. */
#ifndef SOUNDDEV_H
#define SOUNDDEV_H

/* How many samples can play at once; 0 if there is no sound. */
int  sounddev_open(void);
void sounddev_close(void);

/* pcm: 8 bits, unsigned. rate: samples per second. loops: 0 is forever.
   vol: 0 to 127. pan: 1 to 127, 64 is the middle. */
bool sounddev_play(int channel, const uchar *pcm, int len, int rate, int loops, int vol, int pan);
void sounddev_set(int channel, int vol, int pan);
void sounddev_stop(int channel);
bool sounddev_busy(int channel);

#endif
