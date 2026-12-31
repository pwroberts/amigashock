/* SPDX-License-Identifier: GPL-3.0-or-later */
/* See makeall.h. */

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "musfile.h"
#include "convert.h"
#include "makeall.h"

/* In about the order that they are heard in, so that one who doesn't wait for all has the first ones. */
static const struct { const char *file, *title; } tunes[] = {
   { "titloop", "Main menu" }, { "thm1", "Medical" }, { "thm7", "Elevator" }, { "thm3", "Research and Storage" },
   { "thm0", "Maintenance and Flight deck" }, { "thm4", "Reactor and Engineering" }, { "thm2", "Executive" }, { "thm10", "Cyberspace" },
   { "thm5", "Groves" }, { "thm6", "Security and Bridge" }, { "endloop", "Credits" } };
#define TUNES ((int)(sizeof(tunes) / sizeof(tunes[0])))

static const char *slash(const char *dir)
{
   size_t n = strlen(dir);

   return n > 0 && dir[n - 1] != ':' && dir[n - 1] != '/' ? "/" : "";
}

/* The CD has the names in capitals, and on some machines that matters. */
static unsigned char *load(const char *dir, const char *name, const char *end, long *len, bool only_look)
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
         snprintf(path, sizeof(path), "%s%s%s%s", dir, slash(dir), places[i], file);
         f = fopen(path, "rb");
         if (f == NULL)
            continue;
         if (only_look) {
            fclose(f);
            return (unsigned char *)places;
         }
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

int makeall_missing(const char *dir)
{
   char path[300];
   long len;
   int n = 0;

   for (int i = 0; i < TUNES; i++) {
      snprintf(path, sizeof(path), "%s%s%s.mus", dir, slash(dir), tunes[i].file);
      if (!there(path) && load(dir, tunes[i].file, "xmi", &len, true) != NULL)
         n++;
   }
   return n > 0 && load(dir, "cit", "opl", &len, true) != NULL ? n : 0;
}

int makeall(struct makeall *m)
{
   struct mus_settings how = { .room = 340000, .progress = m->progress, .allowed = m->allowed, .verbose = m->verbose, .notes = m->notes,
                               .no_plans = m->no_plans };
   long opl_len;
   unsigned char *opl = load(m->dir, "cit", "opl", &opl_len, false);

   m->made = m->had = m->failed = 0;
   if (opl == NULL)
      return 0;
   for (int i = 0; i < TUNES && (m->allowed == NULL || m->allowed()); i++) {
      long xmi_len, table_len = 0, size;
      unsigned char *xmi, *table, *out = NULL;
      char path[300], unfinished[300];
      int what = TUNE_MADE;
      bool written;
      FILE *f;

      snprintf(path, sizeof(path), "%s%s%s.mus", m->dir, slash(m->dir), tunes[i].file);
      snprintf(unfinished, sizeof(unfinished), "%s%s%s.tmp", m->dir, slash(m->dir), tunes[i].file);
      if (!m->force && there(path)) {
         m->had++;
         continue;
      }
      m->tune(i + 1, TUNES, tunes[i].file, tunes[i].title, TUNE_BEGINS);
      f = fopen(unfinished, "wb");         /* before all the work */
      xmi = load(m->dir, tunes[i].file, "xmi", &xmi_len, false);
      table = load(m->dir, tunes[i].file, "bin", &table_len, false);
      size = xmi == NULL || f == NULL ? 0 : mus_convert(xmi, xmi_len, table, table_len, opl, opl_len, &how, &out);
      if (xmi == NULL)
         what = TUNE_NOT_THERE;
      else if (f == NULL)
         what = TUNE_NOT_WRITTEN;
      else if (size == 0)
         what = TUNE_FAILED;
      else {                               /* under its name only when it is complete */
         written = fwrite(out, 1, size, f) == (size_t)size;
         if (fclose(f) != 0)
            written = false;
         f = NULL;
         if (written) {
            remove(path);
            written = rename(unfinished, path) == 0;
         }
         if (!written)
            what = TUNE_NOT_WRITTEN;
      }
      if (f != NULL)
         fclose(f);
      if (what != TUNE_MADE)
         remove(unfinished);
      free(xmi);
      free(table);
      free(out);
      if (what == TUNE_MADE)
         m->made++;
      else
         m->failed++;
      m->tune(i + 1, TUNES, tunes[i].file, tunes[i].title, what);
   }
   mus_forget();
   free(opl);
   return 1;
}
