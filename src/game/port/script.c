/* SPDX-License-Identifier: GPL-3.0-or-later */
/* A script has one command per line:

     rate N          N ticks of a 280th of a second go by per frame (10 at first); 0: the real time,
                     and then N of run and of others is in 28ths of a second
     load FILE       starts a saved game
     run N           N frames
     down KEY, up KEY, press KEY     a character, or a name from the list below
     mouse X Y B     B: 0, 1 left button, 2 right, 3 both
     shot NAME       writes the picture to NAME.raw, and prints its checksum
     picture FILE    writes it as an IFF picture, for people; and prints its checksum
     film FILE       on the Amiga: writes all that is shown from now on, for tools/film.py; without a name it ends
     hints N         on or off, until a game is loaded; the setting stays as it is
     seen            marks the whole map of this level as seen
     where           prints the player's place
     level N X Y Z   goes to another level, as a teleporter does
     profile start   starts noting where the time goes, on the Amiga (tools/profile.py)
     profile NAME    ends that and writes NAME.prof
     panels          lists the access panels, elevator buttons and puzzles of this level
     hurt N          damages the player
     use ID          uses an object, wherever it is
     turn H          turns the player, in 256ths of a circle
     hear            waits for the end of the spoken log
     meet LEVEL N    goes to where the Nth creature of a level is
     any N, trap N   uses the Nth object of this level, or sets off the Nth trap: for random play
     art             loads the pictures of what the player has: "give" doesn't, and a level only does it at its start
     apply TRIPLE    uses an item, as a double click on its line does; a grenade is then live in the hand
     story N         the difficulty of the story, 0 to 3: at 0, cards and logs are left out
     boxes           lists bodies, crates and the like, with what is in them
     games           puts all the minigames into the left panel, with their menu
     cutscene N      plays one: 0 death, 1 intro, 2 ending
     music N         1: plays the music, which scripts don't have otherwise, and only at rate 0; 2: prints what it does; 0: off
     say TEXT
     time            prints the milliseconds per frame since the last time
     wide N          wide pixels off or on, until the end
     textures N      64 or 128, from the next loaded game on
     title TEXT      shows it on a black screen until the next frame; | starts a new line
     hold SECONDS    goes on showing what is on the screen, and stops the time of the game and the script
     caption TEXT    the same on top of the picture
     check 1, check 0   compares the Amiga's bitplanes with the picture, and prints the result
     test N SECONDS  one kind of writing to the screen again and again, see display_test
     quit
   and those of tour.c, which play by themselves.
*/

#include "player.h"
#include "objects.h"
#include "objcrit.h"
#include "tilename.h"
#include "mapflags.h"
#include "objsim.h"
#include "objgame.h"
#include "objuse.h"
#include "mainloop.h"
#include "gamewrap.h"
#include "keydefs.h"
#include "memdev.h"
#include "setup.h"
#include "prefs.h"
#include "script.h"
#include "otrip.h"
#include "diffq.h"
#include "wares.h"
#include "cutscene.h"
#include "tour.h"
#include "alogdev.h"
#include "musicai.h"
#include "mactune.h"
#include "musdev.h"
#include "audiolog.h"
#include "alogdev.h"
#include "damage.h"
#include "gamescr.h"
#include "colors.h"
#include "platform.h"

extern errtype change_detail_level(byte new_level);

static FILE *file;
static int failed;
static long ticks, rate = 10, looks, frames_left;
bool script_curtain;
long script_loading;
static long real;                  /* at rate 0: the clock when ticks was last right */
static long run_until, run_frames; /* run at rate 0: until then by script_ticks, and at least so many frames */
static long until;                 /* of the real clock: goes on till then */
static long timed_from, timed_frames;
static uchar mods;

/* The keys by their numbers on a Mac keyboard. */
static const struct { const char *name; uchar code, ascii, mod; } keys[] = {
   {"a", 0x00, 'a'}, {"s", 0x01, 's'}, {"d", 0x02, 'd'}, {"f", 0x03, 'f'}, {"h", 0x04, 'h'},
   {"g", 0x05, 'g'}, {"z", 0x06, 'z'}, {"x", 0x07, 'x'}, {"c", 0x08, 'c'}, {"v", 0x09, 'v'},
   {"b", 0x0b, 'b'}, {"q", 0x0c, 'q'}, {"w", 0x0d, 'w'}, {"e", 0x0e, 'e'}, {"r", 0x0f, 'r'},
   {"y", 0x10, 'y'}, {"t", 0x11, 't'}, {"1", 0x12, '1'}, {"2", 0x13, '2'}, {"3", 0x14, '3'},
   {"4", 0x15, '4'}, {"6", 0x16, '6'}, {"5", 0x17, '5'}, {"9", 0x19, '9'}, {"7", 0x1a, '7'},
   {"8", 0x1c, '8'}, {"0", 0x1d, '0'}, {"o", 0x1f, 'o'}, {"u", 0x20, 'u'}, {"i", 0x22, 'i'},
   {"p", 0x23, 'p'}, {"l", 0x25, 'l'}, {"j", 0x26, 'j'}, {"k", 0x28, 'k'}, {"n", 0x2d, 'n'},
   {"[", 0x21, 0x5b}, {"]", 0x1e, 0x5d}, {"m", 0x2e, 'm'},
   {"enter", 0x24, KEY_ENTER}, {"tab", 0x30, KEY_TAB}, {"space", 0x31, KEY_SPACE},
   {"?", 0x2c, '?'}, {"pgup", 0x74, KEY_PGUP}, {"pgdn", 0x79, KEY_PGDN}, {"del", 0x75, KEY_DEL},
   {"backspace", 0x33, KEY_BS}, {"esc", 0x35, KEY_ESC},
   {"left", 0x7b, KEY_LEFT}, {"right", 0x7c, KEY_RIGHT}, {"downkey", 0x7d, KEY_DOWN},
   {"upkey", 0x7e, KEY_UP},
   {"f1", 0x7a, KEY_F1}, {"f2", 0x78, KEY_F2}, {"f3", 0x63, KEY_F3}, {"f4", 0x76, KEY_F4},
   {"f5", 0x60, KEY_F5}, {"f6", 0x61, KEY_F6}, {"f7", 0x62, KEY_F7}, {"f8", 0x64, KEY_F8},
   {"f9", 0x65, KEY_F9}, {"f10", 0x6d, KEY_F10},
   {"shift", 0x38, 0, KB_MOD_SHIFT}, {"alt", 0x3a, 0, KB_MOD_ALT}, {"ctrl", 0x37, 0, KB_MOD_CTRL},
};

void script_fail(const char *what, const char *which)
{
   printf("script: %s %s\n", what, which);
   failed++;
}

#define fail script_fail
#define key  script_key

void key(const char *name, bool down)
{
   for (int i = 0; i < sizeof(keys) / sizeof(*keys); i++)
      if (strcmp(keys[i].name, name) == 0) {
         uchar ascii = keys[i].ascii;

         if (down)
            mods |= keys[i].mod;
         else
            mods &= ~keys[i].mod;
         if (mods & KB_MOD_SHIFT)
            ascii = isdigit(ascii) ? ")!@#$%^&*("[ascii - '0'] : toupper(ascii);
         kb_put(keys[i].code, down, ascii, mods);
         return;
      }
   fail("no such key:", name);
}

static uint32_t crc32(const uint8_t *p, size_t n)
{
   uint32_t crc = 0xffffffff;

   for (; n > 0; n--) {
      crc ^= *p++;
      for (int i = 0; i < 8; i++)
         crc = crc & 1 ? crc >> 1 ^ 0xedb88320u : crc >> 1;
   }
   return ~crc;
}

extern long num_kept, num_checked;             /* keepview.c */

static void shot(const char *name)
{
   char path[80];
   FILE *f;

   snprintf(path, sizeof(path), "%s.raw", name);
   f = fopen(path, "wb");
   if (f == NULL || fwrite(grd_memory_pal, 1, 768, f) != 768
       || fwrite(shock_screen, 1, sizeof(shock_screen), f) != sizeof(shock_screen))
      fail("can't write", path);
   if (f != NULL)
      fclose(f);
   printf("shot %s %08x\n", name, (unsigned)crc32(shock_screen, sizeof(shock_screen)));
}

static void where(void)
{
   State s;

   memset(&s, 0, sizeof(s));
   if (player_struct.rep != OBJ_NULL && objs[PLAYER_OBJ].info.ph != -1)
      EDMS_get_state(objs[PLAYER_OBJ].info.ph, &s);
   printf("player at %x %x %x facing %x, moving %x %x %x, hits %d, level %d\n",
          (int)s.X, (int)s.Y, (int)s.Z, (int)s.alpha, (int)s.X_dot, (int)s.Y_dot, (int)s.Z_dot,
          player_struct.hit_points, player_struct.level);
}

extern errtype trap_teleport_func(int x, int y, int z, int level);

/* To where a creature is, or some other object if there aren't so many. Some creatures wait
   inside the walls for their turn. */
static void meet(int level, int which)
{
   static ObjLoc places[64];
   int n = 0;
   extern void shock_alloc_ipal(void);
   extern ObjLoc recall_objloc;

   if (_current_loop == AUTOMAP_LOOP)            /* time stands still there: no one changes levels */
      return;
   trap_teleport_func(0x4000, 0x4000, 0x4000, level);
   if (global_fullmap->cyber)
      shock_alloc_ipal();              /* as when going there the proper way */
   for (int critters = 1; critters >= 0; critters--)
      for (ObjID id = objs[0].headused; id != OBJ_NULL && n < 64; id = objs[id].next) {
         ObjLoc at = objs[id].loc;

         if (id != PLAYER_OBJ && (objs[id].obclass == CLASS_CRITTER) == critters
             && OBJ_LOC_BIN_X(at) > 0 && OBJ_LOC_BIN_X(at) < MAP_XSIZE
             && OBJ_LOC_BIN_Y(at) > 0 && OBJ_LOC_BIN_Y(at) < MAP_YSIZE
             && me_tiletype(MAP_GET_XY(OBJ_LOC_BIN_X(at), OBJ_LOC_BIN_Y(at))) != TILE_SOLID)
            places[n++] = at;
      }
   if (n > 0) {
      obj_move_to(PLAYER_OBJ, &places[which % n], TRUE);
      recall_objloc = places[which % n];
   }
}

static void list_panels(void)
{
   for (ObjID id = objs[0].headused; id != OBJ_NULL; id = objs[id].next)
      if (objs[id].obclass == CLASS_FIXTURE && objs[id].subclass == FIXTURE_SUBCLASS_PANEL)
         printf("panel %d type %d at %x %x %x heading %d\n", id, objs[id].info.type, objs[id].loc.x,
                objs[id].loc.y, objs[id].loc.z, objs[id].loc.h);
}

static void list_boxes(void)
{
   extern bool is_container(ObjID id, int **d1, int **d2);
   int *d1, *d2;

   for (ObjID id = objs[0].headused; id != OBJ_NULL; id = objs[id].next)
      if (is_container(id, &d1, &d2)) {
         int in[2] = {*d1, d2 == NULL ? 0 : *d2};

         printf("box %d %x at %d %d:", id, (unsigned)ID2TRIP(id), objs[id].loc.x >> 8, objs[id].loc.y >> 8);
         for (int i = 0; i < 4; i++) {
            ObjID what = in[i / 2] >> 16 * (i & 1) & 0xffff;

            if (what != OBJ_NULL)
               printf(" %x", (unsigned)ID2TRIP(what));
         }
         printf("\n");
      }
}

/* n goes round, however many there are. */
static void use_any(int n, bool trap)
{
   extern bool trap_activate(ObjID id, bool *use_message);
   int count = 0;
   bool message = FALSE;

   if (_current_loop == AUTOMAP_LOOP)
      return;
   /* Hints for creatures are never set off: those on level 1 lead round in a circle. */
#define FITS(id) ((id) != PLAYER_OBJ && (objs[id].obclass == CLASS_TRAP) == trap && ID2TRIP(id) != AI_HINT_TRIPLE)
   for (ObjID id = objs[0].headused; id != OBJ_NULL; id = objs[id].next)
      count += FITS(id);
   if (count == 0)
      return;
   n %= count;
   for (ObjID id = objs[0].headused; id != OBJ_NULL; id = objs[id].next)
      if (FITS(id) && n-- == 0) {
         if (trap)
            trap_activate(id, &message);
         else
            object_use(id, FALSE, OBJ_NULL);
         return;
      }
}

static void apply(int triple)
{
   extern ObjID object_on_cursor;
   extern void drug_use(int n), push_live_grenade_cursor(ObjID obj), activate_grenade(ObjSpecID osid);
   int n = CPTRIP(triple), type = TRIP2TY(triple);
   Player *p = &player_struct;
   ObjID id;

   if (_current_loop == AUTOMAP_LOOP)
      return;
   switch (TRIP2CL(triple)) {
      case CLASS_DRUG: drug_use(n); return;
      case CLASS_HARDWARE:
         if (p->hardwarez[n] != 0)
            use_ware(WARE_HARD, n);
         return;
      case CLASS_SOFTWARE:
         if (!global_fullmap->cyber)
            return;
         type += TRIP2SC(triple) == 3 ? NUM_ONESHOT_SOFTWARE : 0;
         if (TRIP2SC(triple) >= 2 && p->softs.misc[type] != 0)
            use_ware(WARE_SOFT_MISC, type);
         return;
      case CLASS_GRENADE:
         if (p->grenades[n] == 0 || object_on_cursor != OBJ_NULL || global_fullmap->cyber
             || (id = obj_create_base(triple)) == OBJ_NULL)
            return;
         p->grenades[n]--;
         push_live_grenade_cursor(id);
         activate_grenade(objs[id].specID);
         return;
      case CLASS_SMALLSTUFF:
         for (int i = 0; i < NUM_GENERAL_SLOTS; i++)
            if (p->inventory[i] != OBJ_NULL && ID2TRIP(p->inventory[i]) == triple) {
               object_use(p->inventory[i], TRUE, OBJ_NULL);
               return;
            }
         return;
      default: script_fail("apply", "that has no use");
   }
}

static void put32(uchar *p, ulong n)
{
   p[0] = n >> 24, p[1] = n >> 16, p[2] = n >> 8, p[3] = n;
}

/* An ILBM with 256 colours, without compression, which everything on the Amiga that shows pictures can read. */
static void picture(const char *path)
{
   static const uchar head[] = {
      'F', 'O', 'R', 'M', 0, 0, 0, 0, 'I', 'L', 'B', 'M',
      'B', 'M', 'H', 'D', 0, 0, 0, 20, SCREEN_W >> 8, SCREEN_W & 255, SCREEN_H >> 8, SCREEN_H & 255, 0, 0, 0, 0, 8, 0, 0, 0,
         0, 0, 5, 6, SCREEN_W >> 8, SCREEN_W & 255, SCREEN_H >> 8, SCREEN_H & 255,
      'C', 'A', 'M', 'G', 0, 0, 0, 4, 0, 1, 0x10, 0,     /* low resolution, NTSC: its pixels are as high as they should be */
      'C', 'M', 'A', 'P', 0, 0, 3, 0};
   uchar start[sizeof(head)], body[8] = {'B', 'O', 'D', 'Y'}, row[8][SCREEN_W / 8];
   FILE *f = fopen(path, "wb");
   bool good;

   memcpy(start, head, sizeof(head));
   put32(start + 4, sizeof(head) - 8 + 768 + 8 + SCREEN_W * SCREEN_H);
   put32(body + 4, SCREEN_W * SCREEN_H);
   good = f != NULL && fwrite(start, 1, sizeof(start), f) == sizeof(start) && fwrite(grd_memory_pal, 1, 768, f) == 768
      && fwrite(body, 1, 8, f) == 8;
   for (int y = 0; y < SCREEN_H && good; y++) {
      memset(row, 0, sizeof(row));
      for (int x = 0; x < SCREEN_W; x++)
         for (int p = 0; p < 8; p++)
            row[p][x >> 3] |= (shock_screen[y * SCREEN_W + x] >> p & 1) << (7 - (x & 7));
      good = fwrite(row, 1, sizeof(row), f) == sizeof(row);
   }
   if (f != NULL && fclose(f) != 0)
      good = FALSE;
   if (!good)
      fail("can't write", path);
   printf("picture %s %08x\n", path, (unsigned)crc32(shock_screen, sizeof(shock_screen)));
}

/* Not RES_mediumTechFont, which the game never uses: in the data, all its characters are one place off. */
#define TITLE_FONT RES_tinyTechFont

void script_picture(const char *path) { shot(path); }

void script_title(char *text, bool black)
{
   uchar *under = malloc(sizeof(shock_screen));
   bool curtain = script_curtain;
   int y = black ? 75 : 40;
   grs_canvas canvas;

   if (under == NULL)
      return;
   memcpy(under, shock_screen, sizeof(shock_screen));
   if (black)
      memset(shock_screen, 0, sizeof(shock_screen));
   gr_init_canvas(&canvas, shock_screen, BMT_FLAT8, SCREEN_W, SCREEN_H);
   gr_push_canvas(&canvas);
   gr_set_font((grs_font *)ResLock(TITLE_FONT));
   for (char *part = strtok(text, "|"); part != NULL; part = strtok(NULL, "|"), y += 12) {
      short w, h;

      gr_string_size(part, &w, &h);
      if (!black)
         for (int row = y - 2; row < y + h + 2; row++)
            memset(shock_screen + row * SCREEN_W + (SCREEN_W - w) / 2 - 3, 0, w + 6);
      gr_set_fcolor(WHITE);
      gr_string(part, (SCREEN_W - w) / 2, y);
   }
   ResUnlock(TITLE_FONT);
   gr_pop_canvas();
   script_curtain = FALSE;
   platform_show();
   script_curtain = curtain;
   if (getenv("SHOCK_TITLES") != NULL)
      shot(getenv("SHOCK_TITLES"));       /* to look at one */
   if (black)
      memcpy(shock_screen, under, sizeof(shock_screen));
   free(under);
}

extern int audiologs_started;     /* audiolog.c */

/* Until the real clock says so; the time of the script and the game stands still. */
void script_wait(long until)
{
   long start = platform_ticks();

   while (platform_ticks() - until < 0)
      platform_poll();
   real += platform_ticks() - start;
}

static void music(int what)
{
   extern bool start_setup_sound(int which);
   extern void start_music(void), stop_music(void);

   if (what == 2) {
      MacTunePoll();
      printf("time of the music: piece %d, %d of %d, %d waiting, %u begun\n", mus_playing, mus_time, mus_length, mus_waiting, mus_begun);
      if (_current_loop != SETUP_LOOP)
         printf("theme here: %d\n", global_fullmap->cyber ? 10 : me_bits_music(MAP_GET_XY(PLAYER_BIN_X, PLAYER_BIN_Y)));
   } else if (what == 0) {
      if (music_on)
         stop_music();
   } else {
      music_in_scripts = TRUE;
      music_card = MacTuneInit() == 0;     /* as at the start of a game for a player */
      if (MacTuneInit() != 0) {
         printf("time of the music: there is none\n");      /* without the files, a tour goes on in silence */
         return;
      }
      music_on = mlimbs_on = TRUE;
      if (_current_loop == SETUP_LOOP)
         start_setup_sound(MUSIC_MENU);
      else
         start_music();
   }
}

static void command(char *line)
{
   char *arg, name[32], text[32];
   int x, y, z, b;

   line[strcspn(line, "\r\n")] = 0;
   arg = line + strcspn(line, " ");
   if (*arg != 0)
      *arg++ = 0;
   if (line[0] == 0 || line[0] == '#')
      return;
   if (strcmp(line, "rate") == 0) {
      rate = atoi(arg);
      real = platform_ticks();
   } else if (strcmp(line, "load") == 0) {
      if (shock_load_game(arg) != OK)
         fail("can't load", arg);
   } else if (strcmp(line, "run") == 0) {
      if (rate == 0)
         run_until = script_ticks() + atoi(arg) * 10, run_frames = 2;
      else
         frames_left = atoi(arg);
   } else if (strcmp(line, "down") == 0)
      key(arg, TRUE);
   else if (strcmp(line, "up") == 0)
      key(arg, FALSE);
   else if (strcmp(line, "press") == 0) {
      key(arg, TRUE);
      key(arg, FALSE);
   } else if (strcmp(line, "level") == 0 && sscanf(arg, "%d %d %d %d", &b, &x, &y, &z) == 4)
      trap_teleport_func(x, y, z, b);
   else if (strcmp(line, "profile") == 0) {
      extern void platform_profile(const char *path);
      char path[80];

      snprintf(path, sizeof(path), "%s.prof", arg);
      platform_profile(strcmp(arg, "start") == 0 ? NULL : path);
   } else if (strcmp(line, "panels") == 0)
      list_panels();
   else if (strcmp(line, "hurt") == 0)
      damage_player(atoi(arg), EXPLOSION_TYPE, 0);
   else if (strcmp(line, "use") == 0)
      object_use(atoi(arg), FALSE, OBJ_NULL);
   else if (strcmp(line, "turn") == 0) {
      State s;

      EDMS_get_state(objs[PLAYER_OBJ].info.ph, &s);
      s.alpha = fix_make(atoi(arg), 0) / 256 * 411775 / 65536;     /* 256ths of a circle, but too big a number: use face */
      EDMS_holistic_teleport(objs[PLAYER_OBJ].info.ph, &s);
   }
   else if (strcmp(line, "face") == 0) {
      State s;

      EDMS_get_state(objs[PLAYER_OBJ].info.ph, &s);
      s.alpha = atoi(arg) * 411775 / 256;       /* 256ths of a circle */
      EDMS_holistic_teleport(objs[PLAYER_OBJ].info.ph, &s);
   }
   else if (strcmp(line, "store") == 0 && sscanf(arg, "%31s %31[^\n]", name, text) == 2) {
      if (save_game(name, text) != OK)
         fail("can't save", name);
   }
   else if (strcmp(line, "hear") == 0)
      printf("time to hear the log: %ld ms\n", alogdev_wait());
   else if (strcmp(line, "bark") == 0)
      audiolog_bark_play(atoi(arg));
   else if (strcmp(line, "seconds") == 0)        /* what plays there meanwhile is really heard on an Amiga */
      until = platform_ticks() + atoi(arg) * 280;
   else if (strcmp(line, "hold") == 0) {
      script_wait(platform_ticks() + atoi(arg) * 280);
   }
   else if (strcmp(line, "gaps") == 0) {
      alogdev_busy();
      printf("voices started: %d, fell silent %d times\n", audiologs_started, alogdev_gaps());
   }
   else if (strcmp(line, "meet") == 0 && sscanf(arg, "%d %d", &b, &x) == 2)
      meet(b, x);
   else if (strcmp(line, "mouse") == 0 && sscanf(arg, "%d %d %d", &x, &y, &b) == 3)
      mouse_put(x, y, b);
   else if (strcmp(line, "shot") == 0)
      shot(arg);
   else if (strcmp(line, "picture") == 0)
      picture(arg);
   else if (strcmp(line, "film") == 0) {
      extern void platform_film(const char *path);

      platform_film(arg);
   } else if (strcmp(line, "hints") == 0) {
      extern bool olh_active;

      olh_active = atoi(arg);
   } else if (strcmp(line, "seen") == 0) {
      for (y = 0; y < MAP_YSIZE; y++)
         for (x = 0; x < MAP_XSIZE; x++)
            me_bits_seen_set(MAP_GET_XY(x, y));
   } else if (strcmp(line, "story") == 0)
      QUESTVAR_SET(MISSION_DIFF_QVAR, atoi(arg));
   else if (strcmp(line, "boxes") == 0)
      list_boxes();
   else if (strcmp(line, "art") == 0) {
      extern errtype obj_load_art(bool flush_all);

      obj_load_art(FALSE);
   } else if (strcmp(line, "apply") == 0)
      apply(strtol(arg, NULL, 16));
   else if (strcmp(line, "any") == 0)
      use_any(atoi(arg), FALSE);
   else if (strcmp(line, "trap") == 0)
      use_any(atoi(arg), TRUE);
   else if (strcmp(line, "games") == 0) {
      extern void mfd_games_turnon(bool visible, bool real_start);

      player_struct.softs.misc[TRIP2TY(GAMES_TRIPLE) + NUM_ONESHOT_SOFTWARE] = 0xff;
      mfd_games_turnon(TRUE, TRUE);
   } else if (strcmp(line, "where") == 0)
      where();
   else if (strcmp(line, "cutscene") == 0)
      play_cutscene(atoi(arg), TRUE);
   else if (strcmp(line, "music") == 0)
      music(atoi(arg));
   else if (strcmp(line, "say") == 0)
      printf("%s\n", arg);
   else if (strcmp(line, "time") == 0) {
      long now = platform_ticks();

      if (timed_frames > 0)
         printf("time per frame %d ms\n", (int)((now - timed_from) * 25 / 7 / timed_frames));
      timed_from = now;
      timed_frames = 0;
   } else if (strcmp(line, "wide") == 0)
      gShockPrefs.doWidePixels = atoi(arg);
   else if (strcmp(line, "title") == 0)
      script_title(arg, TRUE);
   else if (strcmp(line, "caption") == 0)
      script_title(arg, FALSE);
   else if (strcmp(line, "test") == 0 && sscanf(arg, "%d %d", &x, &y) == 2)
      platform_test(x, y);
   else if (strcmp(line, "check") == 0)
      platform_test(-1, atoi(arg));
   else if (strcmp(line, "sprite") == 0)
      mouse_sprite = atoi(arg);              /* to time drawing as it is with a sprite for the pointer */
   else if (strcmp(line, "keep") == 0)
      gShockPrefs.doKeepView = atoi(arg);        /* 2: draw anyway, and tell if it was not the same */
   else if (strcmp(line, "plain") == 0)
      gShockPrefs.doPlainFrom = atoi(arg);
   else if (strcmp(line, "far") == 0)
      gShockPrefs.doDrawDistance = atoi(arg);
   else if (strcmp(line, "detail") == 0) {
      player_struct.detail_level = atoi(arg);
      change_detail_level(player_struct.detail_level);
   } else if (strcmp(line, "textures") == 0)
      gShockPrefs.doTextures = atoi(arg) / 64;
   else if (strcmp(line, "quit") == 0) {
      if (num_kept || num_checked)
         printf("%ld kept views shown, %ld checked\n", num_kept, num_checked);
      if (_new_mode == -1)
         exit(failed ? 20 : 0);        /* asked before: something waits for a key */
      _new_mode = -1;
      chg_set_flg(GL_CHG_LOOP);
      frames_left = 100;
   } else if (!tour_command(line, arg))
      fail("what is", line);
   fflush(stdout);
}

bool script_real_time(void)
{
   return rate == 0;
}

/* At rate 0, reading from disk doesn't count: a scene would be over before much of it was seen. */
static void loading(bool on)
{
   static long from;
   static int depth;

   if (rate != 0)
      return;
   if (on && depth++ == 0)
      from = platform_ticks();
   else if (!on && --depth == 0) {
      real += platform_ticks() - from;
      script_loading += platform_ticks() - from;
   }
}

bool script_open(const char *name)
{
   extern void (*ResLoading)(bool on);

   ResLoading = loading;
   file = fopen(name, "r");
   return file != NULL;
}

bool script_running(void)
{
   return file != NULL;
}

bool script_failed(void)
{
   return failed > 0;
}

int script_fails(void)
{
   return failed;
}

long script_ticks(void)
{
   if (rate == 0) {
      long now = platform_ticks();

      ticks += now - real;
      real = now;
      return ticks;
   }
   /* Something waits without a frame. */
   if (++looks > 5000)
      ticks++;
   return ticks;
}

void script_frame(void)
{
   char line[160];

   looks = 0;
   ticks += rate;
   timed_frames++;
   if (until != 0 && platform_ticks() - until < 0)
      return;
   until = 0;
   if (run_frames > 0)
      run_frames--;
   if (run_frames > 0 || (run_until != 0 && script_ticks() - run_until < 0)) {
      tour_frame();
      return;
   }
   run_until = 0;
   if (frames_left > 0)
      frames_left--;
   tour_frame();
   while (frames_left == 0 && until == 0 && run_until == 0 && !tour_busy()) {
      if (fgets(line, sizeof(line), file) == NULL)
         strcpy(line, "quit");
      command(line);
   }
}
