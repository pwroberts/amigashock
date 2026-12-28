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
//		ResAcc.c		Resource access
//		After the PC version by Rex E. Bradford (REX)

#include "res.h"
#include "res_.h"

//	---------------------------------------------------------
//
//	ResLock() locks a resource and returns ptr, or NULL if problem.

void *ResLock(Id id)
{
	ResDesc *prd;

	if (!ResCheckId(id))
		return(NULL);
	prd = RESDESC(id);

	if (prd->ptr == NULL)
		{
		if (ResLoadResource(id) == NULL)
			return(NULL);
		}
	else if (prd->lock == 0)
		ResRemoveFromLRU(prd);

	if (prd->lock == RES_MAXLOCK)
		DebugStr("ResLock: too many locks");
	else
		prd->lock++;
	return(prd->ptr);
}

void *ResLockHi(Id id)
{
	return(ResLock(id));
}

//	---------------------------------------------------------
//
//	ResUnlock() unlocks a resource.

void ResUnlock(Id id)
{
	ResDesc *prd;

	if (!ResCheckId(id))
		return;
	prd = RESDESC(id);

	if (prd->lock > 0 && --prd->lock == 0 && prd->ptr != NULL)
		ResAddToTail(prd);
}

//	-------------------------------------------------------------
//
//	ResGet() gets a ptr to a resource, or NULL if problem.  The ptr is only
//	guaranteed until the next ResMalloc(), ResLock(), ResGet(), etc.

void *ResGet(Id id)
{
	ResDesc *prd;

	if (!ResCheckId(id))
		return(NULL);
	prd = RESDESC(id);

	if (prd->ptr == NULL)
		{
		if (ResLoadResource(id) != NULL)
			ResAddToTail(prd);
		}
	else if (prd->lock == 0)
		ResMoveToTail(prd);
	return(prd->ptr);
}

//	---------------------------------------------------------
//
//	ResExtract() copies a resource into a buffer of ResSize() bytes.
//
//	Returns: ptr to supplied buffer, or NULL if problem

void *ResExtract(Id id, void *buffer)
{
	if (!ResCheckId(id))
		return(NULL);
	if (ResPtr(id) != NULL)
		LG_memcpy(buffer, ResPtr(id), ResSize(id));
	else if (!ResRetrieve(id, buffer))
		return(NULL);
	return(buffer);
}

//	----------------------------------------------------------
//
//	ResDrop() drops a resource from memory for awhile.

void ResDrop(Id id)
{
	ResDesc *prd;

	if (!ResCheckId(id))
		return;
	prd = RESDESC(id);
	if (prd->ptr == NULL)
		return;

	if (prd->lock == 0)
		ResRemoveFromLRU(prd);
	else
		DebugStr("ResDrop: resource is locked, dropping anyway");
	prd->lock = 0;
	DisposePtr((Ptr)prd->ptr);
	prd->ptr = NULL;
}

//	-------------------------------------------------------
//
//	ResDelete() deletes a resource forever, but not from its file.

void ResDelete(Id id)
{
	ResDesc *prd;

	if (!ResCheckId(id))
		return;
	prd = RESDESC(id);
	if (prd->ptr != NULL)
		{
		if (prd->lock == 0)
			ResRemoveFromLRU(prd);
		DisposePtr((Ptr)prd->ptr);
		}
	LG_memset(prd, 0, sizeof(ResDesc));
}
