/* SPDX-License-Identifier: GPL-3.0-or-later */
/* MakeMusic: turns the music of the player's own copy of the game into what the Amiga's sound chip can play.
   Reads THM*.XMI, THM*.BIN, TITLOOP.XMI, ENDLOOP.XMI and CIT.OPL, and writes thm*.mus, titloop.mus and endloop.mus beside them.

   makemusic [-f] [-v] [directory]        without -f, only what isn't there yet
                                          -n: without plans.h, -p: prints what it is made from */

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "musfile.h"
#include "convert.h"

#ifdef __amigaos__
#include <proto/exec.h>
#include <proto/dos.h>
#include <dos/dos.h>
static const char version[] __attribute__((used)) = "$VER: MakeMusic 1.0 (31.12.2026)";
unsigned long __stack = 32768;

static int allowed(void) { return !(SetSignal(0, 0) & SIGBREAKF_CTRL_C); }
#else
static int allowed(void) { return 1; }
#endif

static const char *const names[] = { "titloop", "endloop", "thm0", "thm1", "thm2", "thm3", "thm4", "thm5", "thm6", "thm7", "thm10" };
#define NAMES ((int)(sizeof(names) / sizeof(names[0])))

static const char *dir = "data";
static int shown;

/* The CD has the names in capitals, and on some machines that matters. */
static unsigned char *load(const char *name, const char *end, long *len)
{
   static const char *const places[] = { "", "sblaster/", "SBLASTER/", "sound/", "SOUND/", "sound/sblaster/", "SOUND/SBLASTER/" };
   char path[300], file[24];

   for (int up = 0; up < 2; up++)
      for (int i = 0; i < (int)(sizeof(places) / sizeof(places[0])); i++) {
         FILE *f;
         unsigned char *d;

         snprintf(file, sizeof(file), "%s.%s", name, end);
         for (char *c = file; up && *c; c++)
            if (*c >= 'a' && *c <= 'z')
               *c -= 32;
         snprintf(path, sizeof(path), "%s%s%s%s", dir, dir[0] && dir[strlen(dir) - 1] != ':' && dir[strlen(dir) - 1] != '/' ? "/" : "",
                  places[i], file);
         f = fopen(path, "rb");
         if (f == NULL)
            continue;
         fseek(f, 0, SEEK_END);
         *len = ftell(f);
         rewind(f);
         d = *len > 0 ? malloc(*len) : NULL;
         if (d != NULL && fread(d, 1, *len, f) != (size_t)*len) {
            free(d);
            d = NULL;
         }
         fclose(f);
         if (d != NULL)
            return d;
      }
   return NULL;
}

static bool there(const char *path)
{
   unsigned char head[6];
   FILE *f = fopen(path, "rb");
   bool ok = f != NULL && fread(head, 1, 6, f) == 6 && memcmp(head, "SSMU", 4) == 0 && head[4] == 0 && head[5] == MUS_VERSION;

   if (f != NULL)
      fclose(f);
   return ok;
}

static void progress(int done, int of)
{
   int dots = done * 40 / of;

   while (shown < dots) {
      putchar('.');
      shown++;
   }
   fflush(stdout);
}

int main(int argc, char **argv)
{
   struct mus_settings how = { 340000, progress, allowed, 0 };
   unsigned char *opl;
   long opl_len;
   bool force = false;
   int made = 0, had = 0, failed = 0;

   for (int i = 1; i < argc; i++)
      if (strcmp(argv[i], "-f") == 0)
         force = true;
      else if (strcmp(argv[i], "-v") == 0)
         how.verbose = 1;
      else if (strcmp(argv[i], "-p") == 0)
         how.verbose = 2;
      else if (strcmp(argv[i], "-n") == 0)
         how.no_plans = 1;
      else
         dir = argv[i];
   opl = load("cit", "opl", &opl_len);
   if (opl == NULL) {
      printf("CIT.OPL isn't in \"%s\". Copy the game's music files there first: see README.txt.\n", dir);
      return 10;
   }
   for (int i = 0; i < NAMES && allowed(); i++) {
      long xmi_len, table_len = 0, size;
      unsigned char *xmi, *table, *out = NULL;
      char path[300];
      FILE *f;

      snprintf(path, sizeof(path), "%s%s%s.mus", dir, dir[0] && dir[strlen(dir) - 1] != ':' && dir[strlen(dir) - 1] != '/' ? "/" : "", names[i]);
      if (!force && there(path)) {
         had++;
         continue;
      }
      xmi = load(names[i], "xmi", &xmi_len);
      table = load(names[i], "bin", &table_len);
      printf("%2d of %d: %-8s", i + 1, NAMES, names[i]);
      fflush(stdout);
      shown = 0;
      size = xmi == NULL ? 0 : mus_convert(xmi, xmi_len, table, table_len, opl, opl_len, &how, &out);
      free(xmi);
      free(table);
      f = size > 0 ? fopen(path, "wb") : NULL;
      if (f != NULL && fwrite(out, 1, size, f) == (size_t)size && fclose(f) == 0) {
         printf(" done\n");
         made++;
      } else {
         if (f != NULL)
            remove(path);
         printf(xmi == NULL ? " isn't there\n" : size == 0 ? " failed (not enough memory, or not the file it should be)\n" : " can't be written\n");
         failed++;
      }
      free(out);
   }
   free(opl);
   printf("%d made, %d there already, %d failed.\n", made, had, failed);
   return failed || !allowed() ? 5 : 0;
}
