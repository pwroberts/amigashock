/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Turns all of the game's music into files for musplay.c: for MakeMusic, and for the game when it starts. */
#ifndef MAKEALL_H
#define MAKEALL_H

enum { TUNE_BEGINS, TUNE_MADE, TUNE_NOT_THERE, TUNE_FAILED, TUNE_NOT_WRITTEN };

struct makeall {
   const char *dir;              /* has the files, or a SOUND or SBLASTER in it has them; the .mus files go to it */
   int force;                    /* those that are there already as well */
   int verbose, no_plans;        /* see convert.h */
   long notes;
   void (*tune)(int number, int of, const char *file, const char *title, int what);      /* number: from 1 */
   void (*progress)(int done, int of);                                                   /* of the tune */
   int (*allowed)(void);         /* 0 stops it; what is finished stays */
   int made, had, failed;        /* how many: the result */
};

/* How many could be made and aren't there yet. */
int makeall_missing(const char *dir);
/* False if there are no instruments, so nothing can be made. */
int makeall(struct makeall *m);

#endif
