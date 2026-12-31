/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Plays the PC CD's cutscenes.

   Each file has one resource, a movie (AFILE's movie.h in the Mac source): a header of 1 KB, a list of chunks with their
   times, then the chunks, in about the order they are needed. Pictures are 320x150 with 8 bits, up to 12 in a second. Each holds
   the pixels that differ from the one before, packed as RSD8, so none can be left out; a machine that is too slow shows fewer of
   them, and the sound sets the pace. What the PC game does was read from its code: which file, when there are subtitles,
   and that Escape or a mouse button ends all but the ending.

   The file is read in pieces of whole chunks into a few slots, which are free again when picture and sound are past them. */

#include "cutscene.h"
#include "alogdev.h"
#include "mactune.h"
#include "audiolog.h"
#include "faketime.h"
#include "gamescr.h"
#include "gamestrn.h"
#include "hkeyfunc.h"
#include "input.h"
#include "loops.h"
#include "memdev.h"
#include "platform.h"
#include "res_.h"
#include "screen.h"
#include "script.h"
#include "setup.h"
#include "tools.h"

#define MOVIE_HEADER  1024
#define MOVIE_PALETTE 256
enum { CHUNK_END, CHUNK_VIDEO, CHUNK_AUDIO, CHUNK_TEXT, CHUNK_PALETTE };
#define VIDEO_RSD8    4
#define PALETTE_BLACK 1
#define PALETTE_CLEAR 8

#define SLOTS      8
#define MIN_SLOTS  6
#define SLOT_SIZE  65536L
#define SOUND_PIECE 16384L       /* 0.7 seconds; two of them are waiting at any time */
#define PATIENCE   14            /* ticks: how long to wait for the next picture before looking at the keys */
#define TEXT_COLOR 0xff

char current_cutscene = -1;

typedef struct { ulong what, offset; } Chunk;

#define TYPE(c)  ((c)->what >> 24 & 7)
#define FLAGS(c) ((c)->what >> 27 & 15)
#define SIZE(c)  ((long)((c)[1].offset - (c)->offset))

static struct {
   int file;
   long base;                    /* where the movie is in the file */
   Chunk *chunks;                /* the last one is the end */
   long num;                     /* without the end */
   struct { uchar *data; long first, last; } slots[SLOTS];     /* last: one more; first == last: free */
   int num_slots;
   long loaded;                  /* the first chunk that wasn't read yet */
   long video, audio, audio_at;  /* the next chunks to use, and how much of the sound is used */
   int rate;
   bool sound, subtitles, stop;
   int gaps, all_gaps;
   long pictures, shown, latest; /* for tests: how many, and how many ticks one was late at most */
   long start;                   /* by *tmd_ticks */
   short area[4];                /* for the subtitles */
   bool clear_area;
} movie;

static bool then_menu;
static short came_from;
static LGRegion cutscene_region;
static uiSlab cutscene_slab;

extern char which_lang;
extern bool sfx_on;
extern errtype stop_digi_fx(void);
extern errtype journey_draw(char part);
extern uchar curr_sfx_vol;
extern int setup_mode;

static const char *file_of(int id, bool *own)
{
   static const char *const files[] = { "lowdeth.res", "lowintr.res", "lowend.res" };
   static const char *const intros[] = { "lowintr.res", "lofrintr.res", "logeintr.res" };
   int fd;

   if (own != NULL)
      *own = TRUE;
   if (id < DEATH_CUTSCENE || id > WIN_CUTSCENE)
      return NULL;
   if (id != START_CUTSCENE)
      return files[id];
   fd = ResOpenOnPath(intros[which_lang], O_RDONLY);
   if (fd >= 0) {
      close(fd);
      return intros[which_lang];
   }
   if (own != NULL)
      *own = which_lang == 0;       /* English voices need the subtitles */
   return files[id];
}

bool cutscene_there(int id)
{
   const char *name = file_of(id, NULL);
   int fd = name != NULL ? ResOpenOnPath(name, O_RDONLY) : -1;

   if (fd < 0)
      return FALSE;
   close(fd);
   return TRUE;
}

/* ---- The file ---- */

static void movie_close(void)
{
   if (movie.sound)
      alogdev_stop();
   if (movie.file >= 0)
      close(movie.file);
   for (int i = 0; i < movie.num_slots; i++)
      free(movie.slots[i].data);
   free(movie.chunks);
   memset(&movie, 0, sizeof(movie));
   movie.file = -1;
}

static bool movie_open(const char *name, uchar *pal)
{
   uchar head[40], dir[6 + 10];
   long pos, n;

   memset(&movie, 0, sizeof(movie));
   movie.file = ResOpenOnPath(name, O_RDONLY);
   if (movie.file < 0)
      return FALSE;
   if (!ResReadAt(movie.file, RES_DIROFFSET_POS, head, 4))
      return FALSE;
   pos = port_le32(head);
   if (!ResReadAt(movie.file, pos, dir, sizeof(dir)) || port_le16(dir) != 1)
      return FALSE;
   movie.base = port_le32(dir + 2);
   if (!ResReadAt(movie.file, movie.base, head, sizeof(head)) || memcmp(head, "MOVI", 4) != 0
       || port_le16(head + 24) != SCREEN_W || port_le16(head + 26) > SCREEN_H
       || !ResReadAt(movie.file, movie.base + MOVIE_PALETTE, pal, 768))
      return FALSE;
   n = port_le32(head + 4);
   movie.rate = port_le32(head + 36) >> 16;
   if (n < 2 || n > 20000 || (movie.chunks = (Chunk *)ResMalloc(n * sizeof(Chunk))) == NULL
       || !ResReadAt(movie.file, movie.base + MOVIE_HEADER, movie.chunks, n * sizeof(Chunk)))
      return FALSE;
   for (long i = 0; i < n; i++) {
      Chunk *c = &movie.chunks[i];

      c->what = port_le32(&c->what);
      c->offset = port_le32(&c->offset);
      if (i > 0 && (c->offset < c[-1].offset || c->offset - c[-1].offset > SLOT_SIZE))
         return FALSE;
   }
   movie.num = n - 1;
   while (movie.num_slots < SLOTS && (movie.slots[movie.num_slots].data = (uchar *)ResMalloc(SLOT_SIZE)) != NULL)
      movie.num_slots++;
   return movie.num_slots >= MIN_SLOTS;
}

/* Reads one more piece if there is room for it. */
static bool load_more(void)
{
   long used = movie.sound ? min(movie.video, movie.audio) : movie.video;

   if (movie.loaded >= movie.num)
      return FALSE;
   for (int i = 0; i < movie.num_slots; i++) {
      Chunk *c = &movie.chunks[movie.loaded];
      long last = movie.loaded;

      if (movie.slots[i].last > used)
         continue;
      while (last < movie.num && movie.chunks[last + 1].offset - c->offset <= SLOT_SIZE)
         last++;
      if (!ResReadAt(movie.file, movie.base + c->offset, movie.slots[i].data, movie.chunks[last].offset - c->offset)) {
         movie.stop = TRUE;
         return FALSE;
      }
      movie.slots[i].first = movie.loaded;
      movie.slots[i].last = movie.loaded = last;
      return TRUE;
   }
   return FALSE;
}

/* NULL if it isn't there, and can't be yet. */
static const uchar *chunk_data(long n)
{
   while (n >= movie.loaded)
      if (!load_more())
         return NULL;
   for (int i = 0; i < movie.num_slots; i++)
      if (n >= movie.slots[i].first && n < movie.slots[i].last)
         return movie.slots[i].data + (movie.chunks[n].offset - movie.chunks[movie.slots[i].first].offset);
   return NULL;
}

/* ---- The sound ---- */

/* The next bytes, for alogdev_stream. */
static long read_sound(uchar *buf, long size)
{
   long done = 0;

   while (done < size) {
      const uchar *data;
      long n;

      while (movie.audio < movie.num && (TYPE(&movie.chunks[movie.audio]) != CHUNK_AUDIO
                                         || movie.audio_at >= SIZE(&movie.chunks[movie.audio])))
         movie.audio++, movie.audio_at = 0;
      if (movie.audio >= movie.num)
         break;
      data = chunk_data(movie.audio);
      if (data == NULL) {
         /* The pictures are so late that all slots are full. A little silence, and it goes on. */
         if (done == 0 && !movie.stop) {
            done = size / 8;
            memset(buf, 128, done);
         }
         break;
      }
      n = min(size - done, SIZE(&movie.chunks[movie.audio]) - movie.audio_at);
      memcpy(buf + done, data + movie.audio_at, n);
      movie.audio_at += n;
      done += n;
   }
   return done;
}

/* Where the movie is, in ticks. Each piece of sound that ends tells it exactly. */
static long movie_time(void)
{
   long now = *tmd_ticks - movie.start, heard, gaps;

   if (!movie.sound)
      return now;
   alogdev_busy();
   heard = alogdev_heard();
   if (heard > 0) {
      heard = heard / movie.rate * 280 + heard % movie.rate * 280 / movie.rate;
      gaps = alogdev_gaps();
      if (heard > now || gaps != movie.gaps) {
         movie.start += now - heard;
         now = heard;
      }
      movie.gaps = gaps;
   }
   return now;
}

/* ---- Pictures, colours and subtitles ---- */

static void draw_frame(const uchar *s, long size)
{
   const uchar *end = s + size;
   uchar *d, *stop = shock_screen + sizeof(shock_screen);

   if (size < 8 || port_le16(s) != 0 || port_le16(s + 4) != SCREEN_W || port_le16(s + 2) >= SCREEN_H)
      return;
   d = shock_screen + port_le16(s + 2) * SCREEN_W;
   for (s += 8; s < end;) {
      long n = *s++;
      enum { SKIP, RUN, COPY } what;

      if (n == 0) {
         if (s >= end)
            return;
         what = RUN, n = *s++;
      } else if (n < 0x80)
         what = COPY;
      else if (n > 0x80)
         what = SKIP, n &= 0x7f;
      else {
         if (end - s < 2)
            return;
         n = port_le16(s);
         s += 2;
         if (n == 0)
            return;
         what = n < 0x8000 ? SKIP : n < 0xc000 ? COPY : RUN;
         if (n >= 0x8000)
            n &= 0x3fff;
      }
      if (n > stop - d)
         return;
      if (what == RUN) {
         if (s >= end)
            return;
         if (n >= 12)
            memset(d, *s, n), d += n;
         else
            for (uchar c = *s; n > 0; n--)
               *d++ = c;
         s++;
      } else if (what == COPY) {
         if (n > end - s)
            return;
         if (n >= 16)
            memcpy(d, s, n), d += n, s += n;
         else
            for (; n > 0; n--)
               *d++ = *s++;
      } else
         d += n;
   }
}

static void black_screen(void)
{
   uchar pal[768];

   memset(pal, 0, sizeof(pal));
   gr_set_pal(0, 256, pal);
   gr_clear(0);
   platform_show();              /* or the last picture would flash in the colours of the next one */
}

static void draw_text(const uchar *data, long size)
{
   static const char tags[][5] = { "STD ", "FRN ", "GER " };

   for (const uchar *item = data; item + 8 <= data + size && port_le32(item) != 0; item += 8) {
      ulong at = port_le32(item + 4);
      char text[256];
      int x0, y0, x1, y1;
      short w, h;

      if (at >= size)
         return;
      snprintf(text, sizeof(text), "%.*s", (int)(size - at), (const char *)data + at);
      if (memcmp(item, "AREA", 4) == 0) {
         if (sscanf(text, "%d %d %d %d", &x0, &y0, &x1, &y1) == 4
             && x0 >= 0 && y0 >= 0 && x1 > x0 && y1 > y0 && x1 <= SCREEN_W && y1 <= SCREEN_H) {
            movie.area[0] = x0, movie.area[1] = y0, movie.area[2] = x1, movie.area[3] = y1;
            movie.clear_area = strstr(text, "CLR") != NULL;
         }
      } else if (memcmp(item, tags[which_lang], 4) == 0 && movie.subtitles && movie.area[2] > 0) {
         if (movie.clear_area) {
            gr_set_fcolor(0);
            gr_rect(movie.area[0], movie.area[1], movie.area[2], movie.area[3]);
         }
         gr_set_font((grs_font *)ResLock(RES_cutsceneFont));
         gr_set_fcolor(TEXT_COLOR);
         gr_string_size(text, &w, &h);
         gr_string(text, movie.area[0] + (movie.area[2] - movie.area[0] - w) / 2,
                   movie.area[1] + (movie.area[3] - movie.area[1] - h) / 2);
         ResUnlock(RES_cutsceneFont);
      }
   }
}

static void use_chunk(const Chunk *c, const uchar *data)
{
   switch (TYPE(c)) {
   case CHUNK_VIDEO:
      if (FLAGS(c) == VIDEO_RSD8)
         draw_frame(data, SIZE(c));
      break;
   case CHUNK_TEXT:
      draw_text(data, SIZE(c));
      break;
   case CHUNK_PALETTE:
      if ((FLAGS(c) & 7) == PALETTE_BLACK)
         black_screen();
      else if (SIZE(c) >= 768)
         gr_set_pal(0, 256, (uchar *)data);
      if (FLAGS(c) & PALETTE_CLEAR)
         gr_clear(0);
      break;
   }
}

/* ---- For the game ---- */

static bool may_stop(void)
{
   return current_cutscene != WIN_CUTSCENE;
}

static bool key_handler(uiEvent *ev, LGRegion *r, void *data)
{
   int code = ((uiCookedKeyEvent *)ev)->code;

   if ((code & KB_FLAG_DOWN) && (code & 0xff) == KEY_ESC && !(code & KB_FLAG_ALT) && may_stop())
      movie.stop = TRUE;
   return main_kb_callback(ev, r, data);
}

static bool mouse_handler(uiEvent *ev, LGRegion *, void *)
{
   if ((((uiMouseEvent *)ev)->action & (MOUSE_LDOWN | MOUSE_RDOWN)) && may_stop())
      movie.stop = TRUE;
   return TRUE;
}

void cutscene_init(void)
{
   movie.file = -1;
   generic_reg_init(TRUE, &cutscene_region, NULL, &cutscene_slab, key_handler, mouse_handler);
}

static void go_on(void)
{
   if (current_cutscene == WIN_CUTSCENE)
      setup_mode = SETUP_CREDITS;
   change_mode_func(0, 0, (void *)(longptr)(then_menu ? SETUP_LOOP : came_from));
}

void play_cutscene(int id, bool menu)
{
   current_cutscene = id;
   then_menu = menu;
   came_from = _current_loop;
   if (cutscene_there(id))
      change_mode_func(0, 0, (void *)CUTSCENE_LOOP);
   else if (_current_loop == SETUP_LOOP) {
      setup_mode = SETUP_JOURNEY;
      journey_draw(0);
   } else
      go_on();
}

void cutscene_start(void)
{
   extern char secret_pending_hack;
   uchar pal[768];
   bool own;
   const char *name = file_of(current_cutscene, &own);

   secret_pending_hack = 0;             /* what comes next is known already */
   stop_digi_fx();
   MacTuneKillCurrentTheme();
   _current_3d_flag = ANIM_UPDATE;
   _current_fr_context = NULL;
   _current_view = &cutscene_region;
   static_change_copy();
   HotkeyContext = 0;
   uiSetCurrentSlab(&cutscene_slab);
   kb_flush();
   mouse_flush();
   black_screen();

   if (name == NULL || !movie_open(name, pal)) {
      movie.stop = TRUE;
      return;
   }
   while (load_more())
      ;
   gr_set_pal(0, 256, pal);
   movie.gaps = movie.all_gaps = alogdev_gaps();
   movie.sound = sfx_on && movie.rate > 0 && (!script_running() || script_real_time());
   if (movie.sound)
      movie.sound = alogdev_stream(read_sound, movie.rate, 127 * curr_sfx_vol / 100, SOUND_PIECE);
   /* As on the PC: with sound, the voice of the intro has none. */
   movie.subtitles = current_cutscene != START_CUTSCENE || !own || !(movie.sound || (sfx_on && script_running()));
   movie.start = *tmd_ticks;
}

void cutscene_loop(void)
{
   long from = *tmd_ticks, now;
   bool fixed = script_running() && !script_real_time();

   for (;;) {
      Chunk *c = &movie.chunks[movie.video];

      if (movie.stop)
         break;
      while (movie.video < movie.num && TYPE(c) == CHUNK_AUDIO)
         movie.video++, c++;
      now = movie_time();
      /* The time of a chunk: seconds, with 16 bits after the point. */
      if ((long)((c->what & 0xffffff) >> 4) * 280 >> 12 <= now) {
         const uchar *data;
         long due = (long)((c->what & 0xffffff) >> 4) * 280 >> 12;

         if (movie.video >= movie.num)
            break;                               /* the end */
         while (movie.video < movie.num && (long)((c->what & 0xffffff) >> 4) * 280 >> 12 <= now) {
            if (TYPE(c) != CHUNK_AUDIO) {
               data = chunk_data(movie.video);
               if (data == NULL)
                  break;                         /* the sound is still busy with an older one */
               use_chunk(c, data);
               movie.pictures += TYPE(c) == CHUNK_VIDEO;
            }
            movie.video++, c++;
         }
         movie.shown++;
         movie.latest = max(movie.latest, now - due);
         return;                                 /* to show it */
      }
      if (!load_more() && (fixed || *tmd_ticks - from >= PATIENCE))
         return;
   }
   if (!(_change_flag & GL_CHG_LOOP))
      go_on();
}

void cutscene_exit(void)
{
   if (script_running())
      printf("time of cutscene %d: %ld pictures, shown %ld times, latest by %ld ms, sound %s, fell silent %ld times\n", current_cutscene,
             movie.pictures, movie.shown, movie.latest * 25 / 7, movie.sound ? "on" : "off", (long)(alogdev_gaps() - movie.all_gaps));
   movie_close();
   black_screen();
}
