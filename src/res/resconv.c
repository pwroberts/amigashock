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
//		ResConv.c	Convert resources from the PC version's layout to this machine's
//
//	The files are little-endian, and their structures are packed for 32-bit
//	pointers.  A big-endian machine needs its words swapped.  On a 64-bit one
//	(the test build) structures with a pointer in them are bigger too, so their
//	items move apart.
//
//	Strings, palettes, shading tables, sounds and stencils aren't converted here:
//	they have no words, or it is up to their users.  The same goes for
//	animation scripts and all application types.

#include "res.h"
#include "res_.h"
#include "2d.h"
#include "2dres.h"
#include "3d.h"

//	Size of a FrameDesc in the file

#define FILE_FRAMEDESC_SIZE 28

//	-----------------------------------------------------------
//
//	Ref table: read as is from the file, converted in place

void ResConvertRefTable(RefTable *prt, long extra)
{
	long i;

	port_swap16(&prt->numRefs, 1);
	port_swap32(prt->offset, prt->numRefs + 1);
	if (extra)
		for (i = 0; i <= prt->numRefs; i++)
			prt->offset[i] += i * extra;
}

//	-----------------------------------------------------------
//
//	Image: FrameDesc, bits, and maybe a palette

static void ConvertImage(uchar *dest, const uchar *src, long size, long shift)
{
	FrameDesc fd;
	uchar *bits;
	long palOffset;

	if (size < FILE_FRAMEDESC_SIZE)
		return;

	LG_memset(&fd, 0, sizeof(fd));
	fd.bm.type = src[4];
	fd.bm.align = src[5];
	fd.bm.flags = port_le16(src + 6);
	fd.bm.w = port_le16(src + 8);
	fd.bm.h = port_le16(src + 10);
	fd.bm.row = port_le16(src + 12);
	fd.bm.wlog = src[14];
	fd.bm.hlog = src[15];
	fd.updateArea.ul.x = port_le16(src + 16);
	fd.updateArea.ul.y = port_le16(src + 18);
	fd.updateArea.lr.x = port_le16(src + 20);
	fd.updateArea.lr.y = port_le16(src + 22);
	fd.pallOff = port_le32(src + 24);

	bits = dest + sizeof(FrameDesc);
	LG_memmove(bits, src + FILE_FRAMEDESC_SIZE, size - FILE_FRAMEDESC_SIZE);

//	A palette (start, count, colors) is the last thing in the item of its image

	if (fd.pallOff)
		{
		fd.pallOff += shift;
		palOffset = size - FILE_FRAMEDESC_SIZE - (4 + 256 * 3);
		if (palOffset >= 0 && port_le16(bits + palOffset) == 0 && port_le16(bits + palOffset + 2) == 256)
			port_swap16(bits + palOffset, 2);
		}
	LG_memcpy(dest, &fd, sizeof(fd));
}

//	-----------------------------------------------------------
//
//	Font

static void ConvertFont(uchar *dest, const uchar *src, long size, long shift)
{
	grs_font *f = (grs_font *)dest;

	if (size < (long)sizeof(grs_font))
		return;
	port_swap16(&f->id, 1);
	port_swap16(&f->min, 2);
	port_swap32(&f->cotptr, 2);
	port_swap16(&f->w, 2);
	port_swap16(f->off_tab, f->max - f->min + 2);
}

//	-----------------------------------------------------------
//
//	3d object

static void ConvertObject(uchar *dest, const uchar *src, long size, long shift)
{
	if (!g3_convert_object(dest, size))
		DebugStr("ResConvert: bad 3d object");
}

//	-----------------------------------------------------------

const ResConverter *ResGetConverter(uchar type)
{
	static const ResConverter none = {0, NULL};
	static const ResConverter image = {sizeof(FrameDesc) - FILE_FRAMEDESC_SIZE, ConvertImage};
	static const ResConverter font = {0, ConvertFont};
	static const ResConverter object = {0, ConvertObject};

	switch (type)
		{
		case RTYPE_IMAGE:	return(&image);
		case RTYPE_FONT:	return(&font);
		case RTYPE_OBJ3D:	return(&object);
		}
	return(&none);
}
