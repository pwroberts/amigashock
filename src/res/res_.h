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
//		RES_.H	Resource System internal header file

#ifndef __RES__H
#define __RES__H

#include "res.h"

//	Resource-file disk format:  header, data, dir.  All numbers are little-endian.
//
//	Header, 128 bytes:
//		char signature[16]	"LG Res File v2\r\n"
//		char comment[96]		user comment, terminated with '\z'
//		uchar reserved[12]
//		long dirOffset			file offset of directory
//	Directory header, 6 bytes:
//		ushort numEntries
//		long dataOffset		file offset of the first resource; each next one
//									starts at the next multiple of 4 after the previous
//	Directory entry, 10 bytes:
//		ushort id				0 if deleted
//		long size: 24			uncompressed size
//		uchar flags				RDF_XXX
//		long csize: 24			size in the file
//		uchar type				RTYPE_XXX
//
//	A compound resource starts with its ref table.  LZW compression leaves the
//	ref table alone and starts after it.

#define RES_HEADER_SIZE 128
#define RES_COMMENT_POS 16
#define RES_COMMENT_SIZE 96
#define RES_DIROFFSET_POS 124
#define RES_DIRHEADER_SIZE 6
#define RES_DIRENTRY_SIZE 10

#define RES_OFFSET_ALIGN(offset) (((offset)+3)&~3L)

#define RES_OFFSET_PENDING 1	// offset of resource not yet written

typedef struct {
	Id		id;
	uchar	flags;
	uchar	type;
	long	size;
	long	csize;
} ResDirEntry;

typedef struct {
	int			fd;					// file descriptor, -1 if not open
	bool			edit;					// open for writing?
	bool			needsPack;			// has deleted entries?
	long			numEntries;			// the rest is for files open for writing only
	long			numAllocDir;
	long			dataOffset;
	long			currDataOffset;	// where the next resource goes
	ResDirEntry	*pdir;
} ResFile;

extern ResFile resFile[MAX_RESFILENUM+1];

#define DEFAULT_RES_GROWDIRENTRIES 128		// must be power of 2

bool ResReadAt(int fd, long offset, void *buff, long size);			// resfile.c
bool ResWriteAt(int fd, long offset, const void *buff, long size);
void ResEraseIfInFile(Id id);													// resbuild.c

//	Checking id's and ref's

bool ResCheckId(Id id);				// returns TRUE if id ok, else FALSE + warns

//	Resource loading (resload.c)

void *ResLoadResource(Id id);					// load if it isn't in memory; doesn't touch the LRU chain
bool ResRetrieve(Id id, void *buffer);		// read into buffer of ResSize() bytes

//	Converting from PC layout (resconv.c)

typedef struct {
	long		extra;		// how much bigger an item gets
	void		(*func)(uchar *dest, const uchar *src, long size, long shift);
								// Converts one item of `size' bytes.  dest may be src if `extra' is 0.
								// Offsets from the start of the resource must go up by `shift'.
} ResConverter;

const ResConverter *ResGetConverter(uchar type);
void ResConvertRefTable(RefTable *prt, long extra);

//	Grow descriptor table (res.c)

void ResGrowResDescTable(Id id);

#define ResExtendDesc(id) do {if ((id) > resDescMax) ResGrowResDescTable(id);} while (0)

//	LRU chain link management

void ResRemoveFromLRU(ResDesc *prd);
void ResAddToTail(ResDesc *prd);
#define ResMoveToTail(prd) do {ResRemoveFromLRU(prd); ResAddToTail(prd);} while (0)

#endif
