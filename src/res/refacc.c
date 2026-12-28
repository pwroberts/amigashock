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
//		RefAcc.c		Resource access of items in compound resources
//		After the PC version by Rex E. Bradford (REX)

#include "res.h"
#include "res_.h"
#include "lzw.h"

static bool CheckCompound(Id id)
{
	if (!ResCheckId(id))
		return FALSE;
	if (!ResIsCompound(id))
		{
		DebugStr("Resource is not compound");
		return FALSE;
		}
	return TRUE;
}

//	---------------------------------------------------------
//
//	RefLock() locks a compound resource and returns ptr to item.
//
//	Returns: ptr to item, or NULL (and nothing locked) if problem

void *RefLock(Ref ref)
{
	RefTable *prt;

	if (!CheckCompound(REFID(ref)))
		return(NULL);
	prt = (RefTable *)ResLock(REFID(ref));
	if (prt == NULL)
		return(NULL);
	if (!RefIndexValid(prt, REFINDEX(ref)))
		{
		ResUnlock(REFID(ref));
		return(NULL);
		}
	return(REFPTR(prt, REFINDEX(ref)));
}

//	---------------------------------------------------------
//
//	RefGet() gets a ptr to an item in a compound resource (ref).  The ptr is
//	only guaranteed until the next ResMalloc(), ResLock(), ResGet(), etc.

void *RefGet(Ref ref)
{
	RefTable *prt;

	if (!CheckCompound(REFID(ref)))
		return(NULL);
	prt = (RefTable *)ResGet(REFID(ref));
	if (prt == NULL || !RefIndexValid(prt, REFINDEX(ref)))
		return(NULL);
	return(REFPTR(prt, REFINDEX(ref)));
}

//	---------------------------------------------------------
//
//	ResNumRefs() returns number of refs, or -1 if error.

int ResNumRefs(Id id)
{
	ResDesc *prd;
	uchar num[2];

	if (!CheckCompound(id))
		return(-1);
	prd = RESDESC(id);
	if (prd->ptr != NULL)
		return(((RefTable *)prd->ptr)->numRefs);
	if (!ResReadAt(resFile[prd->filenum].fd, prd->offset, num, sizeof(num)))
		return(-1);
	return(port_le16(num));
}

//	---------------------------------------------------------
//
//	ResExtractRefTable() extracts a compound res's ref table into a buffer.
//
//		size = size of buffer in bytes
//
//	Returns: 0 if ok, -1 if error

int ResExtractRefTable(Id id, RefTable *prt, long size)
{
	ResDesc *prd;
	long tableSize;
	int numRefs;

	if ((numRefs = ResNumRefs(id)) < 0)
		return(-1);
	tableSize = REFTABLESIZE(numRefs);
	if (tableSize > size)
		{
		DebugStr("ResExtractRefTable: ref table too large for buffer");
		return(-1);
		}

	prd = RESDESC(id);
	if (prd->ptr != NULL)
		LG_memcpy(prt, prd->ptr, tableSize);
	else
		{
		if (!ResReadAt(resFile[prd->filenum].fd, prd->offset, prt, tableSize))
			return(-1);
		ResConvertRefTable(prt, ResGetConverter(prd->type)->extra);
		}
	return(0);
}

//	---------------------------------------------------------
//
//	ResReadRefTable() reads a compound resource's ref table.
//
//	Returns: ptr to reftable, or NULL.  Free it with ResFreeRefTable().

RefTable *ResReadRefTable(Id id)
{
	RefTable *prt;
	int numRefs;

	if ((numRefs = ResNumRefs(id)) < 0)
		return(NULL);
	prt = (RefTable *)ResMalloc(REFTABLESIZE(numRefs));
	if (prt != NULL && ResExtractRefTable(id, prt, REFTABLESIZE(numRefs)) < 0)
		{
		DisposePtr((Ptr)prt);
		prt = NULL;
		}
	return(prt);
}

//	---------------------------------------------------------
//
//	RefExtract() extracts a ref item from a compound resource, without
//	loading the rest of it.
//
//		prt  = ptr to ref table, or NULL to have it read from the file
//		ref  = ref
//		buff = ptr to buffer (use RefSize() to compute needed buffer size)
//
//	Returns: ptr to supplied buffer, or NULL if problem

void *RefExtract(RefTable *prt, Ref ref, void *buff)
{
	Id id = REFID(ref);
	RefIndex index = REFINDEX(ref);
	ResDesc *prd;
	RefTable *tempTable = NULL;
	const ResConverter *conv;
	uchar *raw = NULL;
	long offset, size, tableSize;
	int fd;
	void *result = NULL;

	if (!CheckCompound(id))
		return(NULL);
	if (prt == NULL)
		prt = tempTable = ResReadRefTable(id);
	if (prt == NULL)
		return(NULL);
	if (!RefIndexValid(prt, index))
		{
		DebugStr("RefExtract: index too large");
		goto DONE;
		}

	prd = RESDESC(id);
	if (prd->ptr != NULL)
		{
		LG_memcpy(buff, REFPTR(prt, index) - (uchar *)prt + (uchar *)prd->ptr, RefSize(prt, index));
		result = buff;
		goto DONE;
		}

//	Where the item is in the file, and how big

	conv = ResGetConverter(prd->type);
	offset = prt->offset[index] - index * conv->extra;
	size = RefSize(prt, index) - conv->extra;
	tableSize = REFTABLESIZE(prt->numRefs);
	raw = conv->extra ? (uchar *)ResMalloc(size) : (uchar *)buff;
	if (raw == NULL)
		goto DONE;
	fd = resFile[prd->filenum].fd;

//	If LZW, extract with skipping, else seek & read

	if (prd->flags & RDF_LZW)
		{
		if (lseek(fd, prd->offset + tableSize, SEEK_SET) < 0 ||
			(size > 0 && LzwExpandFd2Buff(fd, raw, offset - tableSize, size) < size))
			goto DONE;
		}
	else if (!ResReadAt(fd, prd->offset + offset, raw, size))
		goto DONE;

	if (conv->func)
		conv->func((uchar *)buff, raw, size, prt->offset[index] + conv->extra - offset);
	result = buff;

DONE:
	if (raw != NULL && raw != (uchar *)buff)
		DisposePtr((Ptr)raw);
	if (tempTable != NULL)
		DisposePtr((Ptr)tempTable);
	return(result);
}
