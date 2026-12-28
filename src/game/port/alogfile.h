/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The spoken logs, streamed from their file. Each is a movie resource with only sound. */
#ifndef ALOGFILE_H
#define ALOGFILE_H

/* FALSE if the file or the resource isn't there. Only one can be open. */
bool alogfile_open(const char *file, Id id, long *len, int *rate);
/* The next bytes of the sound, 8 bits, unsigned. Returns how many. */
long alogfile_read(uchar *buf, long size);
void alogfile_close(void);

#endif
