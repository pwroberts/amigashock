/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Plays the sound of one movie resource while the game goes on. */
#ifndef ALOGDEV_H
#define ALOGDEV_H

/* FALSE if it can't: no sound, or the file or the resource isn't there. */
bool alogdev_play(const char *file, Id id, int volume);
/* The same for sound from elsewhere: read fills buf and returns how much of it, 0 at the end. piece: how much it is asked
   for at a time. Two pieces wait, so alogdev_busy has to be called at least once while one plays. */
bool alogdev_stream(long (*read)(uchar *buf, long size), int rate, int volume, long piece);
/* How many samples have been heard, if a piece has ended since the last call; else 0. */
long alogdev_heard(void);
void alogdev_stop(void);
bool alogdev_busy(void);

/* For tests: waits until the log has really been heard. Returns how long it took since it
   started, in milliseconds, or 0. */
long alogdev_wait(void);

/* For tests: how often the sound ran out in the middle, as alogdev_busy was called too late. */
int alogdev_gaps(void);

#endif
