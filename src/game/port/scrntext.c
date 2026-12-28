/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Pages of text from a string resource: the credits and the list of keys. The PC version's
   own code for this isn't in the source. What the marks in the text do was worked out from
   its pictures:

     ^N      a new page
     ^L4     go on at line 4 (from 0 to 9)
     ^1      one column in the middle, ^2 two next to the middle, ^4 four
     ^S      leaves out a line
     ^H ^h   the next row is a heading, ^T a title: underlined and with more space below;
             ^c does the same without the line, also for the rest of a row
     ^p      a short pause, ^P a long one, ^W waits for a key
     ^C5A    a color, ^B0 the background picture
     ^G      seems to do nothing by itself
     ^E      the end
*/

#include "tools.h"
#include "gamestrn.h"
#include "keydefs.h"
#include "colors.h"
#include "faketime.h"
#include "gamescr.h"
#include "cybstrng.h"
#include "hotkey.h"
#include "mouse.h"
#include "kb.h"
#include "kbcook.h"
#include "status.h"
#include "loops.h"
#include "mainloop.h"
#include "fullscrn.h"
#include "screen.h"
#include "shock.h"
#include "scrntext.h"

#define SHORT_PAUSE   (CIT_CYCLE / 2)
#define LONG_PAUSE    (CIT_CYCLE * 9)
#define MARGIN        10             /* on all sides */
#define GAP           10             /* from the middle to the columns next to it */
#define BELOW_HEADING 4

enum { PLAIN, UNDERLINED, UNDERLINED_TWICE };

static struct {
   Id font, text;
   int color, next, column, columns;
   short y, line;
   int heading;
   bool space_below;
   long until;          /* when a pause is over, or 0; -1 for one that only a key ends */
   bool long_pause;
} st;

static void next_row(void)
{
   st.column = 0;
   st.y += st.line;
   if (st.space_below)
      st.y += BELOW_HEADING;
   st.space_below = FALSE;
   st.heading = PLAIN;
}

static void text_at(char *s)
{
   short w, h, x;
   short middle = SCREEN_W / 2;

   gr_string_size(s, &w, &h);
   if (st.columns == 1)
      x = middle - w / 2;
   else if (st.columns == 2)
      x = (st.column == 0) ? middle - GAP - w : middle + GAP;
   else
      switch (st.column) {
      case 0:  x = MARGIN; break;
      case 1:  x = middle - GAP - w; break;
      case 2:  x = middle + GAP; break;
      default: x = SCREEN_W - MARGIN - w; break;
      }
   gr_set_fcolor(st.color);
   gr_string(s, x, st.y);
   if (st.heading != PLAIN)
      gr_hline(x, st.y + st.line, x + w);
   if (st.heading == UNDERLINED_TWICE)
      gr_hline(x + 1, st.y + st.line + 1, x + w - 1);
   if (++st.column == st.columns)
      next_row();
}

/* Both digits of a color. */
static int hex(const char *s)
{
   int n = 0;

   for (int i = 0; i < 2 && isxdigit((uchar)s[i]); i++)
      n = n * 16 + (isdigit((uchar)s[i]) ? s[i] - '0' : toupper(s[i]) - 'A' + 10);
   return n;
}

/* Returns FALSE at the end of the text. */
static bool marks(const char *s)
{
   while (*++s != 0) {
      if (strchr("NL124S", *s) != NULL && st.column != 0)
         next_row();
      switch (*s) {
      case 'N':
         gr_clear(0);
         st.y = MARGIN;
         st.columns = 1;
         break;
      case 'L':
         if (isdigit((uchar)s[1]))
            st.y = MARGIN + (*++s - '0') * st.line;
         break;
      case '1': case '2': case '4': st.columns = *s - '0'; break;
      case 'S': st.y += st.line; break;
      case 'H': st.heading = UNDERLINED_TWICE; st.space_below = TRUE; break;
      case 'h':
      case 'T': st.heading = UNDERLINED; st.space_below = TRUE; break;
      case 'c': st.heading = PLAIN; st.space_below = TRUE; break;
      case 'p':
         st.until = max(st.until, *tmd_ticks) + SHORT_PAUSE;
         st.long_pause = FALSE;
         break;
      case 'P': st.until = *tmd_ticks + LONG_PAUSE; st.long_pause = TRUE; break;
      case 'W': st.until = -1; st.long_pause = TRUE; break;
      case 'C':
         st.color = hex(s + 1);
         s += 2;
         break;
      case 'B':
         draw_hires_resource_bm(REF_IMG_bmTriLogoBack, (SCREEN_W - res_bm_width(REF_IMG_bmTriLogoBack)) / 2,
                                (SCREEN_H - res_bm_height(REF_IMG_bmTriLogoBack)) / 2);
         s++;
         break;
      case 'E': return FALSE;
      }
   }
   return TRUE;
}

void *scrntext_init(Id font, int color, Id text)
{
   short w;

   memset(&st, 0, sizeof(st));
   st.font = font;
   st.text = text;
   st.color = color;
   st.columns = 1;
   gr_set_font((grs_font *)ResLock(font));
   gr_string_size("X", &w, &st.line);
   st.line += 2;
   uiHideMouse(NULL);
   gr_clear(0);
   return &st;
}

/* To be called again and again. A key or a button (input is not 0) goes on to the next page.
   Returns FALSE at the end. */
bool scrntext_advance(void *screen, int input)
{
   if ((input & 0xff) == KEY_ESC && input > 0)
      return FALSE;
   if (st.until != 0) {
      if (input == 0 && (st.until < 0 || *tmd_ticks < st.until))
         return TRUE;
      st.until = 0;
   }
   gr_set_font((grs_font *)ResGet(st.font));
   while (st.until == 0) {
      char *s;

      if (st.next >= ResNumRefs(st.text))
         return FALSE;
      s = get_temp_string(MKREF(st.text, st.next++));
      if (s == NULL)
         return FALSE;
      if (s[0] != '^')
         text_at(s);
      else if (!marks(s))
         return FALSE;
      if (input != 0 && !st.long_pause)
         st.until = 0;                 /* on the way to the next page */
   }
   return TRUE;
}

void scrntext_free(void *screen)
{
   ResUnlock(st.font);
   uiShowMouse(NULL);
}

/* The list of keys. */

bool keyhelp_on = FALSE;

bool keyhelp_hotkey_func(short keycode, ulong context, void *data)
{
   keyhelp_on = TRUE;                  /* for the game loop */
   return TRUE;
}

void keyhelp_show(void)
{
   void *screen;
   int input = 0;

   keyhelp_on = FALSE;
   status_bio_end();
   gr_push_canvas(grd_screen_canvas);
   screen = scrntext_init(RES_smallTechFont, GREEN_BASE + 4, RES_keyhelp);
   uiFlush();
   while (scrntext_advance(screen, input)) {
      ushort key;
      mouse_event me;

      input = 0;
      tight_loop(FALSE);
      shock_show();
      if (mouse_next(&me) == OK && (me.type == MOUSE_LDOWN || me.type == MOUSE_RDOWN))
         input = -1;
      if (kb_get_cooked(&key) && (key & KB_FLAG_DOWN))
         input = key;
   }
   scrntext_free(screen);
   gr_pop_canvas();
   uiFlush();
   if (!full_game_3d) {
      screen_draw();
      status_bio_start();
   }
   chg_set_flg(_current_3d_flag);
}
