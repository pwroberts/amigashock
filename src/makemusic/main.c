/* SPDX-License-Identifier: GPL-3.0-or-later */
/* MakeMusic: turns the music of the player's own copy of the game into what the Amiga's sound chip can play.
   Reads THM*.XMI, THM*.BIN, TITLOOP.XMI, ENDLOOP.XMI and CIT.OPL, and writes thm*.mus, titloop.mus and endloop.mus beside them.

   makemusic [-f] [-v] [directory]        without -f, only what isn't there yet
                                          -n: without plans.h, -p: prints what it is made from */

#include <stdio.h>
#include <string.h>
#include "makeall.h"

#ifdef __amigaos__
#include <proto/exec.h>
#include <proto/dos.h>
#include <dos/dos.h>
static const char version[] __attribute__((used)) = "$VER: MakeMusic 1.1 (31.12.2026)";
unsigned long __stack = 32768;

static int allowed(void) { return !(SetSignal(0, 0) & SIGBREAKF_CTRL_C); }
#else
static int allowed(void) { return 1; }
#endif

static int shown;

static void progress(int done, int of)
{
   int dots = done * 40 / of;

   while (shown < dots) {
      putchar('.');
      shown++;
   }
   fflush(stdout);
}

static void tune(int number, int of, const char *file, const char *title, int what)
{
   static const char *const results[] = { [TUNE_MADE] = "done", [TUNE_NOT_THERE] = "isn't there",
      [TUNE_FAILED] = "failed (not enough memory, or not the file it should be)", [TUNE_NOT_WRITTEN] = "can't be written" };

   if (what == TUNE_BEGINS) {
      printf("%2d of %d: %-28s", number, of, title);
      shown = 0;
   } else
      printf(" %s\n", results[what]);
   fflush(stdout);
}

int main(int argc, char **argv)
{
   struct makeall m = { .dir = "data", .notes = 1500000, .tune = tune, .progress = progress, .allowed = allowed };

   for (int i = 1; i < argc; i++)
      if (strcmp(argv[i], "-f") == 0)
         m.force = 1;
      else if (strcmp(argv[i], "-v") == 0)
         m.verbose = 1;
      else if (strcmp(argv[i], "-p") == 0)
         m.verbose = 2;
      else if (strcmp(argv[i], "-n") == 0)
         m.no_plans = 1;
      else
         m.dir = argv[i];
   if (!makeall(&m)) {
      printf("CIT.OPL isn't in \"%s\". Copy the game's music files there first: see README.txt.\n", m.dir);
      return 10;
   }
   printf("%d made, %d there already, %d failed.\n", m.made, m.had, m.failed);
   return m.failed || !allowed() ? 5 : 0;
}
