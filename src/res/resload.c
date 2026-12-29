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
//		ResLoad.c	Load resource from resource file
//		After the PC version by Rex E. Bradford (REX)

#include "res.h"
#include "res_.h"
#include "lzw.h"

//	-----------------------------------------------------------
//
//	ResLoadResource() loads a resource, decompressing it if it is compressed.
//	The caller must put it in the LRU chain or lock it.
//
//	Returns: ptr to resource, or NULL if problem

void (*ResLoading)(bool on);

void *ResLoadResource(Id id)
{
	ResDesc *prd = RESDESC(id);
	void *p;

	if (prd->ptr != NULL)
		return(prd->ptr);

	p = ResMalloc(ResSize(id));
	if (p == NULL)
		{
		DebugStr("ResLoadResource: out of memory");
		return(NULL);
		}
	if (ResLoading)
		ResLoading(TRUE);
	if (!ResRetrieve(id, p))
		{
		DisposePtr((Ptr)p);
		p = NULL;
		}
	if (ResLoading)
		ResLoading(FALSE);
	if (p == NULL)
		return(NULL);
	prd->ptr = p;
	return(p);
}

//	---------------------------------------------------------
//
//	ResRetrieve() reads a resource from disk into a buffer of ResSize() bytes.
//
//	Returns: TRUE if retrieved, FALSE if problem

bool ResRetrieve(Id id, void *buffer)
{
	ResDesc *prd = RESDESC(id);
	const ResConverter *conv = ResGetConverter(prd->type);
	RefTable *prt;
	uchar *raw;
	long tableSize = 0, fileOffset, i;
	int fd = resFile[prd->filenum].fd;
	bool ok = FALSE;

	if (fd < 0 || prd->offset <= RES_OFFSET_PENDING)
		return FALSE;

//	Items that get bigger can't be converted in place

	raw = conv->extra ? (uchar *)ResMalloc(prd->size) : (uchar *)buffer;
	if (raw == NULL)
		return FALSE;

//	If compound, read in ref table

	if (prd->flags & RDF_COMPOUND)
		{
		if (!ResReadAt(fd, prd->offset, raw, sizeof(RefIndex)))
			goto DONE;
		tableSize = REFTABLESIZE(port_le16(raw));
		if (tableSize > prd->size || !ResReadAt(fd, prd->offset, raw, tableSize))
			goto DONE;
		}

//	Read in data

	if (prd->flags & RDF_LZW)
		{
		if (lseek(fd, prd->offset + tableSize, SEEK_SET) < 0 ||
			(prd->size > tableSize &&
			LzwExpandFd2Buff(fd, raw + tableSize, 0, prd->size - tableSize) < prd->size - tableSize))
			goto DONE;
		}
	else if (!ResReadAt(fd, prd->offset + tableSize, raw + tableSize, prd->size - tableSize))
		goto DONE;

//	Convert it

	if (!(prd->flags & RDF_COMPOUND))
		{
		if (conv->func)
			conv->func((uchar *)buffer, raw, prd->size, conv->extra);
		}
	else
		{
		prt = (RefTable *)buffer;
		if (raw != (uchar *)buffer)
			LG_memcpy(buffer, raw, tableSize);
		ResConvertRefTable(prt, conv->extra);
		if (conv->func)
			for (i = 0; i < prt->numRefs; i++)
				{
				fileOffset = prt->offset[i] - i * conv->extra;
				if (RefSize(prt, i) > conv->extra)
					conv->func(REFPTR(prt, i), raw + fileOffset, RefSize(prt, i) - conv->extra,
						(i + 1) * conv->extra);
				}
		}
	ok = TRUE;

DONE:
	if (!ok)
		DebugStr("ResRetrieve: error reading resource");
	if (raw != (uchar *)buffer)
		DisposePtr((Ptr)raw);
	return ok;
}
