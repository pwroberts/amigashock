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
 * $Source: r:/prj/cit/src/RCS/init.c $
 * $Revision: 1.185 $
 * $Author: xemu $
 * $Date: 1994/11/28 06:38:07 $
 */

#define __INIT_SRC

#include <string.h>
#include <stdio.h>


#include "setup.h"
#include "criterr.h"
#include "cybmem.h"
#include "cybrnd.h"
#include "drugs.h"
#include "frprotox.h"
#include "makemus.h"
#include "gamepal.h"
#include "gamestrn.h"
#include "gamescr.h"
#include "gamewrap.h"
#include "init.h"
#include "input.h"
#include "map.h"
#include "mfdext.h"
#include "musicai.h"
#include "objects.h"
#include "objsim.h"
#include "olhext.h"
#include "palfx.h"
#include "physics.h"
#include "player.h"
#include "render.h"
#include "rendtool.h"
#include "saveload.h"
#include "sideicon.h"
#include "cutscene.h"
#include "splash.h"     // for splash screen...
#include "statics.h"
#include "textmaps.h"
#include "tools.h"
#include "gamerend.h"
#include "mainloop.h"
#include "game_screen.h"
#include "shodan.h"
#include "fullscrn.h"
#include "wares.h"
#include "frcamera.h"
#include "faketime.h"
#include "dynmem.h"
#include "splash.h"
#include "colors.h"
#include "pcdata.h"
#include "prefs.h"
#include "shock.h"
#include "memdev.h"
#include "vox.h"
#include "splshpal.h"

#define RSD_CACHE_SIZE      (128 * 1024L)		// for sprites that have been unpacked
#define RSD_CACHE_THRESHOLD (5 * 1024 * 1024L)

#define SPLASH_RES_FILE "splash.res"
#define SPLASH_PAL_FILE "splshpal.res"
#define SPLASH_TIME     (CIT_CYCLE * 3)
#define MIN_SPLASH_TIME CIT_CYCLE

errtype init_gamesys();
errtype free_gamesys(void);
errtype init_load_resources();
errtype init_3d_objects();
errtype obj_3d_shutdown();
errtype init_pal_fx();
errtype load_da_palette();
errtype object_data_load(void);
void PreloadGameResources(void);
void shock_alloc_ipal(void);
void shock_free_ipal(void);

extern void init_popups();
extern void init_animlist();
extern void view360_init(void);
extern void status_vitals_start(void);
extern void rendedit_process_tilemap(FullMap* fmap, LGRect* r, bool newMap);
extern errtype amap_init(void);
extern errtype load_da_palette();
extern void finish_pal_effect(byte id);
extern byte palfx_start_fade_up(uchar *new_pal);
extern int mlimbs_peril;
extern char which_lang;

bool init_done = FALSE;
bool clear_player_data = TRUE;
bool objdata_loaded = FALSE;
grs_screen  *cit_screen;

int mfdart_res_file;
const char *const mfdart_files[] = { "mfdart.res", "mfdfrn.res", "mfdger.res" };

// The Enhanced Edition has the French and German text, but not these two: then it's the English art.
int open_mfdart(int lang)
{
	int file = ResOpenFile(mfdart_files[lang]);

	return (file < 0 && lang != 0) ? ResOpenFile(mfdart_files[0]) : file;
}

#define PALETTE_SIZE 768
uchar ppall[PALETTE_SIZE];

static int splash_file;

//  Wait this long, or for a key or a button.  Returns whether there was one.
static bool pause_for_input(long until)
{
	bool got_input = FALSE;
	mouse_event me;

	while (!got_input && *tmd_ticks < until)
	{
		if (kb_next().code != KBC_NONE)
			got_input = TRUE;
		if (mouse_next(&me) == OK && (me.type & (MOUSE_LDOWN|MOUSE_RDOWN)))
			got_input = TRUE;
	}
	return(got_input);
}

//  Draw a splash screen in its own palette.
static void DrawSplashScreen(Ref ref)
{
	uchar pal[PALETTE_SIZE];
	FrameDesc *f;
	int file;

	if (splash_file < 0)
		return;
	memset(pal, 0, sizeof(pal));
	gr_set_pal(0, 256, pal);
	gr_clear(0);
	draw_raw_res_bm_extract(ref, 0, 0);
	// The PC's pictures come with a palette each; the one in its own file is Origin's.
	f = (FrameDesc *)RefLock(ref);
	if (f != NULL && f->pallOff != 0)
	{
		memcpy(pal, (uchar *)ResGet(REFID(ref)) + f->pallOff + 4, sizeof(pal));
		RefUnlock(ref);
	}
	else
	{
		if (f != NULL)
			RefUnlock(ref);
		file = ResOpenFile(SPLASH_PAL_FILE);
		if (file < 0)
			return;
		ResExtract(RES_splashPalette, pal);
		ResCloseFile(file);
	}
	if (pal_fx_on)
		finish_pal_effect(palfx_start_fade_up(pal));
	else
		gr_set_pal(0, 256, pal);
	platform_show();
}

//  A key or a button shortens this, but only this: the next picture isn't skipped too.
static void fade_splash_down(void)
{
	if (!pal_fx_on)
		return;
	palfx_fade_down();
	kb_flush();
	mouse_flush();
}

//  Initialize everything!
void init_all(void)
{
	long		pause_time;
	int		i;
	bool		speed_splash = FALSE;

	start_mem = platform_memory();
	if (start_mem < MINIMUM_GAME_THRESHOLD)
		critical_error(CRITERR_MEM|1);

	// Use our own buffer for LZW, and for rsd unpacking too....this might be fill'd with danger
	LzwSetBuffer((void *)big_buffer, BIG_BUFFER_SIZE);
	gr_set_unpack_buf(big_buffer);
	if (start_mem >= RSD_CACHE_THRESHOLD)
		gr_set_rsd8_cache((uchar *)NewPtr(RSD_CACHE_SIZE), RSD_CACHE_SIZE);

	rnd_init();
	init_strings();

	gr_set_memory_screen(shock_screen, SCREEN_W);
	gr_init();
	gr_set_mode(GRM_320x200x8, TRUE);
	cit_screen = gr_alloc_screen(grd_cap->w, grd_cap->h);
	gr_set_screen(cit_screen);

	// set up low detail=clut lit always.
	gr_set_per_detail_level_param(3,4,16*FIX_UNIT,GR_LOW_PER_DETAIL);

	mouse_init(grd_cap->w,grd_cap->h);
	kb_init(NULL);

	map_init();
	physics_init();

	init_load_resources();
	makemus();							// while there is much memory
	init_3d_objects();
	init_popups();
	init_gamesys();

	// Start up the 3d...
	fr_startup();
	game_fr_startup();

	// Initialize the main game screen
	region_begin_sequence();
	snd_start_digital();
	music_init();
	if (digifx_init() != OK)
		sfx_on = FALSE;

	// Initialize the palette effects (for fades and color cycling)
	palfx_init();
	init_animlist();

	screen_init();
	fullscreen_init();
	amap_init();
	setup_init();
	cutscene_init();
	init_side_icon_popups();
	init_input();						// after uiInit (in screen_init)
	uiHideMouse(NULL);
	view360_init();

	// Put up splash screens
	uiFlush();
	splash_file = shock_fast_start ? -1 : ResOpenFile(SPLASH_RES_FILE);
	palfx_hurry = TRUE;
	DrawSplashScreen(REF_IMG_bmOriginSplash);
	if (splash_file >= 0)
	{
		pause_for_input(*tmd_ticks + SPLASH_TIME);
		fade_splash_down();
	}
	DrawSplashScreen(REF_IMG_bmLGSplash);
	pause_time = *tmd_ticks + SPLASH_TIME;

	status_vitals_start();
	for (i=0; i<NUM_LOADED_TEXTURES; i++)
		loved_textures[i] = i;
	gamerend_init();
	init_hack_cameras();
	region_end_sequence(FALSE);
	Init_Lighting();

	// set default difficulty levels for player
	for (i=0; i<4; i++)
		player_struct.difficulty[i] = 2;

	// Start out game with high peril, to sound cool...
	mlimbs_peril = 95;

	if (splash_file >= 0)
	{
		speed_splash = pause_for_input(pause_time);
		fade_splash_down();
	}
	uiFlush();
	DrawSplashScreen(REF_IMG_bmSystemShockTitle);
	pause_time = *tmd_ticks + (speed_splash ? MIN_SPLASH_TIME : SPLASH_TIME);

	PreloadGameResources();
	if (splash_file >= 0)
	{
		pause_for_input(pause_time);
		fade_splash_down();
		ResCloseFile(splash_file);
	}
	palfx_hurry = FALSE;
	init_pal_fx();
	uiFlush();
	init_done = TRUE;
}

void PreloadGameResources(void)
{
	// Images
	ResLockHi(RES_gamescrGfx);
	
	// Fonts
	ResLockHi(RES_tinyTechFont);
	ResLockHi(RES_doubleTinyTechFont);
	ResLockHi(RES_citadelFont);
	ResLockHi(RES_mediumLEDFont);
	
	// Strings
	ResLockHi(RES_objlongnames);
	ResLockHi(RES_traps);
	ResLockHi(RES_words);
	ResLockHi(RES_texnames);
	ResLockHi(RES_texuse);
	ResLockHi(RES_inventory);
	ResLockHi(RES_objshortnames);
	ResLockHi(RES_HUDstrings);
	ResLockHi(RES_lognames);
	ResLockHi(RES_messages);
	ResLockHi(RES_plotware);
	ResLockHi(RES_screenText);
	ResLockHi(RES_cyberspaceText);
	ResLockHi(RES_accessCards);
	ResLockHi(RES_miscellaneous);
	ResLockHi(RES_games);
}

void object_data_flush(void)
{
   if (!objdata_loaded)
      return;

   free_dynamic_memory(DYNMEM_ALL);
   objdata_loaded = FALSE;
   obj_shutdown();
}

errtype object_data_load(void)
{
	LGRect bounds;
	extern cams objmode_cam;

//	char buf[256];
//   MemStat  data;
//	extern Datapath savegame_dpath;

	if (objdata_loaded)
 		return (ERR_NOEFFECT);

//   if(MemStats(&data))
//  {
//      Warning(("Heap is bad before starting object_data_load\n"));
//      critical_error(CRITERR_MEM|7);
//   }
//   mprintf("Hey we have %d memory avail before object data load\n", data.free.sizeTot);


	// Initialize DOS (Doofy Object System)
	ObjsInit();
	AdvanceProgress();
	obj_init();

   // initialize player struct 
	if (clear_player_data) 
		init_player(&player_struct);
	clear_player_data = TRUE;
	AdvanceProgress();


   // Start up some subsystems
   init_newmfd();

/*•••
//   strcpy(buf,"DATA\\");
   strcpy(buf,"");
   // NOTE: is there any other loop we start in which doesnt overwrite the map
   // if not
*/
   bounds.ul.x = bounds.ul.y = 0;
   bounds.lr.x = global_fullmap->x_size;
   bounds.lr.y = global_fullmap->y_size;

   rendedit_process_tilemap(global_fullmap,&bounds,TRUE);
   AdvanceProgress();

   // Make the objmode camera....
   fr_camera_create(&objmode_cam, CAMTYPE_OBJ, (fix *)player_struct.rep, NULL);
   AdvanceProgress();

   objdata_loaded = TRUE;
   load_dynamic_memory(DYNMEM_ALL);

//KLC   end_wait();
   return(OK);
}


errtype load_da_palette()
{
	int pal_file = ResOpenFile("gamepal.res");

	if (pal_file < 0)
		critical_error(CRITERR_RES|4);
	ResExtract(RES_gamePalette, ppall);
	ResCloseFile(pal_file);
	gr_set_pal(0, 256, ppall);
	return(OK);
}

errtype init_pal_fx()
{
	int i;
	
	i=1;
	
	gr_clear(0);
	platform_show();		// or the title picture would be seen in the game's colors
	
	// Initialize the palette
	load_da_palette();
	
	// if we arent doing tlucs from a file
	gr_alloc_tluc8_spoly_table(16);
	
	// alloc ipal after the above - since we free ipal earlier
	// prevents fragmenting a bit
	shock_alloc_ipal();
	
	for (i=0; i<16; i++)
		gr_init_tluc8_spoly_table(i,fix_make(0,0xe000),fix_make(0,0x8000),
						gr_bind_rgb(255,64,64),gr_bind_rgb(127+(i<<3), 127+(i<<3), 127+(i<<3)));

#ifdef OLD_TLUCS
   gr_make_tluc8_table(255,fix_make(0,0x8000),fix_make(0,0x8000),gr_bind_rgb(255,0,0));
   gr_make_tluc8_table(254,fix_make(0,0x8000),fix_make(0,0x8000),gr_bind_rgb(0,255,0));
   gr_make_tluc8_table(253,fix_make(0,0x8000),fix_make(0,0x8000),gr_bind_rgb(0,0,255));
   gr_make_tluc8_table(252,fix_make(0,0x8000),fix_make(0,0x8000),gr_bind_rgb(80,80,80));
   gr_make_tluc8_table(251,fix_make(0,0x8000),fix_make(0,0x8000),gr_bind_rgb(255,255,255));
   gr_make_tluc8_table(250,fix_make(0,0x8000),fix_make(0,0x8000),gr_bind_rgb(0,0,0));
#else

#define CIT_FOG_OPAC   fix_make(0,0x3000)
#define CIT_FOG_PURE   fix_make(0,0x6000)

#define CIT_FORCE_OPAC fix_make(0,0x5000)
#define CIT_FORCE_PURE fix_make(0,0x8000)

   gr_make_tluc8_table(249,  CIT_FOG_OPAC,  CIT_FOG_PURE,gr_bind_rgb(255,  0,  0));
   gr_make_tluc8_table(250,  CIT_FOG_OPAC,  CIT_FOG_PURE,gr_bind_rgb(  0,255,  0));
   gr_make_tluc8_table(251,  CIT_FOG_OPAC,  CIT_FOG_PURE,gr_bind_rgb(  0,  0,255));
   gr_make_tluc8_table(248,  CIT_FOG_OPAC,  CIT_FOG_PURE,gr_bind_rgb(170,170,170));
   gr_make_tluc8_table(252,  CIT_FOG_OPAC,  CIT_FOG_PURE,gr_bind_rgb(240,240,240));
   gr_make_tluc8_table(247,  CIT_FOG_OPAC,  CIT_FOG_PURE,gr_bind_rgb(120,120,120));

   gr_make_tluc8_table(255,CIT_FORCE_OPAC,CIT_FORCE_PURE,gr_bind_rgb(255,  0,  0));
   gr_make_tluc8_table(254,CIT_FORCE_OPAC,CIT_FORCE_PURE,gr_bind_rgb(  0,255,  0));
   gr_make_tluc8_table(253,CIT_FORCE_OPAC,CIT_FORCE_PURE,gr_bind_rgb(  0,  0,255));
#endif

{
   extern bool _g3d_enable_blend;
   uchar tmppal_lower[32*3];
   extern uchar ppall[]; // pointer to main shadow palette

   _g3d_enable_blend = (start_mem >= BLEND_THRESHOLD);
   if (_g3d_enable_blend)
   {
      LG_memcpy(tmppal_lower,ppall,32*3);
      LG_memset(ppall,0,32*3);
      gr_set_pal(0, 256, ppall);

      gr_init_blend(1);                // we want 2 tables, really, basically, and all 

      LG_memcpy(ppall,tmppal_lower,32*3);
      gr_set_pal(0, 256, ppall);
   }
}

   shock_free_ipal();
 //  Spew(DSRC_EDITOR_Screen, ("Loaded the palette...\n"));
   return(OK);
}

// The inverse palette, which is only needed for making translucency tables.
void shock_alloc_ipal(void)
{
	size_t size;

	if (grd_ipal == NULL)
		grd_ipal = pc_file("ipal.dat", &size);
}

void shock_free_ipal(void)
{
	if (grd_ipal != NULL)
		DisposePtr((Ptr)grd_ipal);
	grd_ipal = NULL;
}

errtype init_gamesys()
{
	extern void game_sched_init(void);
	
	// Load data for weapons, drugs, wares
	drugs_init();
     init_all_side_icons();
	//KLC wares_init();						doesn't do anything.  leave it out.
	game_sched_init();
	
	return(OK);
}

errtype free_gamesys(void)
{
   extern void game_sched_free(void);
   game_sched_free();

   return(OK);
}


// Okay, this should all move to somewhere more real, but I really
// can't put it in the right place until the new 3d regime comes into
// being

#define MAX_CUSTOMS        30

errtype init_3d_objects()
{
   vx_init(16);
   return(OK);
}

errtype obj_3d_shutdown()
{
   vx_close();
   return(OK);
}

errtype init_load_resources()
{
	// The screen art, the 3d objects and their materials
	if (ResOpenFile("gamescr.res") < 0)
		critical_error(CRITERR_RES|1);
	if ((mfdart_res_file=open_mfdart(which_lang)) < 0)
		critical_error(CRITERR_RES|2);
	if (ResOpenFile("obj3d.res") < 0)
		critical_error(CRITERR_RES|9);
	if (ResOpenFile("citmat.res") < 0)
		critical_error(CRITERR_RES|9);

	// Without sound effects the game goes on silently.
	if (ResOpenFile("digifx.res") < 0)
		sfx_on = FALSE;
	return(OK);
}
