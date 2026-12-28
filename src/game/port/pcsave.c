/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "player.h"
#include "map.h"
#include "objects.h"
#include "objapp.h"
#include "objclass.h"
#include "objwpn.h"
#include "objwarez.h"
#include "objstuff.h"
#include "objgame.h"
#include "objcrit.h"
#include "textmaps.h"
#include "statics.h"
#include "lvldata.h"
#include "gamewrap.h"
#include "amap.h"
#include "effect.h"
#include "pathfind.h"
#include "schedule.h"
#include "trigger.h"
#include "render.h"
#include "mfdext.h"
#include "mfdint.h"
#include "mfdpanel.h"
#include "pcdata.h"

/* Where a level's resources are, counting from its first. */
enum {
   MAP_VERSION, OBJ_VERSION, FULLMAP, MAP_ELEMENTS, SCHEDULE, TEXTURES, OBJECTS, OBJ_REFS,
   CLASSES, DEFAULTS = CLASSES + NUM_CLASSES, MISC_VERSION = DEFAULTS + NUM_CLASSES, FLICKERS,
   ANIM_TEXTURES, CAMERAS, SURROGATES, GAMEDATA, NOTES, NOTES_END, PLAYER_STATE, PATHS,
   USED_PATHS, ANIMLIST, ANIM_COUNTER, SEMAPHORES
};

extern ObjID hack_cam_objs[NUM_HACK_CAMERAS], hack_cam_surrogates[NUM_HACK_CAMERAS];
extern height_semaphor h_sems[NUM_HEIGHT_SEMAPHORS];
extern int compare_events(void *e1, void *e2);

static const struct {
   void *all, *normal;     /* the level's objects of the class, and what a new one gets */
   short size, one;
   const char *fields;
} class_data[NUM_CLASSES] = {
#define CLASS(array, normal, fields) {array, &normal, sizeof(array), sizeof(normal), fields}
   CLASS(objGuns, default_gun, "3s2b"),
   CLASS(objAmmos, default_ammo, "3s"),
   CLASS(objPhysicss, default_physics, "4s2i 2s4b 2s4b 2s4b"),
   CLASS(objGrenades, default_grenade, "3s2b2s"),
   CLASS(objDrugs, default_drug, "3s"),
   CLASS(objHardwares, default_hardware, "3sb"),
   CLASS(objSoftwares, default_software, "3sbs"),
   CLASS(objBigstuffs, default_bigstuff, "4s2i"),
   CLASS(objSmallstuffs, default_smallstuff, "4s2i"),
   CLASS(objFixtures, default_fixture, "3s2b5is"),
   CLASS(objDoors, default_door, "4s4bs"),
   CLASS(objAnimatings, default_animating, "3s2bs"),
   CLASS(objTraps, default_trap, "3s2b5i"),
   CLASS(objContainers, default_container, "3s2i3bi"),
   CLASS(objCritters, default_critter, "3s3i2si 12b 2si"),
};

/* Everything else in a level that only needs its fields converted. */
#define PART(which, x, fields) {which, &x, sizeof(x), fields}
static const struct {
   short which;
   void *at;
   short size;
   const char *fields;
} parts[] = {
   PART(TEXTURES, loved_textures, "s"),
   PART(OBJECTS, objs, "beb4s 2s4b 2bs4b"),
   PART(OBJ_REFS, objRefs, "5s"),
   PART(ANIM_TEXTURES, animtextures, "2s3b"),
   PART(CAMERAS, hack_cam_objs, "s"),
   PART(SURROGATES, hack_cam_surrogates, "s"),
   PART(PATHS, paths, "4s20b"),
   PART(USED_PATHS, used_paths, "s"),
   PART(ANIMLIST, animlist, "sbsins"),
   PART(ANIM_COUNTER, anim_counter, "s"),
};
#define NUM_PARTS (sizeof(parts) / sizeof(*parts))

#define FULLMAP_FIELDS "5ipb3i 3ib2p"
/* The flags are four bytes in the file, and an int in memory. */
#define MAPELEM_FIELDS "4b2si4b"
#define GAMEDATA_FIELDS "s7bi| 2b2i7sbs| 2b2i7sbs| 2b2i7sbs"

/* The PC has 32 bytes of access puzzles, the Mac version 64. */
#define PLAYER_FIELDS \
   "21b 4b 3b 5i 2i b b 22s 6b s 2s4b i 14s 4b s 2b s 8b 2s 4b s i 64b 64s i b" \
   "i 4s 4b 10b 7e 7b 32b 256b 2b 2b 32b 32z 2b 15b 19b 15b 15b 7b 7b 294b 14b" \
   "35b 15b 19b b 32b 7b 7b 7s 2s s i s 10b 2s 4i i i 12i 2b s 6b b 2s b i i b i" \
   "9b"

/* The side panels keep what they show in bytes. The numbers of the PC's that have more than one
   byte need turning around, in either direction. */
static void turn_around(uchar *at, const char *sizes)
{
   for (; *sizes != 0; at += *sizes++ - '0')
      if (*sizes == '2')
         *(ushort *)at = port_le16(at);
      else if (*sizes == '4')
         *(ulong *)at = port_le32(at);
}

static void turn_panels(void)
{
#define PANEL(which) player_struct.mfd_func_data[which]
   turn_around(PANEL(MFD_ACCESSPANEL_FUNC), "4");
   turn_around(PANEL(MFD_BARK_FUNC), "42");
   turn_around(PANEL(MFD_EMAILMUG_FUNC), "22");
   turn_around(PANEL(MFD_CARD_FUNC), "44");
   turn_around(PANEL(MFD_ELEV_FUNC), "22");
#ifdef __m68k__
   /* The elevator's floors are bit fields, which start at the other end here. */
   for (int i = 4; i < 7; i++)
      PANEL(MFD_ELEV_FUNC)[i] = PANEL(MFD_ELEV_FUNC)[i] << 4 | PANEL(MFD_ELEV_FUNC)[i] >> 4;
#endif
   if (player_struct.mfd_all_slots[MFD_INFO_SLOT] == MFD_ACCESSPANEL_FUNC)
      turn_around(player_struct.mfd_access_puzzles + offsetof(wirePosPuzzle, our_id), "2");
}

/* A grid puzzle on the PC has its size, and its hint, in the bits of one byte each. */
#define PC_GRID_SIZE (8 + GRIDP_STATE_INTS * 4)

static bool has_grid(void)
{
   return player_struct.mfd_all_slots[MFD_INFO_SLOT] == MFD_GRIDPANEL_FUNC;
}

static void unpack_grid(void)
{
   gridFlowPuzzle *g = (gridFlowPuzzle *)player_struct.mfd_access_puzzles;
   uchar pc[PC_GRID_SIZE];

   memcpy(pc, g, sizeof(pc));
   memset(g, 0, sizeof(*g));
   g->gfLayout.our_id = port_le16(pc);
   g->gfLayout.rows = pc[2] & 7;
   g->gfLayout.cols = pc[2] >> 3 & 7;
   g->gfLayout.control_alg = pc[3];
   g->gfLayout.src = pc[4];
   g->gfLayout.dest = pc[5];
   g->gfLayout.have_won = pc[6];
   g->gfLayout.winmove_r = pc[7] & 7;
   g->gfLayout.winmove_c = pc[7] >> 3 & 7;
   g->gfLayout.winmove_f = pc[7] >> 6 & 1;
   for (int i = 0; i < GRIDP_STATE_INTS; i++)
      g->states[i] = port_le32(pc + 8 + 4 * i);
}

static void pack_grid(void)
{
   gridFlowPuzzle g;
   uchar *pc = player_struct.mfd_access_puzzles;

   memcpy(&g, pc, sizeof(g));
   memset(pc, 0, sizeof(player_struct.mfd_access_puzzles));
   *(ushort *)pc = g.gfLayout.our_id;
   pc[2] = g.gfLayout.rows | g.gfLayout.cols << 3;
   pc[3] = g.gfLayout.control_alg;
   pc[4] = g.gfLayout.src;
   pc[5] = g.gfLayout.dest;
   pc[6] = g.gfLayout.have_won;
   pc[7] = g.gfLayout.winmove_r | g.gfLayout.winmove_c << 3 | g.gfLayout.winmove_f << 6;
   memcpy(pc + 8, g.states, GRIDP_STATE_INTS * 4);
   turn_around(pc, "21111114444");
}

bool pc_load_player(void)
{
   if (!pc_resource(SAVE_GAME_ID_BASE + 1, &player_struct, sizeof(player_struct), PLAYER_FIELDS))
      return FALSE;
   turn_panels();
   if (has_grid())
      unpack_grid();
   return TRUE;
}

bool pc_save_player(int fd)
{
   bool ok;

   turn_panels();
   if (has_grid())
      pack_grid();
   ok = pc_save_resource(SAVE_GAME_ID_BASE + 1, &player_struct, sizeof(player_struct),
                         PLAYER_FIELDS, fd);
   turn_panels();
   if (has_grid())
      unpack_grid();
   return ok;
}

/* What an event's four bytes of data are. */
static const char *event_fields(ushort type)
{
   switch (type) {
   case GRENADE_SCHED_EVENT: return "3s2b";
   case DOOR_SCHED_EVENT:
   case TRAP_SCHED_EVENT:
   case EMAIL_SCHED_EVENT: return "4s";
   default: return "2s4b";
   }
}

static bool load_events(Id id, Schedule *s, int fullness)
{
   PQueue *q = &s->queue;
   const uchar *from;

   q->fullness = 0;
   q->elemsize = sizeof(SchedEvent);
   q->comp = compare_events;
   if (fullness <= 0)
      return TRUE;
   if (!ResInUse(id) || ResSize(id) < fullness * sizeof(SchedEvent)
       || (from = (const uchar *)ResLock(id)) == NULL)
      return FALSE;
   if (fullness > q->size) {
      char *vec = (char *)NewPtr(fullness * sizeof(SchedEvent));

      if (vec == NULL) {
         ResUnlock(id);
         return FALSE;
      }
      DisposePtr(q->vec);
      q->vec = vec;
      q->size = fullness;
   }
   for (int i = 0; i < fullness; i++, from += sizeof(SchedEvent))
      pc_convert(q->vec + i * sizeof(SchedEvent), from, sizeof(SchedEvent),
                 event_fields(port_le16(from + 2)));
   q->fullness = fullness;
   ResUnlock(id);
   return TRUE;
}

/* The PC version writes `count' events, whether there are that many or not. */
static bool save_events(Id id, Schedule *s, int count, int fd)
{
   PQueue *q = &s->queue;
   SchedEvent *all = (SchedEvent *)NewPtrClear(count * sizeof(SchedEvent));
   bool ok;

   if (all == NULL)
      return FALSE;
   for (int i = 0; i < min(count, q->fullness); i++) {
      all[i] = ((SchedEvent *)q->vec)[i];
#if PORT_BIG_ENDIAN
      /* They're written as shorts: swap the ones that are really two bytes. */
      {
         const char *fields = event_fields(all[i].type);
         uchar *data = (uchar *)all[i].data, t;

         if (fields[0] == '2')
            t = data[0], data[0] = data[1], data[1] = t;
         if (fields[0] != '4')
            t = data[2], data[2] = data[3], data[3] = t;
      }
#endif
   }
   ok = pc_save_resource(id, all, count * sizeof(SchedEvent), "4s", fd);
   DisposePtr((Ptr)all);
   return ok;
}

bool pc_load_schedule(Id header, Id events, Schedule *s)
{
   Schedule file;

   return pc_resource(header, &file, sizeof(file), "3ib2p")
          && load_events(events, s, file.queue.fullness);
}

bool pc_save_schedule(Id header, Id events, Schedule *s, int fd)
{
   return pc_save_resource(header, s, sizeof(*s), "3ib2p", fd)
          && save_events(events, s, s->queue.size, fd);
}

/* The PC's compiler starts at the low bit: the floor flag is bit 0, the key above it. */
static uchar swap_semaphor(uchar b, bool load)
{
#if PORT_BIG_ENDIAN
   return load ? b >> 1 | b << 7 : b << 1 | b >> 7;
#else
   return b;
#endif
}

static void swap_semaphors(bool load)
{
   for (int i = 0; i < NUM_HEIGHT_SEMAPHORS; i++) {
      uchar *b = (uchar *)&h_sems[i] + 2;

      *b = swap_semaphor(*b, load);
   }
}

bool pc_load_level(Id id)
{
   Schedule sched = global_fullmap->sched[0];
   int events, notes_end;
   bool ok;

   ok = pc_resource(id + FULLMAP, global_fullmap, sizeof(FullMap), FULLMAP_FIELDS);
   global_fullmap->map = (MapElem *)static_map;
   events = global_fullmap->sched[0].queue.fullness;
   global_fullmap->sched[0] = sched;
   global_fullmap->sched[0].queue.grow = TRUE;
   ok &= load_events(id + SCHEDULE, &global_fullmap->sched[0], events);
   ok &= pc_resource(id + MAP_ELEMENTS, static_map, MAP_XSIZE * MAP_YSIZE * sizeof(MapElem),
                     MAPELEM_FIELDS);
   map_set_default(global_fullmap);

   for (int i = 0; i < NUM_PARTS; i++)
      ok &= pc_resource(id + parts[i].which, parts[i].at, parts[i].size, parts[i].fields);
   for (int i = 0; i < NUM_CLASSES; i++) {
      ok &= pc_resource(id + CLASSES + i, class_data[i].all, class_data[i].size,
                        class_data[i].fields);
      ok &= pc_resource(id + DEFAULTS + i, class_data[i].normal, class_data[i].one,
                        class_data[i].fields);
   }
   ok &= pc_resource(id + GAMEDATA, &level_gamedata, sizeof(level_gamedata), GAMEDATA_FIELDS);
   ok &= pc_resource(id + NOTES, amap_str_reref(0), AMAP_STRING_SIZE, "b");
   if (pc_resource(id + NOTES_END, &notes_end, sizeof(int), "i"))
      amap_str_startup(notes_end);
   else
      ok = FALSE;
   ok &= pc_resource(id + SEMAPHORES, h_sems, sizeof(h_sems), "b");
   swap_semaphors(TRUE);
   return ok;
}

bool pc_save_level(Id id, int fd)
{
   PQueue *q = &global_fullmap->sched[0].queue;
   int notes_end = amap_str_deref(amap_str_next());
   bool ok;

   ok = pc_save_resource(id + FULLMAP, global_fullmap, sizeof(FullMap), FULLMAP_FIELDS, fd);
   ok &= pc_save_resource(id + MAP_ELEMENTS, static_map, MAP_XSIZE * MAP_YSIZE * sizeof(MapElem),
                          MAPELEM_FIELDS, fd);
   ok &= save_events(id + SCHEDULE, &global_fullmap->sched[0], min(q->fullness + 1, q->size), fd);
   for (int i = 0; i < NUM_PARTS; i++)
      ok &= pc_save_resource(id + parts[i].which, parts[i].at, parts[i].size, parts[i].fields, fd);
   for (int i = 0; i < NUM_CLASSES; i++) {
      ok &= pc_save_resource(id + CLASSES + i, class_data[i].all, class_data[i].size,
                             class_data[i].fields, fd);
      ok &= pc_save_resource(id + DEFAULTS + i, class_data[i].normal, class_data[i].one,
                             class_data[i].fields, fd);
   }
   level_gamedata.size = 94;           /* what it is on the PC */
   ok &= pc_save_resource(id + GAMEDATA, &level_gamedata, sizeof(level_gamedata), GAMEDATA_FIELDS, fd);
   ok &= pc_save_resource(id + NOTES, amap_str_reref(0), AMAP_STRING_SIZE, "b", fd);
   ok &= pc_save_resource(id + NOTES_END, &notes_end, sizeof(int), "i", fd);
   ok &= pc_save_resource(id + PLAYER_STATE, player_struct.edms_state, 12 * sizeof(fix), "i", fd);
   swap_semaphors(FALSE);
   ok &= pc_save_resource(id + SEMAPHORES, h_sems, sizeof(h_sems), "b", fd);
   swap_semaphors(TRUE);
   return ok;
}
