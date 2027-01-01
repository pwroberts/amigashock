/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The commands:

     new               starts a new game, without the menu
     go LEVEL X Y H    puts the player on a tile of a level, looking to H (0 north, 64 east, 128 south, 192 west)
     arm WEAPON        gives a loaded weapon and takes it in hand, see the list below; or "pulser", for cyberspace, or
                       "lantern", which it switches on
     safe N            1: the player can be wounded, but not killed (see damage_player), and has energy
     scene NAME TITLE  ends the scene before, and shows the title on black until roll
     roll              the scene really starts: its time counts from here, and the Mac films it (SHOCK_FILM)
     walk X Y [N]      walks to a tile by the keys; fails if it takes more than N 28ths of a second (300)
     dash X Y [N]      the same, running
     fly X Y [N]       the same, in cyberspace
     sweep H N         turns to heading H, evenly over N 28ths, for a camera to look around
     look H            turns by the keys
     fight N           shoots at the nearest creature in sight until it is dead, for N 28ths at most; fails if none was hurt
     summary           ends the last scene, and prints and shows how many went well
     survey            prints the level's map and its objects, to find places for scenes

   At rate 10 a frame is a 28th of a second. At rate 0 the time is the real one, however long the frames take. */

#include "player.h"
#include "objects.h"
#include "objcrit.h"
#include "objprop.h"
#include "objsim.h"
#include "objwpn.h"
#include "objwarez.h"
#include "otrip.h"
#include "tilename.h"
#include "mainloop.h"
#include "gamewrap.h"
#include "gamestrn.h"
#include "combat.h"
#include "gamescr.h"
#include "frtypes.h"
#include "frprotox.h"
#include "physics.h"
#include "init.h"
#include "hkeyfunc.h"
#include "loops.h"
#include "gr2ss.h"
#include "softdef.h"
#include "wares.h"
#include "weapons.h"
#include "olhext.h"
#include "mapflags.h"
#include "platform.h"
#include "prefs.h"
#include "script.h"
#include "preload.h"
#include "amap.h"
#include "damage.h"
#include "hud.h"
#include "mfdext.h"
#include "newmfd.h"
#include "miscqvar.h"
#include "musicai.h"
#include "mactune.h"
#include "tour.h"

static void check_fresh(void);
extern void select_current_target(ObjID id, bool force_mfd);
extern void hudobj_set_id(short id, bool val);
extern void init_newmfd(void);
extern void musicai_clear(void);
extern bool reload_weapon_hotkey(short keycode, ulong context, void *data);
extern errtype trap_teleport_func(int x, int y, int z, int level);
extern void get_phys_state(int ph, State *new_state, ObjID id);
extern g3s_vector main_view_vectors[];
extern Pelvis standard_pelvis;

/* What the player can see from where, as in target.c. */
#define VISIBLE_MASS  fix_make(0, 0xC00)
#define VISIBLE_SIZE  fix_make(0, 0xC00)
#define VISIBLE_SPEED fix_make(2, 0)
#define VISIBLE_RANGE fix_make(20, 0)

static const struct { const char *name; int triple; } weapons[] = {
   {"minipistol", MINIPISTOL_TRIPLE}, {"dartgun", DARTPISTOL_TRIPLE}, {"magnum", MAGNUM_TRIPLE},
   {"assault", ASSAULTRFL_TRIPLE}, {"riotgun", RIOTGUN_TRIPLE}, {"flechette", FLECHETTE_TRIPLE},
   {"skorpion", SKORPION_TRIPLE}, {"magpulse", MAGPULSE_TRIPLE}, {"railgun", RAILGUN_TRIPLE},
   {"pipe", BATON_TRIPLE}, {"rapier", LASERAPIER_TRIPLE}, {"sparq", PHASER_TRIPLE}, {"blaster", BLASTER_TRIPLE},
   {"ionbeam", IONBEAM_TRIPLE}, {"stungun", STUNGUN_TRIPLE}, {"plasma", PLASMABEAM_TRIPLE},
};

static enum { NOTHING, WALK, DASH, LOOK, SWEEP, FIGHT, FLY } doing;
bool tour_safe;
static bool new_level;
static int to_x, to_y, passed, most;      /* 28ths of a second */
static long started, last_turn;
static fixang to_angle, from_angle;
static const char *held_turn, *held_go, *held_shift;
static ObjID prey;
static int prey_triple, prey_hits, first_hits, rounds_before, hits_before, aimed, pressed, reloaded;
static bool button, was_fresh;

char tour_scene[32];                       /* while it is rolling */
static char scene[32], bad_scenes[200];
static int scenes, bad, fails_before;
static long scene_frames, scene_from, loading_from, title_from, title_time;

static void end_scene(void)
{
   if (scene[0] == 0)
      return;
   scenes++;
   if (script_fails() > fails_before) {
      bad++;
      if (strlen(bad_scenes) + strlen(scene) + 2 < sizeof(bad_scenes)) {
         strcat(bad_scenes, bad % 4 == 1 ? "|" : " ");
         strcat(bad_scenes, scene);
      }
   }
   printf("scene %s: %s\n", scene, script_fails() > fails_before ? "FAILED" : "ok");
   /* "time": tools/play.py doesn't compare it. */
   printf("time of %s: %ld frames, %ld ms each, and %ld ms of loading; title %ld ms\n", scene, scene_frames,
          (script_ticks() - scene_from) * 25 / 7 / max(scene_frames, 1), (script_loading - loading_from) * 25 / 7,
          title_time * 25 / 7);
   scene[0] = tour_scene[0] = 0;
}

static void begin_scene(const char *name, char *title)
{
   end_scene();
   if (tour_safe)
      musicai_clear();
   strcpy(scene, name);
   fails_before = script_fails();
   script_title(title, TRUE);
   script_curtain = preload_off = TRUE;       /* loading ahead would only be waited for */
   title_from = platform_ticks();
}

/* The theme of Maintenance and Flight deck has no notes, only the sounds of machines, which start with the next half of a piece: here
   at once, as the piece before them can't be heard. */
static void hear_machines(void)
{
   extern int score_playing;
   extern char mlimbs_machine;
   extern uchar music_layer(int piece, int half);
   int piece = MacTunePlaying();

   if (!new_level || !music_on || score_playing != NO_MUSIC_ZONE || mlimbs_machine == 0 || piece < 0 || piece == MUSIC_NONE)
      return;
   current_request[0].pieceID = piece;
   current_request[1].pieceID = music_layer(piece, 0);
   MacTuneStartCurrentTheme();
   new_level = FALSE;
}

static void roll(void)
{
   strcpy(tour_scene, scene);
   if (script_real_time())
      script_wait(title_from + 560);          /* time to read the title, if loading took less */
   title_time = platform_ticks() - title_from;
   script_curtain = FALSE;
   if (tour_safe) {                           /* a creature may have been quicker than the title */
      player_struct.hit_points = max(player_struct.hit_points, PLAYER_MAX_HP * 5 / 6);
      player_struct.cspace_hp = PLAYER_MAX_HP;
      musicai_clear();                        /* or the music's alarm for much damage goes on for the rest of the tour */
   }
   check_fresh();
   scene_frames = 0;
   scene_from = script_ticks();
   loading_from = script_loading;
}

static void summary(void)
{
   char text[300];

   end_scene();
   printf("tour: %d scenes, %d failed\n", scenes, bad);
   if (bad == 0)
      sprintf(text, "All %d scenes went well.", scenes);
   else
      sprintf(text, "%d of %d scenes failed:|%s", bad, scenes, bad_scenes);
   script_title(text, TRUE);
}

static void hold(const char **held, const char *want)
{
   if (*held == want)
      return;
   if (*held != NULL)
      script_key(*held, FALSE);
   if (want != NULL)
      script_key(want, TRUE);
   *held = want;
}

static void let_go(void)
{
   hold(&held_turn, NULL);
   hold(&held_go, NULL);
   hold(&held_shift, NULL);
}

/* 0 is east and it goes on to the north, as in the physics. */
static fixang facing(void)
{
   State s;

   get_phys_state(objs[PLAYER_OBJ].info.ph, &s, PLAYER_OBJ);
   return fixrad_to_fixang(s.alpha);
}

static fixang from_heading(int h)
{
   return (fixang)((64 - h) << 8);
}

/* In cyberspace the alpha of EDMS_get_state is no angle but a part of a quaternion; EDMS_holistic_teleport
   takes an angle in both worlds. */
static void face(fixang angle)
{
   State s;

   EDMS_get_state(objs[PLAYER_OBJ].info.ph, &s);
   s.alpha = fix_mul(angle, fix_2pi);
   EDMS_holistic_teleport(objs[PLAYER_OBJ].info.ph, &s);
}

/* Holds the key that turns towards an angle. Returns how far it is. */
static int turn_to(fixang angle, int near_enough)
{
   short off = (short)(angle - facing());
   bool cyber = global_fullmap->cyber;
   long now = script_ticks(), since = now - last_turn;

   last_turn = now;
   if (since > 14 && !cyber) {
      /* On a slow machine a key turns too far within one frame, back and forth: as with the mouse, only so far. */
      int far = min(abs(off), 100 * min(since, 280));

      hold(&held_turn, NULL);
      if (abs(off) > near_enough)
         face(facing() + (off > 0 ? far : -far));
      return abs(off) - far;
   }

   hold(&held_turn, off > near_enough ? cyber ? "a" : "left" : off < -near_enough ? cyber ? "d" : "right" : NULL);
   return abs(off);
}

static void finish(const char *what, const char *problem)
{
   let_go();
   doing = NOTHING;
   if (problem != NULL) {
      printf("%s: after %d at %d %d\n", what, passed, PLAYER_BIN_X, PLAYER_BIN_Y);
      script_fail(what, problem);
   } else
      printf("%s: ok, %d, at %d %d\n", what, passed, PLAYER_BIN_X, PLAYER_BIN_Y);
}

/* Not by a key, which would turn by fits and starts at so slow a pace. */
static void sweep_frame(void)
{
   short all = (short)(to_angle - from_angle);

   face(from_angle + all * min(passed, most) / most);
   if (passed >= most)
      finish("sweep", abs((short)(facing() - to_angle)) > 0x200 ? "didn't turn" : NULL);
}

bool tour_music_later;                     /* the menu's music plays on until the first place is there */
#define music_later tour_music_later

static void new_game(void)
{
   extern bool clear_player_data;
   extern bool create_initial_game_func(short, ulong, void *);
   extern void new_game_options(void), gamma_dealfunc(uint gamma_qvar);

   if (music_on) {                     /* start_music() does nothing until then. The player's choice isn't touched: it may get saved */
      music_later = TRUE;
      music_on = FALSE;
   }
   clear_player_data = TRUE;
   object_data_load();
   if (PLAYER_OBJ != OBJ_NULL && objs[PLAYER_OBJ].obclass == CLASS_CRITTER)
      obj_destroy(PLAYER_OBJ);
   for (int i = 0; i < 4; i++)
      player_struct.difficulty[i] = 2;
   player_struct.level = 0xFF;
   create_initial_game_func(0, 0, 0);
   new_game_options();                 /* without them, the picture is too dark */
   gamma_dealfunc(QUESTVAR_GET(GAMMACOR_QVAR));
   olh_overlay_on = FALSE;             /* the help that comes with a new game */
   if (olh_active) {
      toggle_olh_func(0, 0, NULL);
      gShockPrefs.goOnScreenHelp = TRUE;        /* that has saved the options: the player's stay as they were */
      SavePrefs();
   }
   change_mode_func(0, 0, (void *)GAME_LOOP);
}

/* The player as at the start of a new game, in the same place of the same world. As a saved game is loaded,
   what is active ends first: it isn't only in player_struct. Without all of this, a scene would begin with
   the poison, wounds, patches and lights of the one before. */
static void fresh(void)
{
   extern void hud_shutdown_lines(void), drug_closedown(bool), hardware_closedown(bool), startup_game(bool);
   extern ulong time_until_shodan_avatar;
   extern short enviro_edrain_rate;
   extern int secret_render_fx;
   Player *was = malloc(sizeof(Player)), *p = &player_struct;
   bool cyber = global_fullmap->cyber;

   if (was == NULL) {
      script_fail("fresh", "no memory");
      return;
   }
   let_go();
   hud_shutdown_lines();
   drug_closedown(TRUE);
   hardware_closedown(TRUE);
   if (p->curr_target != OBJ_NULL)
      hudobj_set_id(p->curr_target, FALSE);
   for (int i = 0; i < NUM_GENERAL_SLOTS; i++)
      if (p->inventory[i] != OBJ_NULL)
         obj_destroy(p->inventory[i]);
   *was = *p;
   init_player(p);

   /* Time, place and what has happened in the world go on. */
   p->rep = was->rep;
   p->level = was->level;
   p->realspace_level = was->realspace_level;
   p->realspace_loc = was->realspace_loc;
   p->version_num = was->version_num;
   p->game_time = was->game_time;
   p->last_second_update = was->last_second_update;
   p->last_drug_update = was->last_drug_update;
   p->last_ware_update = was->last_ware_update;
   p->last_anim_check = was->last_anim_check;
   p->last_bob = was->last_bob;
   p->queue_time = was->queue_time;
   p->deltat = was->deltat;
   p->terseness = was->terseness;
   memcpy(p->level_diff_zorched, was->level_diff_zorched, sizeof(p->level_diff_zorched));
   memcpy(p->initial_shodan_vals, was->initial_shodan_vals, sizeof(p->initial_shodan_vals));
   memcpy(p->questbits, was->questbits, sizeof(p->questbits));
   memcpy(p->questvars, was->questvars, sizeof(p->questvars));
   memcpy(p->edms_state, was->edms_state, sizeof(p->edms_state));
   if (cyber) {
      /* The panels there are others, and hidden. */
      memcpy(p->mfd_virtual_slots, was->mfd_virtual_slots, sizeof(p->mfd_virtual_slots));
      memcpy(p->mfd_slot_status, was->mfd_slot_status, sizeof(p->mfd_slot_status));
      memcpy(p->mfd_all_slots, was->mfd_all_slots, sizeof(p->mfd_all_slots));
      memcpy(p->mfd_func_status, was->mfd_func_status, sizeof(p->mfd_func_status));
      memcpy(p->mfd_func_data, was->mfd_func_data, sizeof(p->mfd_func_data));
      memcpy(p->mfd_current_slots, was->mfd_current_slots, sizeof(p->mfd_current_slots));
      memcpy(p->mfd_empty_funcs, was->mfd_empty_funcs, sizeof(p->mfd_empty_funcs));
      memcpy(p->mfd_save_slot, was->mfd_save_slot, sizeof(p->mfd_save_slot));
      p->mfd_save_vis = was->mfd_save_vis;
      p->current_active = ACTIVE_COMBAT_SOFT;
      p->hud_modes = was->hud_modes & HUD_CYBERTIME;
      time_until_shodan_avatar = p->game_time + p->cspace_time_base;
   } else {
      init_newmfd();
      startup_game(TRUE);
   }
   enviro_edrain_rate = 0;
   secret_render_fx = 0;
   free(was);
   was_fresh = TRUE;
}

/* What a scene mustn't begin with, but for what the place itself does to the player. */
static void check_fresh(void)
{
   const Player *p = &player_struct;
   MapElem *tile = MAP_GET_XY(PLAYER_BIN_X, PLAYER_BIN_Y);
   char left[100] = "";

   for (int i = 0; i < NUM_DAMAGE_TYPES; i++)
      if (p->hit_points_lost[i] > 0 && !(i == RADIATION_TYPE - 1 && me_hazard_rad(tile)) && !(i == BIO_TYPE - 1 && me_hazard_bio(tile)))
         sprintf(left + strlen(left), " poison%d", i);
   for (int i = 0; i < NUM_DRUGZ; i++)
      if (p->drug_status[i] != 0)
         sprintf(left + strlen(left), " patch%d", i);
   for (int i = 0; i < NUM_HARDWAREZ; i++)
      if (WareActive(p->hardwarez_status[i]) && !p->hardwarez[i])
         sprintf(left + strlen(left), " ware%d", i);
   if (p->hit_points < 200 || p->cspace_hp < 200)
      strcat(left, " wounds");
   if (p->energy < 245)
      strcat(left, " energy");
   if (p->rad_post_expose != 0 || p->bio_post_expose != 0)
      strcat(left, " exposure");
   if (p->fatigue > 1000 || p->posture != 0 || p->rounds_fired != 0)
      strcat(left, " effort");
   if (!was_fresh)
      strcat(left, " everything: no fresh");
   if (left[0] != 0)
      script_fail("the player isn't fresh:", left);
   was_fresh = FALSE;
}

/* Things for the player's inventory, by their numbers in otrip.h. For a weapon, how many cartridges it comes with. */
static void give(int triple, int n)
{
   Player *p = &player_struct;
   int type = TRIP2TY(triple);

   switch (TRIP2CL(triple)) {
      case CLASS_GUN:
         for (int i = 0; i < NUM_WEAPON_SLOTS; i++) {
            weapon_slot *w = &p->weapons[i];

            if (w->type != EMPTY_WEAPON_SLOT)
               continue;
            memset(w, 0, sizeof(*w));
            w->type = TRIP2SC(triple);
            w->subtype = type;
            if (w->type == GUN_SUBCLASS_BEAM || w->type == GUN_SUBCLASS_BEAMPROJ)
               w->setting = 40;
            else if (w->type != GUN_SUBCLASS_HANDTOHAND) {
               int takes = GunProps[CPTRIP(triple)].useable_ammo_type, k = 0, ammo;

               while (k < 3 && !(AMMOTYPE_TYPE(takes) >> k & 1))
                  k++;
               ammo = CPTRIP(MAKETRIP(CLASS_AMMO, AMMOTYPE_SUBCLASS(takes), k));
               w->ammo_type = k;
               w->ammo = AmmoProps[ammo].cartridge_size;
               p->cartridges[ammo] += n;
            }
            return;
         }
         script_fail("give", "no room for a weapon");
         return;
      case CLASS_AMMO: p->cartridges[CPTRIP(triple)] += n; return;
      case CLASS_GRENADE: p->grenades[CPTRIP(triple)] = n; return;
      case CLASS_DRUG: p->drugs[CPTRIP(triple)] = n; return;
      case CLASS_HARDWARE:
         p->hardwarez[CPTRIP(triple)] = n;
         /* hardware_add_specials without its flying rectangle: that shows frames, and so runs the script, while it flies. */
         if (triple == NAV_HARD_TRIPLE) {
            for (int i = 0; i < (NUM_O_AMAP); i++)
               amap_version_set(i, n);
            mfd_notify_func(MFD_MAP_FUNC, MFD_MAP_SLOT, TRUE, MFD_ACTIVE, TRUE);
         } else if (triple == TARG_GOG_TRIPLE)
            mfd_notify_func(MFD_TARGET_FUNC, MFD_TARGET_SLOT, TRUE, MFD_ACTIVE, TRUE);
         else if (triple == SHIELD_HARD_TRIPLE)
            SHIELD_SETTING_SET(p->hardwarez_status[CPTRIP(triple)], n - 1);
         return;
      case CLASS_SOFTWARE:
         if (TRIP2SC(triple) == 0)
            p->softs.combat[type] = n;
         else if (TRIP2SC(triple) == 1)
            p->softs.defense[type] = n;
         else
            p->softs.misc[type + (TRIP2SC(triple) == 2 ? 0 : NUM_ONESHOT_SOFTWARE)] = n;
         return;
      case CLASS_SMALLSTUFF:
         for (int i = 0; i < NUM_GENERAL_SLOTS && n > 0; i++)
            if (p->inventory[i] == OBJ_NULL) {
               ObjID id = obj_create_base(triple);

               if (id == OBJ_NULL)
                  break;
               p->inventory[i] = id;
               n--;
            }
         if (n > 0)
            script_fail("give", "no room for an object");
         return;
      default: script_fail("give", "what is that?"); return;
   }
}

extern ulong obj_check_time;

static void go(int level, int x, int y, int h)
{
   extern void shock_alloc_ipal(void);
   extern ObjLoc recall_objloc;
   MapElem *tile;
   ObjLoc at;

   if (level != player_struct.level) {
      trap_teleport_func(0x4000, 0x4000, 0x4000, level);
      new_level = TRUE;
      obj_check_time = 0;                     /* so that the game looks at once what is near */
   }
   if (player_struct.level != level) {
      script_fail("go", "the level didn't load");
      return;
   }
   tile = MAP_GET_XY(x, y);
   if (me_tiletype(tile) == TILE_SOLID)
      script_fail("go", "that is inside a wall");
   at = objs[PLAYER_OBJ].loc;
   at.x = (x << 8) + 0x80;
   at.y = (y << 8) + 0x80;
   at.h = h;
   at.p = at.b = 0;
   if (global_fullmap->cyber) {
      shock_alloc_ipal();              /* as when going there the proper way */
      at.z = obj_height_from_fix((fix_from_map_height(me_height_flr(tile))
                                  + fix_from_map_height(MAP_HEIGHTS - 1 - me_height_ceil(tile))) / 2);
   } else
      at.z = obj_height_from_fix((standard_pelvis.height >> 1) + fix_from_map_height(me_height_flr(tile)));
   obj_move_to(PLAYER_OBJ, &at, TRUE);
   recall_objloc = at;
   if (music_later) {
      music_later = FALSE;
      start_music();
   }
}

static void arm(const char *name)
{
   if (strcmp(name, "lantern") == 0) {
      int n = CPTRIP(LANTERN_HARD_TRIPLE);

      LAMP_SETTING_SET(player_struct.hardwarez_status[n], max(player_struct.hardwarez[n], 1) - 1);
      if (!WareActive(player_struct.hardwarez_status[n]))
         use_ware(WARE_HARD, n);
      return;
   }
   if (strcmp(name, "pulser") == 0) {          /* for cyberspace */
      player_struct.actives[ACTIVE_COMBAT_SOFT] = SOFTWARE_PULSER;
      return;
   }
   for (int i = 0; i < sizeof(weapons) / sizeof(*weapons); i++)
      if (strcmp(weapons[i].name, name) == 0)
         for (int k = 0; k < NUM_WEAPON_SLOTS; k++) {
            const weapon_slot *w = &player_struct.weapons[k];

            if (w->type != TRIP2SC(weapons[i].triple) || w->subtype != TRIP2TY(weapons[i].triple))
               continue;
            player_struct.actives[ACTIVE_WEAPON] = k;
            change_selected_weapon(k);
            chg_set_flg(INVENTORY_UPDATE);
            set_inventory_mfd(MFD_INV_WEAPON, k, TRUE);
            mfd_notify_func(MFD_WEAPON_FUNC, MFD_WEAPON_SLOT, TRUE, MFD_ACTIVE, TRUE);
            if (player_struct.hardwarez[HARDWARE_AUTOMAP])
               mfd_change_slot(MFD_RIGHT, MFD_MAP_SLOT);
            return;
         }
   script_fail("the player doesn't have a", name);
}

static bool alive(ObjID id)
{
   return id != OBJ_NULL && objs[id].active && objs[id].obclass == CLASS_CRITTER && ID2TRIP(id) == prey_triple
      && get_crit_posture(objs[id].specID) != DEATH_CRITTER_POSTURE;
}

static ObjID nearest(ObjID but)
{
   ObjID best = OBJ_NULL;
   int best_far = 0;

   for (ObjSpecID s = objCritters[0].id; s != OBJ_SPEC_NULL; s = objCritters[s].next) {
      ObjID id = objCritters[s].id;
      int dx = objs[id].loc.x - objs[PLAYER_OBJ].loc.x, dy = objs[id].loc.y - objs[PLAYER_OBJ].loc.y;
      int far = abs(dx) + abs(dy);
      short off = (short)(fix_atan2(dy << 8, dx << 8) - facing());

      if (abs(off) > 0x2000)
         far *= 4;                     /* better one in front */

      if (id == PLAYER_OBJ || id == but || !CHECK_OBJ_PH(id) || get_crit_posture(s) == DEATH_CRITTER_POSTURE
          || (best != OBJ_NULL && far >= best_far))
         continue;
      if (ray_cast_objects(PLAYER_OBJ, id, VISIBLE_MASS, VISIBLE_SIZE, VISIBLE_SPEED, VISIBLE_RANGE) == id) {
         best = id;
         best_far = far;
      }
   }
   return best;
}

/* Where on the screen something in this direction is, the other way round from find_fire_vector. */
static bool on_screen(fix x, fix y, fix z, short *sx, short *sy)
{
   fauxrend_context *fr = (fauxrend_context *)_current_fr_context;
   const g3s_vector *v = main_view_vectors;
   fix d[3] = {x, z, y}, c[3], r[3], u[3];
   int64_t dc = 0, dr = 0, du = 0, cc = 0, rr = 0, uu = 0;

   for (int i = 0; i < 3; i++) {
      fix a[4];

      for (int j = 0; j < 4; j++)
         a[j] = i == 0 ? v[j].gX : i == 1 ? -v[j].gY : v[j].gZ;
      /* In 32 bits: GCC gets the division of a 64-bit number wrong here (tools/check_signmask.py). */
      c[i] = (a[0] + a[1] + a[2] + a[3]) / 4;
      r[i] = (a[0] - a[3]) / 2;             /* from the middle to the right edge */
      u[i] = (a[1] - a[0]) / 2;             /* and to the lower one */
      dc += (int64_t)d[i] * c[i], dr += (int64_t)d[i] * r[i], du += (int64_t)d[i] * u[i];
      cc += (int64_t)c[i] * c[i], rr += (int64_t)r[i] * r[i], uu += (int64_t)u[i] * u[i];
   }
   cc >>= 16, rr >>= 16, uu >>= 16, dc >>= 16, dr >>= 16, du >>= 16;
   if (dc <= 0 || cc == 0 || rr == 0 || uu == 0)
      return FALSE;
   /* (dr / rr) / (dc / cc), in 1024ths */
   dr = dr * 1024 / rr * cc / dc;
   du = du * 1024 / uu * cc / dc;
   if (llabs(dr) > 1000)
      return FALSE;
   du = du > 900 ? 900 : du < -900 ? -900 : du;      /* right at the feet */
   *sx = fr->xtop + fr->xwid / 2 + dr * fr->xwid / 2048;
   *sy = fr->ytop + fr->ywid / 2 + du * fr->ywid / 2048;
   return TRUE;
}

static void fight_frame(void)
{
   State me, it;
   short x, y;
   bool shoot, automatic;
   const weapon_slot *w = &player_struct.weapons[player_struct.actives[ACTIVE_WEAPON]];
   char name[80];

   if (alive(prey)) {
      prey_hits = objs[prey].info.current_hp;
   } else if (prey != OBJ_NULL || passed >= most) {
      if (prey != OBJ_NULL)
         prey_hits = 0;
   }
   if ((prey != OBJ_NULL && !alive(prey)) || passed >= most) {
      mouse_put(160, 80, 0);
      name[0] = 0;
      if (prey != OBJ_NULL)
         get_object_long_name(prey_triple, name, sizeof(name));
      printf("fight: %s (%x), %d hits left of %d, %d rounds, %d of them hit, player has %d\n", name, prey_triple,
             prey_hits, first_hits, player_struct.rounds_fired - rounds_before, player_struct.num_hits - hits_before,
             player_struct.hit_points);
      finish("fight", prey == OBJ_NULL ? "found nobody" : prey_hits >= first_hits ? "nothing hit" : NULL);
      return;
   }
   if (prey == OBJ_NULL) {
      prey = nearest(OBJ_NULL);
      if (prey == OBJ_NULL)
         return;
      prey_triple = ID2TRIP(prey);
      first_hits = prey_hits = objs[prey].info.current_hp;
      if (!global_fullmap->cyber)
         select_current_target(prey, TRUE);     /* for those who have an identifier */
   }
   if (aimed != 0 && passed - aimed > 70 && prey_hits >= first_hits) {     /* something is in the way */
      ObjID other = nearest(prey);

      aimed = 0;
      if (other != OBJ_NULL) {
         printf("fight: another one, %x\n", ID2TRIP(other));
         prey = other;
         prey_triple = ID2TRIP(prey);
         first_hits = prey_hits = objs[prey].info.current_hp;
         if (!global_fullmap->cyber)
            select_current_target(prey, TRUE);
      }
   }
   get_phys_state(objs[PLAYER_OBJ].info.ph, &me, PLAYER_OBJ);
   EDMS_get_state(objs[prey].info.ph, &it);
   turn_to(fix_atan2(it.Y - me.Y, it.X - me.X), 0x500);
   if (aimed == 0)
      aimed = max(passed, 1);
   automatic = !global_fullmap->cyber && w->type == GUN_SUBCLASS_AUTO;
   if (!global_fullmap->cyber && w->type != GUN_SUBCLASS_BEAM && w->type != GUN_SUBCLASS_BEAMPROJ && w->type != GUN_SUBCLASS_HANDTOHAND
       && w->ammo == 0 && passed - reloaded > 14) {
      reloaded = passed;
      reload_weapon_hotkey(0, 0, NULL);
   }
   /* Half a second to aim, and then the button goes down and up, at least once in two frames. */
   shoot = passed - aimed > 14 && (automatic || (passed - pressed >= 8 && !button));
   if (shoot && !button)
      pressed = passed;
   button = shoot || (button && passed - pressed < 4);
   if (on_screen(it.X - me.X, it.Y - me.Y, it.Z - me.Z, &x, &y))
      mouse_put(x, y, button ? 2 : 0);
   else
      mouse_put(160, 80, 0);
}

static void walk_frame(void)
{
   State s;
   fix dx, dy;
   int off;

   EDMS_get_state(objs[PLAYER_OBJ].info.ph, &s);
   dx = fix_make(to_x, 0x8000) - s.X;
   dy = fix_make(to_y, 0x8000) - s.Y;
   if (abs(dx) < fix_make(0, 0x6000) && abs(dy) < fix_make(0, 0x6000)) {
      finish(doing == FLY ? "fly" : "walk", NULL);
      return;
   }
   if (passed >= most) {
      finish(doing == FLY ? "fly" : "walk", "didn't arrive");
      return;
   }
   off = turn_to(fix_atan2(dy, dx), 0x300);
   hold(&held_shift, doing == DASH && off <= 0x1800 ? "shift" : NULL);
   hold(&held_go, off > 0x1800 ? NULL : doing == FLY ? "s" : "upkey");
}

bool tour_busy(void)
{
   return doing != NOTHING;
}

/* What the player sees may turn, but not jump: at most 280 degrees a second, and 22 more. */
static void check_view(void)
{
   static fixang last;
   static long last_time;
   fixang now = facing();
   long time = script_ticks();
   int far = abs((short)(now - last));

   if (scene[0] != 0 && !script_curtain && scene_frames > 1 && far > 0x1000 + (time - last_time) * 182)
      script_fail("the view jumped", scene);
   last = now;
   last_time = time;
}

void tour_frame(void)
{
   static bool was_dead;

   if (tour_safe && player_struct.dead && !was_dead)
      script_fail("tour", "the player died");
   was_dead = player_struct.dead;
   if (tour_safe && !player_struct.dead)
      player_struct.energy = max(player_struct.energy, 200);
   hear_machines();
   scene_frames++;
   check_view();
   if (doing == NOTHING)
      return;
   passed = (script_ticks() - started) / 10;
   switch (doing) {
      case WALK: case DASH: case FLY: walk_frame(); break;
      case FIGHT: fight_frame(); break;
      case SWEEP: sweep_frame(); break;
      case LOOK:
         if (turn_to(to_angle, 0x200) <= 0x200)
            finish("look", NULL);
         else if (passed >= most)
            finish("look", "didn't turn");
         break;
      default: break;
   }
}

static void survey(void)
{
   char name[80];

   printf("survey level %d cyber %d\n", player_struct.level, global_fullmap->cyber);
   for (int y = 0; y < MAP_YSIZE; y++)
      for (int x = 0; x < MAP_XSIZE; x++) {
         MapElem *t = MAP_GET_XY(x, y);

         if (me_tiletype(t) != TILE_SOLID)
            printf("tile %d %d %d %d %d %d %d\n", x, y, me_tiletype(t), me_height_flr(t), MAP_HEIGHTS - 1 - me_height_ceil(t),
                   me_param(t), me_bits_mirror(t));
      }
   for (ObjID id = objs[0].headused; id != OBJ_NULL; id = objs[id].next) {
      name[0] = 0;
      get_object_long_name(ID2TRIP(id), name, sizeof(name));
      if (objs[id].obclass == CLASS_HARDWARE)
         sprintf(name + strlen(name), " V%d", objHardwares[objs[id].specID].version);
      printf("obj %d %x %d %d %d %d %d %s\n", id, ID2TRIP(id), objs[id].loc.x, objs[id].loc.y, objs[id].loc.z,
             objs[id].loc.h, objs[id].info.current_hp, name);
   }
}

static void start(int what, int n)
{
   doing = what;
   passed = 0;
   started = last_turn = script_ticks();
   most = n;
}

bool tour_command(const char *name, char *arg)
{
   int a, b, c, d, n;
   char next[32];
   static int within;

   /* Whatever shows a frame before it returns goes on with the script: then the game itself stands still. */
   if (within != 0)
      script_fail("within another command:", name);
   within++;

   if (strcmp(name, "new") == 0)
      new_game();
   else if (strcmp(name, "go") == 0 && sscanf(arg, "%d %d %d %d", &a, &b, &c, &d) == 4)
      go(a, b, c, d);
   else if (strcmp(name, "fresh") == 0)
      fresh();
   else if (strcmp(name, "give") == 0 && sscanf(arg, "%x %d", &a, &b) == 2)
      give(a, b);
   else if (strcmp(name, "arm") == 0)
      arm(arg);
   else if (strcmp(name, "safe") == 0)
      tour_safe = atoi(arg);
   else if ((strcmp(name, "walk") == 0 || strcmp(name, "dash") == 0 || strcmp(name, "fly") == 0) && (n = sscanf(arg, "%d %d %d", &a, &b, &c)) >= 2) {
      to_x = a;
      to_y = b;
      start(name[0] == 'w' ? WALK : name[0] == 'd' ? DASH : FLY, n == 3 ? c : name[0] == 'f' ? 900 : 300);     /* a ship drifts, more so at a slow frame rate */
   } else if (strcmp(name, "look") == 0) {
      to_angle = from_heading(atoi(arg));
      start(LOOK, 200);
   } else if (strcmp(name, "sweep") == 0 && sscanf(arg, "%d %d", &a, &b) == 2) {
      from_angle = facing();
      to_angle = from_heading(a);
      start(SWEEP, b);
   } else if (strcmp(name, "fight") == 0) {
      prey = OBJ_NULL;
      prey_triple = prey_hits = first_hits = aimed = pressed = reloaded = 0;
      button = FALSE;
      rounds_before = player_struct.rounds_fired;
      hits_before = player_struct.num_hits;
      start(FIGHT, atoi(arg));
   } else if (strcmp(name, "scene") == 0 && sscanf(arg, "%31s %n", next, &n) == 1)
      begin_scene(next, arg + n);
   else if (strcmp(name, "roll") == 0)
      roll();
   else if (strcmp(name, "summary") == 0)
      summary();
   else if (strcmp(name, "survey") == 0)
      survey();
   else {
      within--;
      return FALSE;
   }
   within--;
   return TRUE;
}
