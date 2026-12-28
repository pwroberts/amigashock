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
//		ResBuild.c	Resource-file building routines
//		After the PC version by Rex E. Bradford (REX)

#include "res.h"
#include "res_.h"
#include "lzw.h"

#define CTRL_Z 26		// make sure comment ends with one, so can type a file

static ResFile *GetEditFile(short filenum)
{
	if (filenum < 0 || filenum > MAX_RESFILENUM || resFile[filenum].fd < 0 || !resFile[filenum].edit)
		{
		DebugStr("Resource file isn't open for writing");
		return(NULL);
		}
	return(&resFile[filenum]);
}

//	-------------------------------------------------------
//
//	ResSetComment() sets comment in res header.

void ResSetComment(int filenum, const char *comment)
{
	ResFile *prf = GetEditFile(filenum);
	char buff[RES_COMMENT_SIZE];

	if (prf == NULL)
		return;
	LG_memset(buff, 0, sizeof(buff));
	strncpy(buff, comment, sizeof(buff) - 2);
	buff[strlen(buff)] = CTRL_Z;
	if (!ResWriteAt(prf->fd, RES_COMMENT_POS, buff, sizeof(buff)))
		DebugStr("ResSetComment: write error");
}

//	-------------------------------------------------------
//
//	ResWrite() writes a resource to an open resource file.
//
//	Data goes out as it is: application types should be in the byte order that
//	they want to be read in.  Types that ResConv.c converts can't be written.
//
//	Returns the total number of bytes written out, or -1 if there
//	was a writing error.

int ResWrite(Id id)
{
	ResDesc *prd;
	ResFile *prf;
	ResDirEntry entry, *pnew;
	RefTable *prt = NULL;
	uchar *p, *pcomp = NULL;
	long size, tableSize = 0, compSize = -1;
	int result = -1;

	if (!ResCheckId(id))
		return(-1);
	prd = RESDESC(id);
	if ((prf = GetEditFile(prd->filenum)) == NULL)
		return(-1);
	if (prd->ptr == NULL || ResGetConverter(prd->type)->func != NULL)
		{
		DebugStr("ResWrite: can't write this resource");
		return(-1);
		}

//	Check if item already in directory, if so erase it.  If directory full, grow it.

	ResEraseIfInFile(id);
	if (prf->numEntries == prf->numAllocDir)
		{
		pnew = (ResDirEntry *)ResMalloc((prf->numAllocDir + DEFAULT_RES_GROWDIRENTRIES) * sizeof(ResDirEntry));
		if (pnew == NULL)
			return(-1);
		LG_memcpy(pnew, prf->pdir, prf->numEntries * sizeof(ResDirEntry));
		DisposePtr((Ptr)prf->pdir);
		prf->pdir = pnew;
		prf->numAllocDir += DEFAULT_RES_GROWDIRENTRIES;
		}

	entry.id = id;
	entry.flags = prd->flags;
	entry.type = prd->type;
	entry.size = prd->size;

//	If compound, write out reftable without compression

	p = (uchar *)prd->ptr;
	size = prd->size;
	if (prd->flags & RDF_COMPOUND)
		{
		tableSize = REFTABLESIZE(((RefTable *)p)->numRefs);
		prt = (RefTable *)ResMalloc(tableSize);
		if (prt == NULL)
			return(-1);
		LG_memcpy(prt, p, tableSize);
		port_swap32(prt->offset, prt->numRefs + 1);
		port_swap16(&prt->numRefs, 1);
		if (!ResWriteAt(prf->fd, prf->currDataOffset, prt, tableSize))
			goto DONE;
		p += tableSize;
		size -= tableSize;
		}

//	If compression, try it (may not work out)

	if ((entry.flags & RDF_LZW) && size > 0 && (pcomp = (uchar *)ResMalloc(size)) != NULL)
		compSize = LzwCompressBuff2Buff(p, size, pcomp, size);
	if (compSize > 0)
		{
		p = pcomp;
		size = compSize;
		}
	else
		entry.flags &= ~RDF_LZW;

	if (!ResWriteAt(prf->fd, prf->currDataOffset + tableSize, p, size))
		goto DONE;
	entry.csize = tableSize + size;

//	Advance dir num entries, current data offset

	prd->offset = prf->currDataOffset;
	prd->flags = entry.flags;
	prd->csize = entry.csize;
	prf->pdir[prf->numEntries++] = entry;
	prf->currDataOffset = RES_OFFSET_ALIGN(prf->currDataOffset + entry.csize);
	result = entry.csize;

DONE:
	if (result < 0)
		DebugStr("ResWrite: write error");
	if (prt != NULL)
		DisposePtr((Ptr)prt);
	if (pcomp != NULL)
		DisposePtr((Ptr)pcomp);
	return(result);
}

//	-------------------------------------------------------------
//
//	ResKill() not only deletes a resource from memory, it removes it
//	from the file too.

void ResKill(Id id)
{
	if (!ResCheckId(id))
		return;
	if (GetEditFile(ResFilenum(id)) != NULL)
		ResEraseIfInFile(id);
	ResDelete(id);
}

//	-------------------------------------------------------------
//
//	ResPack() removes holes from a resource file.  The end of the file isn't
//	cut off, there is no portable way to do that.
//
//	Returns: # bytes reclaimed

#define SIZE_RESCOPY 16384

static bool CopyBytes(int fd, long writePos, long readPos, long size, uchar *buff)
{
	long n;

	for (; size > 0; size -= n, readPos += n, writePos += n)
		{
		n = size < SIZE_RESCOPY ? size : SIZE_RESCOPY;
		if (!ResReadAt(fd, readPos, buff, n) || !ResWriteAt(fd, writePos, buff, n))
			return FALSE;
		}
	return TRUE;
}

long ResPack(int filenum)
{
	ResFile *prf = GetEditFile(filenum);
	ResDirEntry *pe, *peWrite;
	ResDesc *prd;
	uchar *buff;
	long i, n, dataRead, dataWrite, reclaimed;

	if (prf == NULL || !prf->needsPack)
		return(0);
	buff = (uchar *)ResMalloc(SIZE_RESCOPY);
	if (buff == NULL)
		return(0);

	dataRead = dataWrite = prf->dataOffset;
	pe = peWrite = prf->pdir;
	n = prf->numEntries;
	for (i = 0; i < n; i++, pe++)
		{
		if (pe->id != 0)
			{
			if (dataRead != dataWrite && !CopyBytes(prf->fd, dataWrite, dataRead, pe->csize, buff))
				DebugStr("ResPack: error copying");
			prd = RESDESC(pe->id);
			if (pe->id <= resDescMax && prd->filenum == filenum && prd->offset == dataRead)
				prd->offset = dataWrite;
			dataRead = RES_OFFSET_ALIGN(dataRead + pe->csize);
			dataWrite = RES_OFFSET_ALIGN(dataWrite + pe->csize);
			*peWrite++ = *pe;
			}
		else
			dataRead = RES_OFFSET_ALIGN(dataRead + pe->csize);
		}
	DisposePtr((Ptr)buff);

	reclaimed = prf->currDataOffset - dataWrite;
	prf->numEntries = peWrite - prf->pdir;
	prf->currDataOffset = dataWrite;
	prf->needsPack = FALSE;
	return(reclaimed);
}

//	--------------------------------------------------------
//
//	ResEraseIfInFile() erases a resource if it's in its file's directory.
//	The file must be open for writing.

void ResEraseIfInFile(Id id)
{
	ResFile *prf = &resFile[ResFilenum(id)];
	long i;

	for (i = 0; i < prf->numEntries; i++)
		if (prf->pdir[i].id == id)
			{
			prf->pdir[i].id = 0;
			prf->needsPack = TRUE;
			}
}
