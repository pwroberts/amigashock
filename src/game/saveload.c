/*

Copyright (C) 2015-2018 Night Dive Studios, LLC.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
 
This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
 
You should have received a copy of the GNU General Public License
along with this program.  If not, see <http://www.gnu.org/licenses/>.
 
*/
/*
 * $Source: r:/prj/cit/src/RCS/saveload.c $
 * $Revision: 1.145 $
 * $Author: xemu $
 * $Date: 1994/11/21 21:07:36 $
 */

#include <string.h>

#include "mactune.h"
#include "pcdata.h"

#include "saveload.h"
#include "criterr.h"
#include "cyber.h"
#include "cybmem.h"
#include "dynmem.h"
#include "effect.h"
#include "frflags.h"
#include "frprotox.h"
#include "gamerend.h"
#include "gamewrap.h"
#include "hkeyfunc.h"
#include "input.h"
#include "lvldata.h"
#include "objapp.h"
#include "objects.h"
#include "objload.h"
#include "objprop.h"
#include "objsim.h"
#include "damage.h"
#include "objwpn.h"
#include "objwarez.h"
#include "objstuff.h"
#include "objgame.h"
#include "objcrit.h"
#include "objver.h"
#include "otrip.h"
#include "mainloop.h"
#include "map.h"
#include "mfdext.h"
#include "musicai.h"
#include "pathfind.h"
#include "physics.h"
#include "player.h"
#include "render.h"
#include "rendtool.h"
#include "schedule.h"
#include "sfxlist.h"
#include "shodan.h"
#include "statics.h"
#include "textmaps.h"
#include "tilemap.h"
#include "tools.h"
#include "trigger.h"
#include "verify.h"

/*
#include <schedule.h>
#include <dpaths.h>
#include <mapflags.h>
#include <frtables.h>
#include <frsubclp.h>
#include <flicker.h>
#include <ai.h>
#include <wsample.h>
#include <memstat.h>
#include <_gamesys.h>
// #include <amap.h>  // hey, this is included in lvldata.h
#include <ckpoint.h>
#include <mlimbs.h>

#include <mprintf.h>
*/


// INTERNAL PROTOTYPES
// -----------------
void load_level_data();
void store_objects(char** buf, ObjID *obj_array, char obj_count);
void restore_objects(char* buf, ObjID *obj_array, char obj_count);


//-------------------------------------------------------
#define FIRST_CSPACE_LEVEL    14

#define SAVE_AUTOMAP_STRINGS

char saveload_string[30];
bool display_saveload_checkpoints = FALSE;
bool saveload_static = FALSE;
uint dynmem_mask = DYNMEM_ALL;

extern bool trigger_check;


//-------------------------------------------------------
void store_objects(char** buf, ObjID *obj_array, char obj_count)
{
   char*	s = (char *)NewPtr(obj_count * sizeof(Obj) * 3);
   int 		i;
   if (s == NULL)
      critical_error(CRITERR_MEM|3);
   *buf = s;
   for (i = 0; i < obj_count; i++)
   {
   check_null:
      if (obj_array[i] != OBJ_NULL)
      {
         ObjID id = obj_array[i];
         ObjSpecHeader* sh = &objSpecHeaders[objs[id].obclass];
         // dumb hack to avoid page fault for now, are not we cool
         if (!objs[id].active)
         {
            obj_array[i] = OBJ_NULL;
            goto check_null;
         }
            *(Obj*)s = objs[id];
         s+= sizeof(Obj);
         LG_memcpy(s,sh->data+sh->struct_size*objs[id].specID,sh->struct_size);
         s+= sh->struct_size;
         ObjDel(id);
      }
      else
      {

         ((Obj*)s)->active = FALSE;
         s+= sizeof(Obj);
      }
   }
}


//-------------------------------------------------------
void restore_objects(char* buf, ObjID *obj_array, char obj_count)
{
   char* s = buf;
   int i;
   for (i = 0; i < obj_count; i++)
   {
      Obj* next = (Obj*)s;
      if (!next->active)
      {
         s+=sizeof(Obj);
         obj_array[i] = OBJ_NULL;
      }
      else
      {
         ObjID id = obj_create_base(MAKETRIP(next->obclass,next->subclass,next->info.type));
         ObjSpecHeader* sh = &objSpecHeaders[next->obclass];
         char* spec;
         s+=sizeof(Obj);
         if (id != OBJ_NULL)
         {
            objs[id].info = next->info;
            spec = (sh->data+sh->struct_size*objs[id].specID);
            LG_memcpy(spec+sizeof(ObjSpec),s+sizeof(ObjSpec),sh->struct_size-sizeof(ObjSpec));
            obj_array[i] = id;
         }
         s+=sh->struct_size;
      }
   }
   DisposePtr((Ptr)buf);
}


//-------------------------------------------------------
#define SECRET_VOODOO_ENDGAME_CSPACE   10

bool go_to_different_level(int targlevel)
{
   State player_state;
   char* buf;
   extern void update_level_gametime(void);
   extern errtype do_level_entry_triggers();
   bool in_cyber = global_fullmap->cyber;
   bool retval = FALSE;
   errtype rv;

   dynmem_mask = DYNMEM_ALL;
   if ((targlevel >= FIRST_CSPACE_LEVEL) || (targlevel == SECRET_VOODOO_ENDGAME_CSPACE))
   {
      if (!in_cyber)
      {
         // indicate static
         saveload_static = TRUE;

         // force to fullscreen

         enter_cyberspace_stuff(targlevel);
         retval = TRUE;
      }
   }
   else if (in_cyber)
   {
      saveload_static = TRUE;
   }
   if (saveload_static)
   {
      extern void physics_zero_all_controls();
      extern void start_asynch_digi_fx();
      bool old_music;
      physics_zero_all_controls();
      fr_global_mod_flag(FR_SOLIDFR_STATIC, FR_SOLIDFR_MASK);
      render_run();
      play_digi_fx(SFX_ENTER_CSPACE,-1);
      old_music = music_on;
      if (music_on)
         stop_music();
      music_on = old_music;
//KLC      start_asynch_digi_fx();
      dynmem_mask = DYNMEM_PARTIAL;
   }
//   else if (music_on)									// Don't play music while
//      MacTuneShutdown();								// elevator switches levels

	// KLC - if changing levels via the elevator, we need to make sure the elevator music
	//			  continues playing.  We'll do this by queueing up 3 additional chunks of music.
	else if (music_on)
	{
		extern uchar music_layer(int piece, int half);
		extern int score_playing;

		for (int t = 0; t < 3; t++)
		{
			MacTuneQueue(mlimbs_boredom, score_playing == NO_MUSIC_ZONE ? music_layer(mlimbs_boredom, 0) : MUSIC_NONE);	// port: theme 0 has nothing but layers
			mlimbs_boredom++;
			if (mlimbs_boredom >= 8)
				mlimbs_boredom = 0;
		}
	}

   // make a note of when we left;
   level_gamedata.exit_time = player_struct.game_time;

   // Zap the player to there...
   store_objects(&buf, player_struct.inventory, NUM_GENERAL_SLOTS);
   if (!in_cyber)
   {
      EDMS_get_state(objs[PLAYER_OBJ].info.ph, &player_state);
      LG_memcpy(player_struct.edms_state, &player_state, sizeof (fix) * 12);
   } 
   else
   {
      extern errtype early_exit_cyberspace_stuff();
      early_exit_cyberspace_stuff();
   }
      
   rv = write_level_to_disk(ResIdFromLevel(player_struct.level), TRUE);
   if (rv)
      critical_error(CRITERR_FILE|4);
   
   rv = load_level_from_file(targlevel);
   // Hmm, should we criterr out on this case?
   restore_objects(buf,player_struct.inventory, NUM_GENERAL_SLOTS);
   obj_load_art(FALSE);
   
   // reset renderer data
   game_fr_reparam(-1,-1,-1);

   // move the level to the present
   if (!in_cyber && !global_fullmap->cyber)
      update_level_gametime();

   // exit cyberspace
   if (in_cyber)
   {
      exit_cyberspace_stuff();
   }

   // Now do any level-entry triggers
   do_level_entry_triggers();

   // Set the current target to null.
   player_struct.curr_target = OBJ_NULL;

   // Undo static if we did it before
   if (saveload_static)
   {
      extern void clear_digi_fx();
      extern void stop_asynch_digi_fx();
      saveload_static = FALSE;
      fr_global_mod_flag(0,FR_SOLIDFR_MASK);
      if (music_on)
      	start_music();
//KLC      stop_asynch_digi_fx();
      clear_digi_fx();
   }
/*  if no music while elevator moves
   else if (music_on)
   {
		if (MacTuneInit() == 0)
		{
			mlimbs_on = TRUE;
			mlimbs_AI_init();
			mlimbs_boredom = TickCount() % 8;
			load_score_guts(7);
			MacTuneStartCurrentTheme();
		}
   }
*/
/*KLC
   else if (music_on)
      mlimbs_return_to_synch();
*/
   dynmem_mask = DYNMEM_ALL;
   mfd_force_update();
   return(retval);
}


#define ANOTHER_DEFINE_FOR_NUM_LEVELS  16


errtype save_current_map(const char *file, Id id_num, bool, bool)
{
   int fd;
   ObjLoc plr_loc;
   bool make_player = FALSE;
   bool ok;
   State player_edms;
   int verify_cookie = VERIFY_COOKIE_VALID;

   // make pathfinding state stable by fulfilling PF requests
   check_requests(FALSE);

   // do not ecology while player is being destroyed and created.
   trigger_check=FALSE;

   // save off physics stuff
   EDMS_get_state(objs[PLAYER_OBJ].info.ph, &player_edms);

   if (PLAYER_OBJ != OBJ_NULL)
   {
      plr_loc = objs[PLAYER_OBJ].loc;
      obj_destroy(PLAYER_OBJ);
      make_player = TRUE;
   }

   // Open the file we're going to save into.
   fd = ResEditFile(file,FALSE);
   ok = fd >= 0;
   if (ok)
   {
      // The version numbers are in the file already: it's a copy of the archive.
      obj_zero_unused();
      ok = pc_save_level(id_num, fd);
      ok &= pc_save_resource(SAVELOAD_VERIFICATION_ID, &verify_cookie, sizeof(verify_cookie), "i", fd);
      ResCloseFile(fd);
   }

   if (make_player)
      obj_create_player(&plr_loc);
   trigger_check=TRUE;

   EDMS_holistic_teleport(objs[PLAYER_OBJ].info.ph, &player_edms);
   return ok ? OK : ERR_FWRITE;
}


void load_level_data()
{
   extern errtype load_small_texturemaps();
	
//•••KLC-removed from here	obj_load_art(FALSE);
	AdvanceProgress();
	load_small_texturemaps();
	AdvanceProgress();
}

//errtype load_current_map(char* fn, Id id_num, Datapath* dpath)
#include "preload.h"
#include "keepview.h"

errtype load_current_map(Id id_num, const char *file)
{
	void rendedit_process_tilemap(FullMap* fmap, LGRect* r, bool newMap);
	extern errtype set_door_data(ObjID id);
	extern int physics_handle_max;
	extern ObjID physics_handle_id[MAX_OBJ];
	void cit_sleeper_callback(physics_handle caller);
	extern void edms_delete_go();
	extern void reload_motion_cursors(bool cyber);
	extern char old_bits;
	extern int compare_events(void* e1, void* e2);
   
	int 			i, fd;
	LGRect 		bounds;
	errtype 		retval = OK;
	bool 			make_player = FALSE;
	ObjLoc 		plr_loc;
	ObjID 		oid;
//	State 			player_edms;
	curAMap 	saveAMaps[NUM_O_AMAP];
	uchar 		savedMaps;
	bool 			do_anims = FALSE;
   
//   _MARK_("load_current_map:Start");

//KLC - Mac cursor showing at this time	begin_wait();
	preload_later();
	keep_view_forget();
	free_dynamic_memory(dynmem_mask);
	trigger_check = FALSE;
	if (PLAYER_OBJ != OBJ_NULL)
	{
		plr_loc = objs[PLAYER_OBJ].loc;
		obj_destroy(PLAYER_OBJ);
		make_player = TRUE;
	}
	AdvanceProgress();

	if (input_cursor_mode == INPUT_OBJECT_CURSOR)
	{
		pop_cursor_object();
	}

	// Open the saved-game (or archive) file.
	fd = ResOpenFile(file);
	if (fd < 0)
	{
		//Warning(("Could not load map file %s (%s) , rv = %d!\n",dpath_fn,fn,retval));
		if (make_player)
			obj_create_player(&plr_loc);
		trigger_check=TRUE;
		load_dynamic_memory(dynmem_mask);
//KLC		end_wait();

		return ERR_FOPEN;
	}
	AdvanceProgress();

	if (ResInUse(SAVELOAD_VERIFICATION_ID))
	{
		int verify_cookie;
		pc_resource(SAVELOAD_VERIFICATION_ID, &verify_cookie, sizeof(int), "i");
		if ((verify_cookie != VERIFY_COOKIE_VALID) && (verify_cookie != OLD_VERIFY_COOKIE_VALID))
			critical_error(CRITERR_FILE|5);
	}
	AdvanceProgress();

	// Clear out old physics data and object data
	ObjsInit();
	physics_init();
	destroyed_obj_count = 0;		// what was dying was on the old level
	{ extern short curr_edms_del; curr_edms_del = 0; }				// so were these physics handles

	savedMaps = 0;
	for(i=0; i < NUM_O_AMAP; i++)
	{
		if(oAMap(i)->init)
		{
			savedMaps |= (1<<i);
			amap_settings_copy(oAMap(i), &saveAMaps[i]);
			amap_invalidate(i);
		}
	}

	// Everything that is stored for the level, from the PC's format.
	if (!pc_load_level(id_num))
		critical_error(CRITERR_FILE|1);
	AdvanceProgress();

	bounds.ul.x = bounds.ul.y = 0;
	bounds.lr.x = global_fullmap->x_size;
	bounds.lr.y = global_fullmap->y_size;

   rendedit_process_tilemap(global_fullmap, &bounds, TRUE);

   for (i=0;i<MAX_OBJ;i++)
      physics_handle_id[i]=OBJ_NULL;
   physics_handle_max=-1;

   if (anim_counter == 0)
      do_anims = TRUE;

	FORALLOBJS(oid)
	{
		switch (objs[oid].obclass)
		{
			case CLASS_DOOR:
				set_door_data(oid);
				break;
		}
		
		if (do_anims && ANIM_3D(ObjProps[OPNUM(oid)].bitmap_3d))
		{
			extern errtype obj_screen_animate(ObjID id);
			switch(TRIP2CL(ID2TRIP(oid)))
			{
				case CLASS_BIGSTUFF:
				case CLASS_SMALLSTUFF:
					obj_screen_animate(oid);
					break;
				default:
					add_obj_to_animlist(oid, REPEAT_3D(ObjProps[OPNUM(oid)].bitmap_3d),FALSE,FALSE,0,0,NULL,0);
					break;
			}
		}

		objs[oid].info.ph = -1;
		if (objs[oid].loc.x != 0xFFFF)
			obj_move_to(oid, &objs[oid].loc,TRUE);
		
		// sleep the object (this may become "settle" the object)
		if (objs[oid].info.ph != -1)
		{
			cit_sleeper_callback(objs[oid].info.ph);
			edms_delete_go();
		}
	}
	AdvanceProgress();

   // DO NOT call this from here.  We haven't necessarily yet set
   // player_struct.level, which means the wrong shodometer quest
   // variable gets set!!!
   //
   // compute_shodometer_value(FALSE);

   if (make_player)
   {
      extern int score_playing;
      obj_create_player(&plr_loc);
//•••      if (music_on && (score_playing != ELEVATOR_ZONE))
//•••        load_score_for_location(PLAYER_BIN_X,PLAYER_BIN_Y);
   }

	ResCloseFile(fd);

	reset_pathfinding();
	old_bits = -1;

	trigger_check = TRUE;

	load_dynamic_memory(dynmem_mask);
	load_level_data();
	
	for(i=0;i<NUM_O_AMAP;i++)
	{
		if(!oAMap(i)->init && (savedMaps & (1<< i)))
		{
			automap_init(player_struct.hardwarez[CPTRIP(NAV_HARD_TRIPLE)],i);
			amap_settings_copy(&saveAMaps[i],oAMap(i));
		}
	}
   reload_motion_cursors(global_fullmap->cyber);
   
//KLC   physics_warmup();

//KLC   end_wait();
/*•••   {
      extern void spoof_mouse_event();
      spoof_mouse_event();
   }
   _MARK_("load_current_map:End");
*/
	return retval;
}

