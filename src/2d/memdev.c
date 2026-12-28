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
// Device driver for a screen in plain memory.  Takes the place of macdev.c.

#include "grnull.h"
#include "grd.h"
#include "cnvdrv.h"
#include "cnvtab.h"
#include "bitmap.h"
#include "fcntab.h"
#include "lintab.h"
#include "mode.h"
#include "lg.h"
#include "valloc.h"
#include "memdev.h"

uchar grd_memory_pal[3*256];
bool grd_memory_pal_changed;
int grd_memory_row;
static uchar *memory_base;

void gr_set_memory_screen(uchar *base, int row)
{
   memory_base = base;
   grd_memory_row = row;
}

static int mem_set_mode(int mode, int clear)
{
   grd_mode_cap.vbase = memory_base;
   grd_valloc_mode = 0;

   grd_canvas_table_list[BMT_DEVICE] = flat8_canvas_table;
   grd_function_table_list[BMT_DEVICE] = (grt_function_table *) flat8_function_table;
   grd_uline_fill_table_list[BMT_DEVICE] = (grt_uline_fill_table *) flat8_uline_fill_table;

   if (clear)
      LG_memset(memory_base, 0, (long)grd_memory_row * grd_mode_info[mode].h);
   return 0;
}

static int mem_state(void *buf, int flags)
{
   return 0;
}

static void mem_set_pal(int start, int n, uchar *pal_data)
{
   if (n > 0) {
      LG_memcpy(grd_memory_pal + 3*start, pal_data, 3*n);
      grd_memory_pal_changed = TRUE;
   }
}

static void mem_get_pal(int start, int n, uchar *pal_data)
{
   if (n > 0)
      LG_memcpy(pal_data, grd_memory_pal + 3*start, 3*n);
}

typedef void (**ptr_type)();

void (**mem_device_table[])() = {
   (ptr_type) gr_null,        // init device
   (ptr_type) gr_null,        // close device
   (ptr_type) mem_set_mode,   // set mode
   (ptr_type) gr_null,        // get mode
   (ptr_type) mem_state,      // set state
   (ptr_type) mem_state,      // get state
   (ptr_type) gr_null,        // wait for horizontal retrace
   (ptr_type) gr_null,        // wait for vertical retrace
   (ptr_type) mem_set_pal,    // set palette
   (ptr_type) mem_get_pal,    // get palette
   (ptr_type) gr_null,        // set width
   (ptr_type) gr_null,        // get width
   (ptr_type) gr_null,        // set focus
   (ptr_type) gr_null,        // get focus
   NULL,                      // canvas table
   NULL                       // span table
};
