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
//		ResFile.c	Resource Manager file access
//		After the PC version by Rex E. Bradford (REX)


#include "res.h"
#include "res_.h"

//	Resource files start with this signature

static const char resFileSignature[16] = {
	'L','G',' ','R','e','s',' ','F','i','l','e',' ','v','2',13,10};

//	The active resource file info table

ResFile resFile[MAX_RESFILENUM+1];

//	Search path

#define MAX_RESPATHS 8
#define MAX_PATHLEN 256

static char *resPath[MAX_RESPATHS];
static int numResPaths;

//	---------------------------------------------------------
//		READING AND WRITING
//	---------------------------------------------------------

bool ResReadAt(int fd, long offset, void *buff, long size)
{
	return fd >= 0 && lseek(fd, offset, SEEK_SET) == offset && read(fd, buff, size) == size;
}

bool ResWriteAt(int fd, long offset, const void *buff, long size)
{
	return fd >= 0 && lseek(fd, offset, SEEK_SET) == offset && write(fd, buff, size) == size;
}

static void PutLE(uchar *p, ulong value, int bytes)
{
	for (; bytes > 0; bytes--, value >>= 8)
		*p++ = value;
}

//	---------------------------------------------------------
//		OPENING
//	---------------------------------------------------------
//
//	ResAddPath() adds a directory to the search path.

void ResAddPath(const char *path)
{
	char *p;

	if (numResPaths == MAX_RESPATHS || strlen(path) > MAX_PATHLEN / 2 ||
		(p = (char *)malloc(strlen(path) + 1)) == NULL)
		{
		DebugStr("ResAddPath: can't add path");
		return;
		}
	strcpy(p, path);
	resPath[numResPaths++] = p;
}

int ResOpenOnPath(const char *name, int flags)
{
	char full[MAX_PATHLEN];
	const char *dir;
	int fd, i;
	size_t len;

	fd = open(name, flags);
	for (i = 0; fd < 0 && i < numResPaths; i++)
		{
		dir = resPath[i];
		len = strlen(dir);
		if (len + strlen(name) + 2 > sizeof(full))
			continue;
		strcpy(full, dir);
		if (len > 0 && dir[len - 1] != '/' && dir[len - 1] != ':')
			strcat(full, "/");
		strcat(full, name);
		fd = open(full, flags);
		}
	return(fd);
}

//	ReadDir() makes the resources in a file known.
//
//	Returns: 0, or -2 bad format, -3 no memory

static int ReadDir(short filenum)
{
	ResFile *prf = &resFile[filenum];
	ResDirEntry entry;
	ResDesc *prd;
	uchar header[RES_HEADER_SIZE], dirHeader[RES_DIRHEADER_SIZE], *pdir, *p;
	long dirOffset, offset, i, n;

	if (!ResReadAt(prf->fd, 0, header, sizeof(header)) ||
		memcmp(header, resFileSignature, sizeof(resFileSignature)) != 0)
		return(-2);
	dirOffset = port_le32(header + RES_DIROFFSET_POS);
	if (!ResReadAt(prf->fd, dirOffset, dirHeader, sizeof(dirHeader)))
		return(-2);
	n = port_le16(dirHeader);
	offset = port_le32(dirHeader + 2);

	pdir = (uchar *)ResMalloc(n * RES_DIRENTRY_SIZE + 1);
	if (pdir == NULL)
		return(-3);
	if (!ResReadAt(prf->fd, dirOffset + RES_DIRHEADER_SIZE, pdir, n * RES_DIRENTRY_SIZE))
		{
		DisposePtr((Ptr)pdir);
		return(-2);
		}

	prf->dataOffset = offset;
	if (prf->edit)
		{
		prf->numAllocDir = (n + DEFAULT_RES_GROWDIRENTRIES) & ~(DEFAULT_RES_GROWDIRENTRIES - 1L);
		prf->pdir = (ResDirEntry *)ResMalloc(prf->numAllocDir * sizeof(ResDirEntry));
		if (prf->pdir == NULL)
			{
			DisposePtr((Ptr)pdir);
			return(-3);
			}
		prf->numEntries = n;
		}

	for (i = 0, p = pdir; i < n; i++, p += RES_DIRENTRY_SIZE)
		{
		entry.id = port_le16(p);
		entry.size = port_le24(p + 2);
		entry.flags = p[5];
		entry.csize = port_le24(p + 6);
		entry.type = p[9];
		if (prf->edit)
			{
			prf->pdir[i] = entry;
			if (entry.id == 0)
				prf->needsPack = TRUE;
			}

//	A resource in a new file replaces one with the same id in another file

		if (entry.id >= ID_MIN)
			{
			ResExtendDesc(entry.id);
			if (ResInUse(entry.id))
				ResDelete(entry.id);
			prd = RESDESC(entry.id);
			prd->offset = offset;
			prd->size = entry.size;
			prd->csize = entry.csize;
			prd->filenum = filenum;
			prd->flags = entry.flags;
			prd->type = entry.type;
			}
		offset = RES_OFFSET_ALIGN(offset + entry.csize);
		}
	prf->currDataOffset = offset;

//	Load the ones that want to be loaded right away

	for (i = 0, p = pdir; i < n; i++, p += RES_DIRENTRY_SIZE)
		if ((p[5] & RDF_LOADONOPEN) && port_le16(p) >= ID_MIN)
			ResGet(port_le16(p));

	DisposePtr((Ptr)pdir);
	return(0);
}

//	---------------------------------------------------------
//
//	ResOpenResFile() opens a resource file.
//
//	Returns: file number, or -1 can't open, -2 bad format, -3 no memory

short ResOpenResFile(const char *name, ResOpenMode mode, bool auxinfo)
{
	ResFile *prf;
	short filenum;
	int err;
	bool create = (mode == ROM_CREATE);

	for (filenum = 0; filenum <= MAX_RESFILENUM; filenum++)
		if (resFile[filenum].fd < 0)
			break;
	if (filenum > MAX_RESFILENUM)
		{
		DebugStr("ResOpenResFile: too many files open");
		return(-1);
		}

	prf = &resFile[filenum];
	LG_memset(prf, 0, sizeof(*prf));
	prf->edit = (mode != ROM_READ);
	prf->fd = create ? -1 : ResOpenOnPath(name, prf->edit ? O_RDWR : O_RDONLY);
	if (prf->fd < 0 && mode == ROM_EDITCREATE)
		create = TRUE;
	if (create)
		prf->fd = open(name, O_RDWR | O_CREAT | O_TRUNC, 0666);
	if (prf->fd < 0)
		return(-1);

	if (!create)
		{
		err = ReadDir(filenum);
		if (err < 0)
			{
			prf->edit = FALSE;			// leave the file as it was
			ResCloseFile(filenum);
			return(err);
			}
		}
	else
		{
		uchar header[RES_HEADER_SIZE];

		LG_memset(header, 0, sizeof(header));
		LG_memcpy(header, resFileSignature, sizeof(resFileSignature));
		header[RES_COMMENT_POS] = 26;
		prf->pdir = (ResDirEntry *)ResMalloc(DEFAULT_RES_GROWDIRENTRIES * sizeof(ResDirEntry));
		if (prf->pdir == NULL || !ResWriteAt(prf->fd, 0, header, sizeof(header)))
			{
			err = prf->pdir == NULL ? -3 : -1;
			prf->edit = FALSE;
			ResCloseFile(filenum);
			return(err);
			}
		prf->numAllocDir = DEFAULT_RES_GROWDIRENTRIES;
		prf->dataOffset = prf->currDataOffset = RES_HEADER_SIZE;
		}
	return(filenum);
}

//	---------------------------------------------------------
//		CLOSING
//	---------------------------------------------------------

static bool WriteDir(ResFile *prf)
{
	uchar *buff, *p;
	uchar offset[4];
	ResDirEntry *pe;
	long i, size;
	bool ok;

	size = RES_DIRHEADER_SIZE + prf->numEntries * RES_DIRENTRY_SIZE;
	buff = (uchar *)ResMalloc(size);
	if (buff == NULL)
		return FALSE;
	PutLE(buff, prf->numEntries, 2);
	PutLE(buff + 2, prf->dataOffset, 4);
	p = buff + RES_DIRHEADER_SIZE;
	for (i = 0, pe = prf->pdir; i < prf->numEntries; i++, pe++, p += RES_DIRENTRY_SIZE)
		{
		PutLE(p, pe->id, 2);
		PutLE(p + 2, pe->size, 3);
		p[5] = pe->flags;
		PutLE(p + 6, pe->csize, 3);
		p[9] = pe->type;
		}
	PutLE(offset, prf->currDataOffset, 4);
	ok = ResWriteAt(prf->fd, prf->currDataOffset, buff, size) &&
		ResWriteAt(prf->fd, RES_DIROFFSET_POS, offset, sizeof(offset));
	DisposePtr((Ptr)buff);
	return ok;
}

//	ResCloseFile() writes the directory if the file was open for writing,
//	forgets all resources in the file, and closes it.

void ResCloseFile(short filenum)
{
	ResFile *prf;
	long id;

	if (filenum < 0 || filenum > MAX_RESFILENUM || resFile[filenum].fd < 0)
		{
		DebugStr("ResCloseFile: file isn't open");
		return;
		}
	prf = &resFile[filenum];

	if (prf->edit)
		{
		if (prf->needsPack)
			ResPack(filenum);
		if (!WriteDir(prf))
			DebugStr("ResCloseFile: can't write directory");
		}

	for (id = ID_MIN; id <= resDescMax; id++)
		if (ResInUse(id) && ResFilenum(id) == filenum)
			ResDelete(id);

	if (prf->pdir != NULL)
		DisposePtr((Ptr)prf->pdir);
	prf->pdir = NULL;
	close(prf->fd);
	prf->fd = -1;
}
