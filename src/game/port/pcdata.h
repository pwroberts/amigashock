/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Reads the PC game's own data: byte-packed, little-endian structs. The structs in
   memory are in the machine's order and aligned the way the compiler likes. */
#ifndef PCDATA_H
#define PCDATA_H

#include "schedtyp.h"

/* A struct is described by its fields in order, each with an optional count:
     b  a byte
     s  a short
     i  an int
     e  an enum: a byte on the PC, an int in memory
     p  a pointer: 4 bytes on the PC, which are skipped; NULL in memory
     z  a byte that only exists in memory; 0
     |  where the next struct in a struct starts
     n  a number in a pointer: 4 bytes on the PC
   For example "2si" is two shorts and an int. */

/* Convert `size' bytes' worth of structs at `to'. Returns how much of `from' it took. */
size_t pc_convert(void *to, const void *from, size_t size, const char *fields);

/* The same for a whole resource, which has to have the right size. */
bool pc_resource(Id id, void *to, size_t size, const char *fields);

/* A data file that isn't a resource file, in memory from NewPtr; NULL if there is none. */
uchar *pc_file(const char *name, size_t *size);

/* The other way around, for one that is written to the open file fd. */
bool pc_save_resource(Id id, const void *from, size_t size, const char *fields, int fd);

/* The parts of a saved game. A level's ID is ResIdFromLevel(number). */
bool pc_load_player(void);
bool pc_save_player(int fd);
bool pc_load_level(Id id);
bool pc_save_level(Id id, int fd);
bool pc_load_schedule(Id header, Id events, Schedule *s);
bool pc_save_schedule(Id header, Id events, Schedule *s, int fd);

#endif
