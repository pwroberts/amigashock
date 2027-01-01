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
 * $Source: r:/prj/cit/src/RCS/hkeyfunc.c $
 * $Revision: 1.173 $
 * $Author: dc $
 * $Date: 1994/11/18 00:24:50 $
 */

#define __HKEYFUNC_SRC

#include <string.h>
#include <stdlib.h>

#include "cybmem.h"
#include "version.h"
#include "prefs.h"

#include "frtypes.h"
#include "frutils.h"
#include "fullscrn.h"
#include "hkeyfunc.h"
#include "loops.h"     // this is needed for demoview update
#include "mfdint.h"
#include "mfdext.h"
#include "mactune.h"
#include "musicai.h"
#include "tour.h"
#include "screen.h"
#include "status.h"
#include "tools.h"
#include "wares.h"

//--------------
//  PROTOTYPES
//--------------
int select_object_by_class(int obclass, int num, ubyte* quantlist);



bool change_mode_func(short , ulong , void* data)
{
   int newm = (int)data;
   
   if ((newm == AUTOMAP_LOOP) && ((!player_struct.hardwarez[HARDWARE_AUTOMAP]) || (global_fullmap->cyber)))
      return TRUE;
   _new_mode = newm;
   chg_set_flg(GL_CHG_LOOP);
   return TRUE;
}


void start_music(void)
{
	extern errtype mlimbs_AI_init(void);

//•••   if (music_card)
//•••   {
	if (!tour_music_later && MacTuneInit() == 0)
	{
	    	music_on = TRUE;
		mlimbs_on = TRUE;
		mlimbs_AI_init();
		load_score_for_location(PLAYER_BIN_X, PLAYER_BIN_Y);
		MacTuneStartCurrentTheme();
	}
	else
		music_on = FALSE;      // the choice stays: the files may be there next time
//•••   }
}

void stop_music(void)
{
	extern bool mlimbs_on;
	
	MacTuneShutdown();
	music_on = FALSE;
	mlimbs_on = FALSE;
	mlimbs_peril = DEFAULT_PERIL_MIN;
	mlimbs_monster = NO_MONSTER;
}

bool toggle_music_func(short, ulong, void*)
{
	if (music_on)
	{
		message_info("Music off.");
		stop_music();
		gShockPrefs.soBackMusic = FALSE;
	}
	else
	{
		start_music();
		gShockPrefs.soBackMusic = TRUE;
		if (mlimbs_status == 1)
			message_info("Music on.");
		else
			message_info("No music files: see README.txt.");
	}
	
	SavePrefs();
	
	return (FALSE);
}


bool arm_grenade_hotkey(short , ulong , void* )
{
   extern bool show_all_actives;
   extern void super_drop_func(int dispnum, int row);
   extern void mfd_force_update(void);
   extern errtype inventory_draw(void);
   extern short inv_last_page;
   extern bool activate_grenade_on_cursor(void);
   int i, row, act;

   if(!show_all_actives) {
      show_all_actives=TRUE;
      inv_last_page=-1;
      chg_set_flg(INVENTORY_UPDATE);
      mfd_force_update();
      return TRUE;
   }
   if(activate_grenade_on_cursor())
      return TRUE;
   act=player_struct.actives[ACTIVE_GRENADE];
   for(i=row=0;i<act;i++) 
      if(player_struct.grenades[i]) row++;
   super_drop_func(ACTIVE_GRENADE,row);
   return TRUE;
}

int select_object_by_class(int obclass, int num, ubyte* quantlist)
{
   extern bool show_all_actives;
   extern short inv_last_page;
   int act=player_struct.actives[obclass];
   int newobj=act;

   inv_last_page=-1;
   chg_set_flg(INVENTORY_UPDATE);
   if(!show_all_actives) {
      show_all_actives=TRUE;
      return -1;
   }
   do {
      newobj=(newobj+1)%num;
   } while(quantlist[newobj]==0 && newobj!=act);

   player_struct.actives[obclass]=newobj;
   return newobj;
}

bool select_grenade_hotkey(short , ulong , void* )
{
   int newobj;

   newobj=select_object_by_class(ACTIVE_GRENADE,NUM_GRENADES,player_struct.grenades);
   set_inventory_mfd(MFD_INV_GRENADE,newobj,TRUE);
   return TRUE;
}

bool select_drug_hotkey(short , ulong , void* )
{
   int newobj;

   newobj=select_object_by_class(ACTIVE_DRUG,NUM_DRUGS,player_struct.drugs);
   set_inventory_mfd(MFD_INV_DRUG,newobj,TRUE);
   return TRUE;
}

bool use_drug_hotkey(short , ulong , void* )
{
   extern bool show_all_actives;
   extern void super_use_func(int dispnum, int row);
   extern void mfd_force_update(void);
   extern errtype inventory_draw(void);
   extern short inv_last_page;
   int i, row, act;

   if(!show_all_actives) {
      show_all_actives=TRUE;
      inv_last_page=-1; // to force redraw
      chg_set_flg(INVENTORY_UPDATE);
      return TRUE;
   }
   act=player_struct.actives[ACTIVE_DRUG];
   for(i=row=0;i<act;i++) 
      if(player_struct.drugs[i]) row++;
   super_use_func(ACTIVE_DRUG,row);
   return TRUE;
}

bool clear_fullscreen_func(short , ulong , void* )
{
   extern char last_message[128];
   extern MFD mfd[2];
   
   full_lower_region(&mfd[MFD_RIGHT].reg2);
   full_lower_region(&mfd[MFD_LEFT].reg2);
   full_lower_region(inventory_region_full); 
   full_visible = 0;
   strcpy(last_message, "");
   chg_unset_sta(FULLSCREEN_UPDATE);
   return(FALSE);
}


char conv_hex(char val);
bool location_spew_func(short , ulong , void* );


char conv_hex(char val)
{
   char retval = '?';
   if ((val >= 0) && (val <= 9))
      retval = '0' + val;
   else if ((val >= 10) && (val <= 15))
      retval = 'a' + (val - 10);
   return(retval);
}
/*KLC   moved to TOOLS.C
int str_to_hex(char val)
{
   int retval = 0;
   if ((val >= '0') && (val <= '9'))
      retval = val - '0';
   else if ((val >= 'A') && (val <= 'F'))
      retval = 10 + val - 'A';
   else if ((val >= 'a') && (val <= 'f'))
      retval = 10 + val - 'a';
   return(retval);
}

bool location_spew_func(short , ulong , void* )
{
   char goofy_string[32];

//#ifdef SVGA_SUPPORT
//   sprintf(goofy_string,"00:00.00:%s",get_temp_string(REF_STR_ScreenModeText + convert_use_mode));
//#else
   strcpy(goofy_string,"00:00.00 ");
//#endif
   goofy_string[0] = conv_hex( player_struct.level / 16 );
   goofy_string[1] = conv_hex( player_struct.level % 16 );
   if (!time_passes)
      goofy_string[2] = '!';
   goofy_string[3] = conv_hex( PLAYER_BIN_X / 16 );
   goofy_string[4] = conv_hex( PLAYER_BIN_X % 16 );
   if (!physics_running)
      goofy_string[5] = '*';
   goofy_string[6] = conv_hex( PLAYER_BIN_Y / 16 );
   goofy_string[7] = conv_hex( PLAYER_BIN_Y % 16 );

   message_info(goofy_string);
   return(FALSE);
}
*/


int pause_id;
bool pause_callback(uiEvent *, LGRegion *, void *)
{
   return(TRUE);
}

bool pause_game_func(short, ulong, void*)
{
	extern bool game_paused, redraw_paused;
	extern LGRegion *inventory_region;

	game_paused = !game_paused;
	if (game_paused)
	{
		uiPushGlobalCursor(&globcursor);
		uiInstallRegionHandler(inventory_region, UI_EVENT_MOUSE_MOVE, pause_callback, NULL, &pause_id);
		uiGrabFocus(inventory_region, UI_EVENT_MOUSE_MOVE);
		stop_digi_fx();
		redraw_paused=TRUE;
	}
	else
	{
		uiRemoveRegionHandler(inventory_region, pause_id);
		uiReleaseFocus(inventory_region, UI_EVENT_MOUSE_MOVE);
		uiPopGlobalCursor();
	}
	return(FALSE);
}

bool unpause_game_func(short, ulong, void*)
{
	extern bool game_paused;

	if (game_paused)
		pause_game_func(0,0,0);
	return(FALSE);
}

bool really_quit_key_func(short keycode, ulong context, void* data)
{
   _new_mode = -1;
   chg_set_flg(GL_CHG_LOOP);
   return TRUE;
}

bool toggle_view_func(short keycode, ulong context, void* data)
{
   extern bool full_game_3d;
   return(change_mode_func(keycode,context, (full_game_3d) ? (void *)GAME_LOOP : (void *)FULLSCREEN_LOOP));
}

bool version_spew_func(short keycode, ulong context, void* data)
{
   char tmpstr[]="giSoink";          /* for tracking versions */
   char temp[40];
   strcpy(temp,".... ");
   if (start_mem >= BIG_CACHE_THRESHOLD)
      temp[0] = 'C';
   if (start_mem > EXTRA_TMAP_THRESHOLD)
      temp[1] = 'T';
   if (start_mem > BLEND_THRESHOLD)
      temp[2] = 'B';
   if (start_mem > BIG_HACKCAM_THRESHOLD)
      temp[3] = 'M';
   strcat(temp,SYSTEM_SHOCK_VERSION);
   message_info(temp);
   return(FALSE);
}
