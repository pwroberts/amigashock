/* SPDX-License-Identifier: GPL-3.0-or-later */
/* While the player stands still, the 3D view is often the same for many frames. Its picture, without the
   weapon and the writing on top, is kept then, and copied back instead of being drawn.

   Everything the renderer reads is compared with what it was one frame earlier: the camera and the
   settings, the map around all tiles that were drawn, and the objects on them. What changes by itself calls
   view_moves(). None of that happens while the camera moves, so a moving view loses nothing. In doubt it draws. */

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "map.h"
#include "mapflags.h"
#include "objects.h"
#include "objprop.h"
#include "objclass.h"
#include "objcrit.h"
#include "objbit.h"
#include "objsim.h"
#include "refstuf.h"
#include "player.h"
#include "wares.h"
#include "hudobj.h"
#include "textmaps.h"
#include "frtypes.h"
#include "frintern.h"
#include "frparams.h"
#include "frflags.h"
#include "fr3d.h"
#include "frcamera.h"
#include "prefs.h"
#include "platform.h"
#include "keepview.h"

#define MAP_TILES     (MAP_XSIZE * MAP_YSIZE)
#define MOST_TILES    1024
#define MOST_LONGS    6000
#define PICTURE_BYTES 64000
#define SPARE_MEMORY  1000000      /* bytes that have to stay free */

extern int fr_draw_limit;
extern char curr_clut_table;
extern uchar cam_mode;

static struct {
   fix camera[6];
   void *frame;
   ulong flags;
   long zoom, detail, x, y, w, h, row;
   uchar *bits;
   long clut, infrared, cam_mode, looker;
   ShockPrefs prefs;
   ushort marked[NUM_CLASSES];
   AnimTextureData textures[NUM_ANIM_TEXTURE_GROUPS];
   fauxrend_parameters world;       /* without its times */
} now, before;

static short tiles[MOST_TILES];     /* drawn last time, and those around them */
static ulong have[MAP_TILES / 32];
static ulong drawn[MAP_TILES / 32]; /* those that were drawn themselves */
static int num_tiles;
static bool too_many;

static ulong seen[MOST_LONGS];      /* the map and the objects there, one frame ago */
static int num_seen;
static bool compared;               /* seen[] is about the tiles in tiles[] */
static ulong tiles_sum;

static uchar *picture;
static bool have_picture, want_picture, no_memory;
static bool was_shown;             /* the picture that is kept, more than once */
static int hud_objects;
static struct _hudobj_data hud_rects[NUM_HUDOBJS];   /* where the marked objects are, for the beam and the frames */
long num_kept, num_checked;                   /* kept pictures that were compared */
static bool moves, recording, checking;

void view_moves(void)
{
   moves = TRUE;
}

void keep_view_forget(void)
{
   have_picture = want_picture = compared = FALSE;
}

/* seen[] gets what is there now; TRUE if it was there before */
static bool look(int *n, const void *what, int bytes)
{
   const uchar *from = what;
   bool same = TRUE;

   if (*n + (bytes + 3) / 4 > MOST_LONGS)
      return FALSE;
   for (; bytes > 0; bytes -= 4, from += 4) {
      ulong v = 0;

      memcpy(&v, from, min(bytes, 4));
      if (seen[*n] != v) {
         seen[*n] = v;
         same = FALSE;
      }
      (*n)++;
   }
   return same;
}

static ulong sum_of_tiles(void)
{
   ulong sum = num_tiles;

   for (int i = 0; i < num_tiles; i++)
      sum = (sum << 5 | sum >> 27) ^ tiles[i];
   for (int i = 0; i < MAP_TILES / 32; i++)
      sum = (sum << 5 | sum >> 27) ^ drawn[i];
   return sum;
}

static bool look_at_tiles(void)
{
   bool same = TRUE;
   int n = 0;

   for (int i = 0; i < num_tiles; i++) {
      MapElem e = MAP_MAP[tiles[i]];

      e.sub_clip = 0;                  /* the renderer's own notes */
      me_bits_seen_clear(&e);
      same &= look(&n, &e, sizeof(e));
      for (ObjRefID r = e.objRef; r != OBJ_REF_NULL; r = objRefs[r].next) {
         ObjID id = objRefs[r].obj;

         /* Beside the view, only what can hide something counts: doors. */
         if (!(drawn[tiles[i] >> 5] >> (tiles[i] & 31) & 1) && !(ObjProps[OPNUM(id)].flags & RENDER_BLOCK)
             && !(objs[id].info.inst_flags & RENDER_BLOCK_FLAG))
            continue;

         ObjSpecHeader *h = &objSpecHeaders[objs[id].obclass];
         Obj o;

         same &= look(&n, &r, sizeof(r));
         same &= look(&n, &objRefs[r], sizeof(objRefs[r]));
         o = objs[id];
         o.info.time_remainder = 0;       /* only its frame counts */
         same &= look(&n, &o, sizeof(o));
         if (o.obclass == CLASS_CRITTER)  /* the rest is what it thinks */
            same &= look(&n, &objCritters[o.specID].current_posture, 1);
         else
            same &= look(&n, h->data + o.specID * h->struct_size, h->struct_size);
      }
   }
   same &= n == num_seen;
   num_seen = n;
   return same && n < MOST_LONGS - 100;
}

static void look_at_view(void)
{
   memset(&now, 0, sizeof(now));
   memcpy(now.camera, fr_camera_last, sizeof(now.camera));
   now.frame = _fr;
   now.flags = _fr_curflags;
   now.zoom = _fr->viewer_zoom;
   now.detail = _fr->detail;
   now.x = _fr->xtop;
   now.y = _fr->ytop;
   now.w = _fr->draw_canvas.bm.w;
   now.h = _fr->draw_canvas.bm.h;
   now.row = _fr->draw_canvas.bm.row;
   now.bits = _fr->draw_canvas.bm.bits;
   now.clut = curr_clut_table;
   now.infrared = player_struct.hardwarez_status[HARDWARE_GOGGLE_INFRARED];
   now.cam_mode = cam_mode;
   now.looker = fr_camera_getdef()->obj_id;
   now.prefs = gShockPrefs;
   memcpy(now.marked, hudobj_classes, sizeof(now.marked));
   memcpy(now.textures, animtextures, sizeof(now.textures));
   for (int i = 0; i < NUM_ANIM_TEXTURE_GROUPS; i++)
      now.textures[i].time_remainder = 0;
   now.world = _frp;
   memset(&now.world.time, 0, sizeof(now.world.time));
}

bool keep_view_same(void)
{
   bool still, same;

   moves = FALSE;
   want_picture = FALSE;
   if (!gShockPrefs.doKeepView || no_memory || global_fullmap->cyber) {
      have_picture = compared = FALSE;
      return FALSE;
   }
   look_at_view();
   still = memcmp(&now, &before, sizeof(now)) == 0;
   same = still && !too_many && num_tiles > 0;
   if (same) {
      bool known = compared;

      same = look_at_tiles() && known;
      compared = TRUE;
      /* After a change the next picture is kept at once if that was worth it the last time. */
      want_picture = known && (same ? !have_picture : was_shown);
   } else {
      before = now;
      compared = FALSE;
   }
   if (!same)
      was_shown = FALSE;
   have_picture &= same;
   checking = have_picture && gShockPrefs.doKeepView == 2;
   if (have_picture && !checking)
      return TRUE;
   if (checking)
      return FALSE;
   recording = TRUE;
   tiles_sum = sum_of_tiles();
   memset(have, 0, sizeof(have));
   memset(drawn, 0, sizeof(drawn));
   num_tiles = 0;
   too_many = FALSE;
   return FALSE;
}

void keep_view_tile(void)
{
   if (!recording)
      return;
   static const short around[] = {0, -MAP_XSIZE - 1, -MAP_XSIZE, -MAP_XSIZE + 1, -1, 1, MAP_XSIZE - 1, MAP_XSIZE, MAP_XSIZE + 1};

   int here = _fdt_mptr - MAP_MAP;

   drawn[here >> 5] |= 1UL << (here & 31);
   for (int i = 0; i < 9; i++) {
      int t = here + around[i];

      if (t < 0 || t >= MAP_TILES || (have[t >> 5] >> (t & 31) & 1))
         continue;
      have[t >> 5] |= 1UL << (t & 31);
      if (num_tiles < MOST_TILES)
         tiles[num_tiles++] = t;
      else
         too_many = TRUE;
   }
}

static void copy(grs_bitmap *bm, bool back)
{
   uchar *p = picture;

   for (int y = 0; y < bm->h; y++, p += bm->w)
      if (back)
         memcpy(bm->bits + y * bm->row, p, bm->w);
      else
         memcpy(p, bm->bits + y * bm->row, bm->w);
}

void keep_view_done(bool same, grs_bitmap *bm)
{
   recording = FALSE;
   if (checking) {
      int wrong = 0;

      for (int y = 0; y < bm->h; y++)
         for (int x = 0; x < bm->w; x++)
            wrong += bm->bits[y * bm->row + x] != picture[y * bm->w + x];
      wrong += current_num_hudobjs != hud_objects
               || memcmp(hud_rects, hudobj_vec, hud_objects * sizeof(hud_rects[0])) != 0;
      num_checked++;
      if (wrong || moves)
         printf("KEPT VIEW IS WRONG: %d pixels, moves %d\n", wrong, moves);
      checking = FALSE;
      return;
   }
   if (same) {
      num_kept++;
      was_shown = TRUE;
      copy(bm, TRUE);
      current_num_hudobjs = hud_objects;
      memcpy(hudobj_vec, hud_rects, sizeof(hud_rects));
      return;
   }
   if (!compared)
      return;
   if (moves || sum_of_tiles() != tiles_sum) {       /* other tiles than those that were compared */
      compared = FALSE;
      return;
   }
   if (!want_picture || (long)bm->w * bm->h > PICTURE_BYTES)
      return;
   if (picture == NULL) {
      if (platform_memory() > SPARE_MEMORY + PICTURE_BYTES)
         picture = malloc(PICTURE_BYTES);
      no_memory = picture == NULL;
      if (no_memory)
         return;
   }
   copy(bm, FALSE);
   hud_objects = current_num_hudobjs;
   memcpy(hud_rects, hudobj_vec, sizeof(hud_rects));
   have_picture = TRUE;
}
