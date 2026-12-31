/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The main program.

     shock [-data directory] [-fast] [-convert] [-script file] [saved game]

   -fast leaves out the title screens. -convert makes the music's files with a script too, for tests. */

#include "wrapper.h"
#include "setup.h"
#include "script.h"
#include "shock.h"
#include "makemus.h"

const char *platform_open(void);
void platform_close(void);
void platform_complain(const char *text);

int main(int argc, char **argv)
{
   const char *data = "data", *save = NULL, *problem;

   for (int i = 1; i < argc; i++)
      if (strcmp(argv[i], "-fast") == 0)
         shock_fast_start = TRUE;
      else if (strcmp(argv[i], "-convert") == 0)
         makemus_test = TRUE;
      else if (strcmp(argv[i], "-data") == 0 && i + 1 < argc)
         data = argv[++i];
      else if (strcmp(argv[i], "-script") == 0 && i + 1 < argc) {
         if (!script_open(argv[++i])) {
            printf("can't open %s\n", argv[i]);
            return 20;
         }
         shock_fast_start = TRUE;
      } else
         save = argv[i];

   problem = platform_open();
   if (problem != NULL) {
      platform_complain(problem);
      return 20;
   }
   atexit(platform_close);
   ResInit();
   ResAddPath(data);
   makemus_dir = data;
   shock_init();
   if (save != NULL && shock_load_game(save) != OK) {
      platform_complain("can't load the saved game");
      return 20;
   }
   shock_loop();
   if (script_running())
      printf(script_failed() ? "GAME FAILED\n" : "GAME DONE\n");
   return script_failed() ? 20 : 0;
}
