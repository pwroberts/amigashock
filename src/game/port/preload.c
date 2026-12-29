/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The game loads pictures of creatures and doors, and sounds, when they are first needed. From a slow
   disk that stops it for several frames. With plenty of memory, all that can turn up on a level is
   loaded with the level. It stays in the cache of resources, which drops the oldest when memory runs out. */

#include "res.h"
#include "objects.h"
#include "objsim.h"
#include "objclass.h"
#include "objprop.h"
#include "objcrit.h"
#include "gamescr.h"
#include "platform.h"
#include "preload.h"

#define ENOUGH_FOR_LEVEL 8000000        /* bytes free: creatures and doors */
#define ENOUGH_FOR_ALL   14000000       /* the sounds and the art of the panels as well */

extern Id critter_id_table[NUM_CRITTER];
extern Id posture_bases[];
extern int texture_fnum, critter_fnum, critter_fnum2;

bool preload_off;
static bool wanted;

void preload_later(void)
{
   wanted = TRUE;
}

bool preload_everything(void)
{
   return platform_memory() >= ENOUGH_FOR_ALL;
}

static void get(Id id)
{
   if (id >= ID_MIN && id <= resDescMax && ResInUse(id) && ResPtr(id) == NULL)
      ResGet(id);
}

static void creature(int n)
{
   for (int p = 0; p < NUM_CRITTER_POSTURES; p++)
      if (p >= FIRST_FRONT_POSTURE)
         get(posture_bases[p] + n);
      else
         for (int view = 0; view < CritterProps[n].views; view++)
            get(posture_bases[p] + critter_id_table[n] + view);
}

void preload(void)
{
   uchar seen[NUM_CRITTER];

   if (!wanted)
      return;
   wanted = FALSE;
   if (preload_off || platform_memory() < ENOUGH_FOR_LEVEL)
      return;
   memset(seen, 0, sizeof(seen));
   for (ObjID id = objs[0].headused; id != OBJ_NULL; id = objs[id].next)
      if (objs[id].obclass == CLASS_CRITTER)
         seen[CPTRIP(ID2TRIP(id))] = 1;
      else if (objs[id].obclass == CLASS_DOOR)
         get(door_id(id));
   for (int n = 0; n < NUM_CRITTER; n++)
      if (seen[n])
         creature(n);
   if (!preload_everything())
      return;
   for (Id id = ID_MIN; id <= resDescMax; id++)
      if (ResInUse(id) && ResFilenum(id) != texture_fnum && ResFilenum(id) != critter_fnum && ResFilenum(id) != critter_fnum2)
         get(id);
}
