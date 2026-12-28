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
// A screen that is just memory.  Whoever shows it (the Amiga display code, or a
// test) says where it is, and picks up the palette.

#ifndef __MEMDEV_H
#define __MEMDEV_H

// Where the screen is, and bytes per row.  Call this before gr_set_mode() and
// gr_alloc_screen().
void gr_set_memory_screen(uchar *base, int row);

// The hardware palette: 256 times red, green, blue.  Set grd_memory_pal_changed
// to FALSE after showing it.
extern uchar grd_memory_pal[3*256];
extern bool grd_memory_pal_changed;

extern int grd_memory_row;

extern void (**mem_device_table[])();

#endif
