/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "musicai.h"
#include "mactune.h"
#include "musdev.h"
#include "script.h"
#include "platform.h"
#include "musfile.h"
#include "res.h"

#define THEMES     6              /* so many are kept in memory, if it is there */
#define KEEP_FREE  (250 * 1024L)  /* of chip RAM: for sounds, and with little fast RAM for the game */
#define PLENTY     (600 * 1024L)  /* for a second theme, more has to be left */
#define AHEAD      150            /* 120ths of a second before a piece ends, the next one is chosen */
#define TUNE       8              /* the pieces of the elevator's theme, which are played one after the other */
#define ENDING_PIECE 3            /* of cyberspace's theme */
#define HEADROOM   75             /* percent: speech and effects are louder than the music */

extern uchar track_table[8][4], transition_table[9], layering_table[32][10], key_table[22][2];
extern char mlimbs_status;

Boolean gTuneDone, gReadyToQueue, gReadyForLayer;
bool music_in_scripts;

static struct theme {
   int id;                       /* + 1; 0: not used */
   struct mus m;
   uchar *head;
   struct mus_sample *samples;
   signed char *pcm;
   long pcm_len, used;
} themes[THEMES];
static struct theme *current;
static bool open_, alone, credits;
static int level = 100;
static unsigned asked_for;       /* the piece, by mus_begun, whose layer has been chosen */
static long uses;

static void name_of(int id, char *name)
{
   if (id == MUSIC_MENU)
      strcpy(name, "titloop.mus");
   else
      sprintf(name, "thm%d.mus", id);
}

static void drop(struct theme *t)
{
   if (t == current)
      MacTuneKillCurrentTheme(), current = NULL;
   if (t->pcm != NULL)
      musdev_free(t->pcm, t->pcm_len);
   free(t->samples);
   free(t->head);
   memset(t, 0, sizeof(*t));
}

static struct theme *oldest(void)
{
   struct theme *t = NULL;

   for (int i = 0; i < THEMES; i++)
      if (themes[i].id != 0 && (t == NULL || themes[i].used < t->used))
         t = &themes[i];
   return t;
}

static bool read_all(int fd, void *to, long len)
{
   uchar *p = to;

   while (len > 0) {
      long n = read(fd, p, min(len, 65536L));

      if (n <= 0)
         return FALSE;
      p += n;
      len -= n;
   }
   return TRUE;
}

static struct theme *load(int id)
{
   struct theme *t = NULL;
   uchar first[MUS_HEADER];
   char name[20];
   long head, pcm;
   int fd;

   for (int i = 0; i < THEMES; i++)
      if (themes[i].id == id + 1) {
         themes[i].used = ++uses;
         return &themes[i];
      }
   long from = platform_ticks();

   name_of(id, name);
   fd = ResOpenOnPath(name, O_RDONLY);
   if (fd < 0)
      return NULL;
   if (!read_all(fd, first, MUS_HEADER) || (head = mus_head(first, &pcm)) == 0) {
      close(fd);
      return NULL;
   }
   for (int i = 0; i < THEMES; i++)
      if (themes[i].id == 0)
         t = &themes[i];
   if (t == NULL)
      drop(t = oldest());
   while ((t->pcm = musdev_alloc(pcm, oldest() != NULL ? PLENTY : KEEP_FREE)) == NULL && oldest() != NULL)
      drop(oldest());
   t->pcm_len = pcm;
   t->head = t->pcm != NULL ? malloc(head) : NULL;
   if (t->head != NULL) {
      memcpy(t->head, first, MUS_HEADER);
      t->samples = malloc((((uchar)first[6] << 8 | first[7]) + 1) * sizeof(*t->samples));
   }
   if (t->pcm == NULL && script_running())
      printf("no memory for %s\n", name);
   if (t->samples == NULL || !read_all(fd, t->head + MUS_HEADER, head - MUS_HEADER) || !read_all(fd, t->pcm, pcm)) {
      drop(t);
      t = NULL;
   } else {
      mus_open(&t->m, t->head, t->pcm, t->samples);
      t->id = id + 1;
      t->used = ++uses;
      if (script_running())
         printf("time to load %s: %ld ms, %ld KB\n", name, (platform_ticks() - from) * 25 / 7, (head + pcm) / 1024);
   }
   close(fd);
   return t;
}

int MacTuneInit(void)
{
   static bool registered;
   int fd;

   if (open_)
      return 0;
   if (script_running() && !(music_in_scripts && script_real_time()))
      return -1;
   fd = ResOpenOnPath("thm1.mus", O_RDONLY);
   if (fd < 0)
      return -1;
   close(fd);
   if (!musdev_open())
      return -1;
   if (!registered)
      atexit(MacTuneShutdown);   /* chip RAM from AllocMem isn't given back by itself */
   registered = TRUE;
   open_ = TRUE;
   mlimbs_status = 1;
   return 0;
}

void MacTuneShutdown(void)
{
   if (!open_)
      return;
   MacTuneKillCurrentTheme();
   for (int i = 0; i < THEMES; i++)
      if (themes[i].id != 0)
         drop(&themes[i]);
   musdev_close();
   open_ = FALSE;
   mlimbs_status = 0;
}

int MacTuneLoadTheme(int id)
{
   const uchar *p;

   if (!open_)
      return 0;
   MacTuneKillCurrentTheme();
   current = load(id);
   if (current == NULL)
      return 0;
   p = current->m.table;
   memcpy(track_table, p, 32);
   memcpy(transition_table, p + 32, 9);
   memcpy(layering_table, p + 41, 320);
   memcpy(key_table, p + 361, 44);
   if (id == 0)
      current_mode = NORMAL_MODE;
   for (int i = 0; i < MLIMBS_MAX_SEQUENCES - 1; i++)
      current_request[i].pieceID = MUSIC_NONE;
   mlimbs_counter = 0;
   gTuneDone = gReadyToQueue = gReadyForLayer = FALSE;
   return 1;
}

static void start(int piece, int layer)
{
   musdev_lock();
   mus_volume(level * (alone ? 100 : HEADROOM) / 100);
   mus_start(&musdev_hw, &current->m, piece, layer);
   musdev_unlock();
   gReadyToQueue = gReadyForLayer = FALSE;
}

void MacTuneStartCurrentTheme(void)
{
   if (current == NULL)
      return;
   alone = FALSE;
   gTuneDone = current_request[0].pieceID == MUSIC_NONE;
   start(current_request[0].pieceID, current_request[1].pieceID);
}

void MacTuneKillCurrentTheme(void)
{
   if (!open_)
      return;
   musdev_lock();
   mus_stop();
   musdev_unlock();
   gReadyToQueue = gReadyForLayer = FALSE;
}

void MacTuneQueue(int piece, int layer)
{
   if (current == NULL || mus_playing < 0)
      return;
   if (mus_playing == MUSIC_NONE && mus_waiting == 0) {      /* it needn't wait for the end of nothing */
      start(piece, layer);
      return;
   }
   musdev_lock();
   mus_queue(piece, layer);
   musdev_unlock();
}

void MacTuneQueueTune(int piece) { MacTuneQueue(piece, MUSIC_NONE); }

void MacTuneLayer(int layer)
{
   musdev_lock();
   mus_layer(layer);
   musdev_unlock();
}

void MacTunePrimeTimer(void) {}

void MacTuneSetVolume(int percent)
{
   level = percent;
   if (!open_)
      return;
   musdev_lock();
   mus_volume(level * (alone ? 100 : HEADROOM) / 100);
   musdev_unlock();
}

int MacTunePlaying(void) { return open_ ? mus_playing : -1; }

void MacTunePoll(void)
{
   int left, half;

   if (!open_)
      return;
   musdev_poll();
   if (mus_playing < 0 || (alone && !credits))
      return;
   if (alone) {
      musdev_lock();
      if (mus_waiting == 0 && mus_length - mus_time < AHEAD)
         mus_queue((mus_playing + 1) % TUNE, MUSIC_NONE);
      musdev_unlock();
      return;
   }
   musdev_lock();
   left = mus_length - mus_time;
   half = mus_length / 2 - mus_time;
   musdev_unlock();
   if (mus_waiting == 0 && (mus_playing == MUSIC_NONE ? mus_time > 60 : left < AHEAD))
      gReadyToQueue = TRUE;
   if (asked_for != mus_begun && half > 0 && half < AHEAD) {
      asked_for = mus_begun;
      gReadyForLayer = TRUE;
   }
}

void MacTunePlayAlone(int id)
{
   /* the PC's ENDLOOP.XMI is the same, note for note, as a piece of cyberspace's theme */
   int file = id == MUSIC_CREDITS ? ELEVATOR_ZONE : id == MUSIC_ENDING ? CYBERSPACE_SCORE_BASE : id;

   if (!open_)
      return;
   if (alone && credits == (id == MUSIC_CREDITS) && current != NULL && current->id == file + 1 && mus_playing >= 0)
      return;
   MacTuneKillCurrentTheme();
   current = load(file);
   if (current == NULL)
      return;
   alone = TRUE;
   credits = id == MUSIC_CREDITS;
   start(id == MUSIC_ENDING ? ENDING_PIECE : 0, MUSIC_NONE);
}
