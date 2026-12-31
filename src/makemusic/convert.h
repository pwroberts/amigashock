/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Turns one theme of the game's music into a file for musplay.c. */
#ifndef CONVERT_H
#define CONVERT_H

struct mus_settings {
   long room;                                   /* for the samples, in bytes: they go to chip RAM */
   void (*progress)(int done, int of);          /* or NULL */
   int (*allowed)(void);                        /* or NULL; 0 stops it */
   int verbose;                                 /* 2: prints what plans.h is made from */
   long notes;                                  /* bytes at most for notes that are kept from one tune to the next */
   int no_plans;                                /* works everything out itself */
};

/* xmi: the theme's Sound Blaster version. table: THMn.BIN, or NULL. opl: CIT.OPL. Writes the file to *out (malloc).
   Returns its size, or 0 if the files aren't what they should be or memory runs out. */
long mus_convert(const unsigned char *xmi, long xmi_len, const unsigned char *table, long table_len,
                 const unsigned char *opl, long opl_len, const struct mus_settings *how, unsigned char **out);

/* Frees what was kept. The next tune has to have the same instruments in the same place, or this has to come first. */
void mus_forget(void);

/* For the tests: the notes of a sequence as they are in the XMI file, each with a voice of its own.
   Adds n samples at FM_RATE to out. */
int mus_ideal(const unsigned char *xmi, long xmi_len, const unsigned char *opl, long opl_len, int seq, long n, int *out);

#endif
