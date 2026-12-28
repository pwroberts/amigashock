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
//		Res.H		Resource Manager header file
//		Rex E. Bradford (REX)
/*
* $Header: n:/project/lib/src/res/rcs/res.h 1.9 1994/06/16 11:56:34 rex Exp $
* $Log: res.h $
 * Revision 1.9  1994/06/16  11:56:34  rex
 * Got rid of RDF_NODROP
 * 
 * Revision 1.8  1994/05/26  13:54:27  rex
 * Added prototype ResInstallPager()
 * 
 * Revision 1.7  1994/03/09  19:31:48  jak
 * Res\RefExtractInBlocks transfers a variable/length
 * block of data in each pass.  The user/defined function
 * returns the amount that should be passed in NEXT time.
 * 
 * Revision 1.6  1994/02/17  11:25:02  rex
 * Massive overhaul, moved some private stuff out to res_.h
 * 
 * Revision 1.5  1993/09/01  16:02:10  rex
 * Added prototype for ResExtractRefTable().
 * 
 * Revision 1.4  1993/05/13  10:38:44  rex
 * Added prototype for ResUnmake()
 * 
 * Revision 1.3  1993/05/13  10:30:56  rex
 * Added Extract routines and macros
 * 
 * Revision 1.2  1993/03/08  10:06:12  rex
 * Changed resource directory entry format (reduced from 12 to 10 bytes)
 * 
 * Revision 1.1  1993/03/04  18:47:58  rex
 * Initial revision
 * 
 * Revision 1.6  1993/03/02  18:42:21  rex
 * Major revision, new system
 * 
*/

#ifndef __RES_H
#define __RES_H

#include "lg.h"

#ifndef __TYPES_H
#include "lg_types.h"
#endif

#ifndef __RESTYPES_H
#include "restypes.h"
#endif

//	---------------------------------------------------------
//		ID AND REF DEFINITIONS AND MACROS
//	---------------------------------------------------------

//	Id's refer to resources, Ref's refer to items in compound resources

typedef ushort Id;			// ID of a resource
typedef ulong Ref;			// high word is ID, low word is index
typedef ushort RefIndex;	// index part of ref

//	Here's how you get parts of a ref, or make a ref

#define REFID(ref) ((ref)>>16)									// get id from ref
#define REFINDEX(ref) ((ref)&0xFFFF)						// get index from ref
#define MKREF(id,index) ((((long)id)<<16)|(index))	// make ref

#define ID_NULL 0			// null resource id
#define ID_HEAD 1			// holds head ptr for LRU chain
#define ID_TAIL 2			// holds tail ptr for LRU chain
#define ID_MIN 3			// id's from 3 and up are valid

//	---------------------------------------------------------
//		ACCESS TO RESOURCES (ID'S)  (resacc.c)
//	---------------------------------------------------------

void *ResLock(Id id);								// lock resource & get ptr
void *ResLockHi(Id id);							// same as ResLock
void ResUnlock(Id id);								// unlock resource
void *ResGet(Id id);								// get ptr to resource (dangerous!)
void *ResExtract(Id id, void *buffer);		// extract resource into buffer
void ResDrop(Id id);								// drop resource from immediate use
void ResDelete(Id id);								// delete resource forever

//	------------------------------------------------------------
//		ACCESS TO ITEMS IN COMPOUND RESOURCES (REF'S)  (refacc.c)
//	------------------------------------------------------------

//	Each compound resource starts with a Ref Table

//	In memory everything is in the machine's own byte order, and each item is
//	laid out like the C structure for its type.

#pragma pack(push, 2)		// as in the file, and as on any 68k
typedef struct {
	RefIndex numRefs;									// # items in compound resource
	long offset[1];										// offset to each item (numRefs + 1 of them)
} RefTable;
#pragma pack(pop)

void *RefLock(Ref ref);								// lock compound res, get ptr to item
#define RefUnlock(ref) ResUnlock(REFID(ref))	// unlock compound res item
void *RefGet(Ref ref);									// get ptr to item in comp. res (dangerous!)

RefTable *ResReadRefTable(Id id);									// alloc & read ref table
#define ResFreeRefTable(prt) DisposePtr((Ptr)(prt))		// free ref table
int ResExtractRefTable(Id id, RefTable *prt, long size); 		// extract reftable
void *RefExtract(RefTable *prt, Ref ref, void *buff);			// extract ref (prt may be NULL)

#define RefIndexValid(prt,index) ((index) < (prt)->numRefs)
#define RefSize(prt,index) (prt->offset[(index)+1]-prt->offset[index])

int ResNumRefs(Id id);		// number of refs in a resource (reads it if necessary), -1 if not compound

#define REFTABLESIZE(numrefs) (sizeof(RefIndex) + (((numrefs)+1) * sizeof(long)))
#define REFPTR(prt,index) (((uchar *) prt) + prt->offset[index])

//	-----------------------------------------------------------
//		IN-MEMORY RESOURCE DESCRIPTORS, AND INFORMATION ROUTINES
//	-----------------------------------------------------------

//	Each resource id gets one of these resource descriptors

typedef struct
{
	void		*ptr;			// ptr to resource in memory, NULL if only on disk
	long		offset;		// offset in file, RES_OFFSET_PENDING if not written yet, 0 if no such resource
	long		size;			// size in bytes, not compressed, as in the file (see ResSize())
	long		csize;		// size in bytes in the file
	Id			next, prev;	// LRU chain, for resources that are in memory and not locked
	short		filenum;		// file number
	uchar		lock;			// lock count
	uchar		flags;		// misc flags (RDF_XXX, see below)
	uchar		type;			// resource type (RTYPE_XXX, see restypes.h)
} ResDesc;

#define RESDESC(id) (&gResDesc[id])				// convert id to resource desc ptr
#define RESDESC_ID(prd) ((prd)-gResDesc)		// convert resdesc ptr to id

#define RDF_LZW				0x01		// if 1, LZW compressed
#define RDF_COMPOUND			0x02		// if 1, compound resource
#define RDF_RESERVED			0x04		// reserved
#define RDF_LOADONOPEN		0x08		// if 1, load block when open file

#define RES_MAXLOCK 255				// max locks on a resource

extern ResDesc *gResDesc;			// ptr to big array of ResDesc's
extern Id resDescMax;				// max id in res desc

//	Information about resources

#define ResInUse(id) ((id) <= resDescMax && gResDesc[id].offset != 0)
#define ResPtr(id) (gResDesc[id].ptr)
long ResSize(Id id);								// size in memory
#define ResLocked(id) (gResDesc[id].lock)
#define ResType(id) (gResDesc[id].type)
#define ResFilenum(id) (gResDesc[id].filenum)
#define ResFlags(id) (gResDesc[id].flags)
#define ResCompressed(id) (gResDesc[id].flags & RDF_LZW)
#define ResIsCompound(id) (gResDesc[id].flags & RDF_COMPOUND)

//	------------------------------------------------------------
//		RESOURCE MANAGER GENERAL ROUTINES  (res.c)
//	------------------------------------------------------------

void ResInit();						// init Res, allocate initial ResDesc[]
void ResTerm();						// term Res, closes all files

//	------------------------------------------------------------
//		RESOURCE FILE ACCESS (resfile.c)
//	------------------------------------------------------------

typedef enum
{
	ROM_READ,			// open for reading only
	ROM_EDIT,			// open for editing (r/w) only
	ROM_EDITCREATE,	// open for editing, create if not found
	ROM_CREATE			// open for creation (deletes existing)
} ResOpenMode;

void ResAddPath(const char *path);	// add search path for resfiles, tried in order after the plain name
int ResOpenOnPath(const char *name, int flags);	// open() for any file on that path
short ResOpenResFile(const char *name, ResOpenMode mode, bool auxinfo);
												// open res file, returns filenum, or -1 can't open, -2 bad format, -3 no memory
void ResCloseFile(short filenum);	// close res file, forgetting its resources

#define ResOpenFile(name) ResOpenResFile(name, ROM_READ, FALSE)
#define ResEditFile(name,creat) ResOpenResFile(name, \
	(creat) ? ROM_EDITCREATE : ROM_EDIT, TRUE)
#define ResCreateFile(name) ResOpenResFile(name, ROM_CREATE, TRUE)

#define MAX_RESFILENUM 31			// maximum file number

//	---------------------------------------------------------
//		RESOURCE MEMORY MANAGMENT ROUTINES  (res.c)
//	---------------------------------------------------------

//	Resources that aren't locked stay in memory until ResMalloc() finds none left.
//	Then the least recently used ones go.  Other big allocations can do the same
//	by calling ResPage().

void *ResMalloc(long size);		// allocate, dropping resources if need be; free with DisposePtr()
long ResPage(long size);			// drop at least size bytes of resources; returns how many were dropped

//	----------------------------------------------------------
//		PUBLIC INTERFACE FOR CREATORS OF RESOURCES
//	----------------------------------------------------------

//	----------------------------------------------------------
//		RESOURCE MAKING  (resmake.c)
//	----------------------------------------------------------

void ResMake(Id id, void *ptr, long size, uchar type, short filenum,
	uchar flags);										// make resource from data block (which isn't copied)
void ResMakeCompound(Id id, uchar type, short filenum,
	uchar flags);										// make empty compound resource
void ResAddRef(Ref ref, void *pitem, long itemSize);	// add item to compound
void ResUnmake(Id id);											// unmake a resource

//	--------------------------------------------------------
//		RESOURCE FILE BUILDING  (resbuild.c)
//	--------------------------------------------------------

void ResSetComment(int filenum, const char *comment);	// set comment
int ResWrite(Id id);						// write resource to file; returns bytes written, or -1
void ResKill(Id id);						// delete resource & remove from file
long ResPack(int filenum);				// remove empty entries (closing the file does this too)

#endif
