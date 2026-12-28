/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Plays the sound of one movie resource while the game goes on. */
#ifndef ALOGDEV_H
#define ALOGDEV_H

/* FALSE if it can't: no sound, or the file or the resource isn't there. */
bool alogdev_play(const char *file, Id id, int volume);
void alogdev_stop(void);
bool alogdev_busy(void);

/* For tests: waits until the log has really been heard. Returns how long it took since it
   started, in milliseconds, or 0. */
long alogdev_wait(void);

/* For tests: how often the sound ran out in the middle, as alogdev_busy was called too late. */
int alogdev_gaps(void);

#endif
