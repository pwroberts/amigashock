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
 * $Source: r:/prj/lib/src/input/RCS/kbcook.c $
 * $Revision: 1.5 $
 * $Author: kaboom $
 * $Date: 1994/08/15 16:35:59 $
 *
 * Routines to convert raw scan codes to more useful cooked codes.
 *
 * This file is part of the input library.
 */

#include "lg.h"
#include "kbcook.h"
#include "platform.h"
//#include <kbmod.h>
//#include <kbscan.h>

//----------------------------------------------------------------------------
// This cooks kbc codes into ui codes which include ascii stuff.
//----------------------------------------------------------------------------
//  The "cooked" info already exists in the kbs_event record, so this just
//  formats it as expected.
//----------------------------------------------------------------------------
errtype kb_cook(kbs_event ev, ushort *cooked, bool *results)
{
	*results = TRUE;
	*cooked = ev.ascii;
	*cooked |= (short)ev.state << KB_DOWN_SHF;
	if (ev.modifiers & KB_MOD_CTRL)
		*cooked |= KB_FLAG_CTRL;
	if (ev.modifiers & KB_MOD_SHIFT)
		*cooked |= KB_FLAG_SHIFT;
	if (ev.modifiers & KB_MOD_ALT)
		*cooked |= KB_FLAG_ALT;
	return OK;
}

bool kb_get_cooked(ushort *key)
{
   bool res = FALSE;
   kbs_event ev = kb_next();
   if (ev.code == KBC_NONE) return res;
   kb_cook(ev,key,&res);
   return res;
}
