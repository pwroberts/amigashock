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
//		Res.C		Resource Manager primary access routines
//		After the PC version by Rex E. Bradford (REX)

#include "res.h"
#include "res_.h"

//	The resource descriptor table

ResDesc *gResDesc;					// ptr to array of resource descriptors
Id resDescMax;							// max id in res desc
#define DEFAULT_RESMAX 1023		// default max resource id
#define DEFAULT_RESGROW 1024		// grow by blocks of 1024 resources, must be power of 2!

//	---------------------------------------------------------
//		INITIALIZATION AND TERMINATION
//	---------------------------------------------------------

void ResInit()
{
	int i;

	resDescMax = DEFAULT_RESMAX;
	gResDesc = (ResDesc *)NewPtrClear((DEFAULT_RESMAX + 1) * sizeof(ResDesc));
	if (gResDesc == NULL)
		{
		DebugStr("ResInit: Can't allocate the global resource descriptor table.");
		exit(20);
		}

	gResDesc[ID_HEAD].next = ID_TAIL;
	gResDesc[ID_TAIL].prev = ID_HEAD;

	for (i = 0; i <= MAX_RESFILENUM; i++)
		resFile[i].fd = -1;
}

void ResTerm()
{
	int i;

	if (gResDesc == NULL)
		return;

	for (i = 0; i <= MAX_RESFILENUM; i++)
		if (resFile[i].fd >= 0)
			ResCloseFile(i);

	DisposePtr((Ptr)gResDesc);
	gResDesc = NULL;
	resDescMax = 0;
}

//	---------------------------------------------------------
//
//	ResGrowResDescTable() grows the descriptor table so that it includes id.

void ResGrowResDescTable(Id id)
{
	long newAmt, currAmt;
	ResDesc *pnew;

	currAmt = resDescMax + 1;
	newAmt = ((long)id + DEFAULT_RESGROW) & ~(DEFAULT_RESGROW - 1L);
	if (newAmt <= currAmt)
		return;

	pnew = (ResDesc *)ResMalloc(newAmt * sizeof(ResDesc));
	if (pnew == NULL)
		{
		DebugStr("ResGrowDescTable: Can't grow the resource descriptor table.");
		exit(20);
		}
	LG_memcpy(pnew, gResDesc, currAmt * sizeof(ResDesc));
	LG_memset(pnew + currAmt, 0, (newAmt - currAmt) * sizeof(ResDesc));
	DisposePtr((Ptr)gResDesc);
	gResDesc = pnew;
	resDescMax = newAmt - 1;
}

//	---------------------------------------------------------
//		MEMORY
//	---------------------------------------------------------

void ResRemoveFromLRU(ResDesc *prd)
{
	gResDesc[prd->next].prev = prd->prev;
	gResDesc[prd->prev].next = prd->next;
}

void ResAddToTail(ResDesc *prd)
{
	prd->prev = gResDesc[ID_TAIL].prev;
	prd->next = ID_TAIL;
	gResDesc[prd->prev].next = RESDESC_ID(prd);
	gResDesc[ID_TAIL].prev = RESDESC_ID(prd);
}

long ResPage(long size)
{
	long dropped = 0;
	Id id;

	while (dropped < size && (id = gResDesc[ID_HEAD].next) != ID_TAIL)
		{
		dropped += gResDesc[id].size;
		ResDrop(id);
		}
	return(dropped);
}

void *ResMalloc(long size)
{
	void *p;
	long amount = size;

//	Dropping `size' bytes may not leave them in one piece, so keep going.

	while ((p = malloc(size)) == NULL)
		if (ResPage(amount) == 0)
			break;
	return(p);
}

//	---------------------------------------------------------
//		INFORMATION
//	---------------------------------------------------------

long ResSize(Id id)
{
	ResDesc *prd;
	long extra;

	if (!ResCheckId(id))
		return(0);
	prd = RESDESC(id);
	extra = ResGetConverter(prd->type)->extra;
	if (extra != 0)
		extra *= (prd->flags & RDF_COMPOUND) ? ResNumRefs(id) : 1;
	return(prd->size + extra);
}

//	ResCheckId() returns TRUE if there is such a resource, else FALSE & warns.

bool ResCheckId(Id id)
{
	if (id < ID_MIN || id > resDescMax || gResDesc[id].offset == 0)
		{
		char msg[60];
		sprintf(msg, "Resource $%x doesn't exist", id);
		DebugStr(msg);
		return FALSE;
		}
	return TRUE;
}
