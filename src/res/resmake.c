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
//		ResMake.c	Resource making
//		After the PC version by Rex E. Bradford (REX)

#include "res.h"
#include "res_.h"

//	--------------------------------------------------------
//
//	ResMake() makes a resource from a data block.
//
//		Id      = id of resource
//		ptr     = ptr to memory block (resource is not copied; this should
//					point to storage where the resource can live indefinitely)
//		size    = size of resource in bytes
//		type    = resource type (RTYPE_XXX)
//		filenum = file number
//		flags   = flags (RDF_XXX)

void ResMake(Id id, void *ptr, long size, uchar type, short filenum, uchar flags)
{
	ResDesc *prd;

	ResExtendDesc(id);
	if (ResInUse(id))
		ResDelete(id);

//	Add us to the soup, set lock so doesn't get swapped out

	prd = RESDESC(id);
	prd->ptr = ptr;
	prd->offset = RES_OFFSET_PENDING;
	prd->size = size;
	prd->filenum = filenum;
	prd->lock = 1;
	prd->flags = flags;
	prd->type = type;
}

//	---------------------------------------------------------------
//
//	ResMakeCompound() makes an empty compound resource, which the resource
//	system does own.  Get rid of it with ResDelete().

void ResMakeCompound(Id id, uchar type, short filenum, uchar flags)
{
	RefTable *prt;

	prt = (RefTable *)ResMalloc(REFTABLESIZE(0));
	if (prt == NULL)
		{
		DebugStr("ResMakeCompound: out of memory");
		return;
		}
	prt->numRefs = 0;
	prt->offset[0] = REFTABLESIZE(0);
	ResMake(id, prt, REFTABLESIZE(0), type, filenum, flags | RDF_COMPOUND);
}

//	---------------------------------------------------------------
//
//	ResAddRef() adds an item to a compound resource made with
//	ResMakeCompound(), or replaces one.
//
//		ref      = reference
//		pitem    = ptr to item's data (copied from here, unlike simple resource)
//		itemSize = size of item

void ResAddRef(Ref ref, void *pitem, long itemSize)
{
	Id id = REFID(ref);
	RefIndex index = REFINDEX(ref);
	ResDesc *prd;
	RefTable *old, *prt;
	long i, newRefs, newSize, tail;

	if (!ResCheckId(id))
		return;
	prd = RESDESC(id);
	if (!ResIsCompound(id) || prd->offset != RES_OFFSET_PENDING)
		{
		DebugStr("ResAddRef: not a new compound resource");
		return;
		}
	old = (RefTable *)prd->ptr;

//	Lay out the new resource, then copy what stays

	newRefs = index < old->numRefs ? old->numRefs : index + 1;
	newSize = prd->size + itemSize + (newRefs - old->numRefs) * sizeof(long);
	if (index < old->numRefs)
		newSize -= RefSize(old, index);
	prt = (RefTable *)ResMalloc(newSize);
	if (prt == NULL)
		{
		DebugStr("ResAddRef: out of memory");
		return;
		}
	prt->numRefs = newRefs;
	prt->offset[0] = REFTABLESIZE(newRefs);
	for (i = 0; i < newRefs; i++)
		prt->offset[i + 1] = prt->offset[i] +
			(i == index ? itemSize : i < old->numRefs ? RefSize(old, i) : 0);

	tail = index < old->numRefs ? index : old->numRefs;		// # items before the new one
	LG_memcpy(REFPTR(prt, 0), REFPTR(old, 0), old->offset[tail] - old->offset[0]);
	LG_memcpy(REFPTR(prt, index), pitem, itemSize);
	if (index < old->numRefs)
		LG_memcpy(REFPTR(prt, index + 1), REFPTR(old, index + 1),
			old->offset[old->numRefs] - old->offset[index + 1]);

	DisposePtr((Ptr)old);
	prd->ptr = prt;
	prd->size = newSize;
}

//	-------------------------------------------------------------
//
//	ResUnmake() forgets about a resource, but leaves its memory alone.
//		In this way, a program may take over management
//		of the resource data, and the RES system forgets about it.
//		This is typically done when user-managed data needs to be
//		written to a resource file, using ResMake(),ResWrite(),ResUnmake().

void ResUnmake(Id id)
{
	ResDesc *prd;

	if (!ResCheckId(id))
		return;
	prd = RESDESC(id);
	if (prd->ptr != NULL && prd->lock == 0)
		ResRemoveFromLRU(prd);
	LG_memset(prd, 0, sizeof(ResDesc));
}
