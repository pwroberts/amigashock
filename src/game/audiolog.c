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
 * $Source: r:/prj/cit/src/RCS/audiolog.c $
 * $Revision: 1.17 $
 * $Author: dc $
 * $Date: 1994/11/19 20:35:27 $
 */
/* The spoken logs and barks: movies with sound only, one resource each. When there is
   no sound, or no file, audiolog_play says so, and the caller shows the text. */

#include "audiolog.h"
#include "alogdev.h"
#include "criterr.h"
#include "faketime.h"
#include "map.h"
#include "tools.h"
#include "musicai.h"

bool audiolog_cancel_func(short , ulong , void* );

int 		curr_alog = -1;
uchar 	audiolog_setting = 1;
char secret_pending_hack;

// this can become RES_alog_email0 once there is one
#define AUDIOLOG_BASE_ID      2741
#define AUDIOLOG_BARK_BASE_ID 3100
#define NO_LOG_ID             0x44     // the player's log-to-self has no audiolog

static const char *const bark_files[] = { "citbark.res", "frnbark.res", "gerbark.res" };
static const char *const alog_files[] = { "citalog.res", "frnalog.res", "geralog.res" };

errtype audiolog_init()
{
   return(OK);
}

int audiologs_started;			// for the tests

errtype audiolog_play(int email_id)
{
	extern uchar	curr_alog_vol;
	extern char	which_lang;
	bool is_bark = email_id > (AUDIOLOG_BARK_BASE_ID - AUDIOLOG_BASE_ID);

	if ((!sfx_on) || (!audiolog_setting))
		return(ERR_NOEFFECT);

	audiolog_stop();
	if (email_id == NO_LOG_ID)
		return(ERR_NOEFFECT);
	if (!alogdev_play(is_bark ? bark_files[which_lang] : alog_files[which_lang],
	                  AUDIOLOG_BASE_ID + email_id, curr_alog_vol))
		return(ERR_FREAD);
	curr_alog = email_id;
	audiologs_started++;
	return(OK);
}

void audiolog_stop()
{
	extern void player_dead(void);

	if (curr_alog != -1)
		alogdev_stop();
	curr_alog = -1;
	if (secret_pending_hack)
	{
		secret_pending_hack = 0;
		player_dead();
	}
}

errtype audiolog_loop_callback()
{
	if (curr_alog != -1 && !alogdev_busy())
		audiolog_stop();
	return(OK);
}

// if email_id is -1, returns whether or not anything is playing
// if email_id != -1, matches whether or not that specific email_id is playing
//-------------------------------------------------------------
bool audiolog_playing(int email_id)
{
	if (email_id == -1)
		return(curr_alog != -1);
	else
		return(curr_alog == email_id);
}

//-------------------------------------------------------------
//  Start playing a bark file.
//-------------------------------------------------------------
errtype audiolog_bark_play(int bark_id)
{
	if (global_fullmap->cyber)
		return(ERR_NOEFFECT);
	else
		return(audiolog_play(bark_id + (AUDIOLOG_BARK_BASE_ID - AUDIOLOG_BASE_ID)));
}

//-------------------------------------------------------------
//  Stop playing audiolog (in response to a hotkey).
//-------------------------------------------------------------
bool audiolog_cancel_func(short , ulong , void* )
{
	audiolog_stop();
	return(TRUE);
}
