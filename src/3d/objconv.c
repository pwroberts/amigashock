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
//		ObjConv.c	Convert 3d objects from the PC version's byte order
//
//	The Mac version swapped the words of an object back and forth each time it
//	drew it.  Here it happens once, when the object is loaded.  The converter
//	follows all paths through the object, like the interpreter in interp.c would.

#include "lg.h"
#include "3d.h"

#define MAX_OBJECT_SIZE 32766		// jumps are signed words
#define MAX_PATHS 1000				// that still need following

//	For each opcode, what follows it.  `w' is a word, `l' a long.  `*' repeats
//	the rest as often as the first word says (or the last one, for tmap).
//	`j' is a jump: a word, relative to the opcode, where another path starts.

static const char *const operands[] = {
	"",				//  0 eof
	"jllllll",		//  1 jnorm
	"ww",				//  2 lnres
	"ww*lll",		//  3 multires
	"w*w",			//  4 polyres
	"w",				//  5 setcolor
	"lllllljj",		//  6 sortnorm
	NULL,				//  7 debug: ends the object
	"w*ww",			//  8 setshade
	"w",				//  9 goursurf
	"wwl",			// 10 x_rel
	"wwl",			// 11 y_rel
	"wwl",			// 12 z_rel
	"wwll",			// 13 xy_rel
	"wwll",			// 14 xz_rel
	"wwll",			// 15 yz_rel
	NULL,				// 16 icall_p: has a pointer in it, can't come from a file
	NULL,				// 17 icall_b
	NULL,				// 18 icall_h
	NULL,				// 19
	"j",				// 20 sfcal
	"wlll",			// 21 defres
	"wlllw",			// 22 defres_i
	"www",			// 23 getparms
	"www",			// 24 getparms_i
	"w",				// 25 gour_p
	"w",				// 26 gour_vc
	"w",				// 27 getvcolor
	"ww",				// 28 getvscolor
	"w*wll",			// 29 rgbshades (the last long isn't used)
	"w",				// 30 draw_mode
	"w",				// 31 getpcolor
	"ww",				// 32 getpscolor
	NULL,				// 33 scaleres: never worked
	"ww",				// 34 vpnt_p
	"ww",				// 35 vpnt_v
	"wll",			// 36 setuv
	"w*wll",			// 37 uvlist
	"ww*w",			// 38 tmap
	"www",			// 39 dbg
};

#define N_OPS ((int)(sizeof(operands) / sizeof(operands[0])))

//	Returns: TRUE if ok, FALSE if this isn't a proper object (which is then
//	partly converted, so don't draw it)

bool g3_convert_object(uchar *object, long size)
{
	uchar *seen;			// one bit for each word in the object
	short *paths;			// where paths start
	int n_paths, op, count, jump;
	long pos, start;
	const char *p, *repeat;
	bool ok = FALSE;

	if (size < 2 || size > MAX_OBJECT_SIZE)
		return FALSE;
	seen = (uchar *)NewPtrClear(size / 16 + 1);
	paths = (short *)NewPtr(MAX_PATHS * sizeof(short));
	if (seen == NULL || paths == NULL)
		goto DONE;

	paths[0] = 0;
	n_paths = 1;
	while (n_paths > 0)
		{
		pos = paths[--n_paths];
		for (;;)
			{
			if (pos < 0 || (pos & 1) || pos + 2 > size)
				goto DONE;
			if (seen[pos >> 4] & (1 << ((pos >> 1) & 7)))
				break;							// been here
			seen[pos >> 4] |= 1 << ((pos >> 1) & 7);

			start = pos;
			port_swap16(object + pos, 1);
			op = *(ushort *)(object + pos);
			pos += 2;
			if (op >= N_OPS || operands[op] == NULL)
				goto DONE;

			count = 0;
			repeat = NULL;
			for (p = operands[op]; ; p++)
				{
				if (*p == '*')
					{
					repeat = p;
					count = *(ushort *)(object + (op == 38 ? start + 4 : start + 2));
					if (count == 0)
						break;
					continue;
					}
				if (*p == 0)
					{
					if (repeat == NULL || --count <= 0)
						break;
					p = repeat;
					continue;
					}
				if (pos + (*p == 'l' ? 4 : 2) > size)
					goto DONE;
				if (*p == 'l')
					{
					port_swap32(object + pos, 1);
					pos += 4;
					continue;
					}
				port_swap16(object + pos, 1);
				if (*p == 'j')
					{
					jump = start + *(short *)(object + pos);
					if (jump < 0 || jump >= size || n_paths == MAX_PATHS)
						goto DONE;
					paths[n_paths++] = jump;
					}
				pos += 2;
				}
			if (op == 0)
				break;
			}
		}
	ok = TRUE;

DONE:
	if (seen != NULL)
		DisposePtr((Ptr)seen);
	if (paths != NULL)
		DisposePtr((Ptr)paths);
	return ok;
}
