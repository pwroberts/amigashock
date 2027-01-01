/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The preferences, in a text file next to the game. */

#include "prefs.h"

#define PREFS_FILE "shock.cfg"

ShockPrefs gShockPrefs;

static const struct {
   const char *name;
   short *num;
   Boolean *flag;
   short normal, most;
} prefs[] = {
   {"brief_messages", &gShockPrefs.goMsgLength, NULL, 0, 1},
   {"popup_labels", NULL, &gShockPrefs.goPopupLabels, 1, 1},
   {"on_screen_help", NULL, &gShockPrefs.goOnScreenHelp, 1, 1},
   {"language", &gShockPrefs.goLanguage, NULL, 0, 2},
   {"play_music", NULL, &gShockPrefs.soBackMusic, 1, 1},          /* "music" was 0 in all files before there was any */
   {"sound_effects", NULL, &gShockPrefs.soSoundFX, 1, 1},
   {"music_volume", &gShockPrefs.soMusicVolume, NULL, 100, 100},
   {"detail", &gShockPrefs.doDetail, NULL, 3, 3},
   {"wide_pixels", NULL, &gShockPrefs.doWidePixels, 0, 1},
   {"textures", &gShockPrefs.doTextures, NULL, 0, 2},
   {"plain_distance", &gShockPrefs.doPlainFrom, NULL, 0, 32},
   {"draw_distance", &gShockPrefs.doDrawDistance, NULL, 0, 32},
   {"keep_view", NULL, &gShockPrefs.doKeepView, 1, 1},
   {"fps", NULL, &gShockPrefs.doFps, 1, 1},
   {"force_15khz_mode", NULL, &gShockPrefs.doForce15kHz, 0, 1},
   {"use_rtg", &gShockPrefs.doRtg, NULL, 1, 2},
   {"rtg_width", &gShockPrefs.doRtgWidth, NULL, 0, 4096},
   {"use_akiko", &gShockPrefs.doAkiko, NULL, 1, 2},
   {"force_pal_mode", NULL, &gShockPrefs.doForcePal, 0, 1},
};
#define NUM_PREFS (sizeof(prefs) / sizeof(*prefs))

static void set(int i, int value)
{
   value = min(max(value, 0), prefs[i].most);
   if (prefs[i].num != NULL)
      *prefs[i].num = value;
   else
      *prefs[i].flag = value;
}

void LoadPrefs(void)
{
   char name[32];
   int value;
   FILE *f = fopen(PREFS_FILE, "r");

   for (int i = 0; i < NUM_PREFS; i++)
      set(i, prefs[i].normal);
   if (f == NULL)
      return;
   while (fscanf(f, "%31s %d", name, &value) == 2)
      for (int i = 0; i < NUM_PREFS; i++)
         if (strcmp(name, prefs[i].name) == 0)
            set(i, value);
   fclose(f);
}

void SavePrefs(void)
{
   FILE *f = fopen(PREFS_FILE, "w");

   if (f == NULL)
      return;
   for (int i = 0; i < NUM_PREFS; i++)
      fprintf(f, "%s %d\n", prefs[i].name, prefs[i].num != NULL ? *prefs[i].num : *prefs[i].flag);
   fclose(f);
}
