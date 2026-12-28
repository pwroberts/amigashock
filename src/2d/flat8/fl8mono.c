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
/*
 * $Source: n:/project/lib/src/2d/RCS/fl8mono.c $
 * $Revision: 1.3 $
 * $Author: kaboom $
 * $Date: 1993/10/19 09:50:39 $
 * 
 * Routines for drawing monochrome bitmaps into a flat 8 canvas.
 *
 * This file is part of the 2d library.
 *
 * $Log: fl8mono.c $
 * Revision 1.3  1993/10/19  09:50:39  kaboom
 * Replaced #include <grd.h" with new headers split from grd.h.
 * 
 * Revision 1.2  1993/10/08  01:15:23  kaboom
 * Changed quotes in #include liness to angle brackets for Watcom problem.
 * 
 * Revision 1.1  1993/02/16  14:15:56  kaboom
 * Initial revision
 * 
 ********************************************************************
 * Log from old flat8.c:
 *
 * Revision 1.5  1992/12/11  13:13:33  kaboom
 * Fixed bug in transparent case of flat8_mono_ubitmap -- destination
 * pointer wasn't getting incremented on transparent pixels.
 */

#include "bit.h"
#include "bitmap.h"
#include "cnvdat.h"
#include "flat8.h"
#include "clip.h"
#include "ctxmac.h"
#include "fill.h"
#include "chr.h"
#include "str.h"

void flat8_mono_ubitmap (grs_bitmap *bm, short x, short y)
{
   short w, h;                /* working width and height */
   int bit;                   /* bit from 0-7 in source byte */
   uchar *p_row;              /* pointer to current row of bitmap */
   uchar *p_src;              /* pointer to source byte */
   uchar *p_dst;

   h = bm->h;
   p_row = bm->bits;
   p_dst = grd_bm.bits + y*grd_bm.row + x;

   if (bm->flags & BMF_TRANS)
   {
      /* by up to 8 pixels, nearly always letters */
      uchar color = grd_gc.fcolor;
      int align = bm->align;

      for (; h > 0; h--, p_row += bm->row, p_dst += grd_bm.row)
      {
         uchar *d = p_dst;

         p_src = p_row;
         for (w = bm->w; w > 0; w -= 8, d += 8)
         {
            uint bits = *p_src++ << align;

            if (align + w > 8)
               bits |= *p_src >> (8 - align);
            if (w < 8)
               bits &= 0xff00 >> w;
            bits &= 0xff;
            for (uchar *q = d; bits != 0; q++, bits = (bits << 1) & 0xff)
               if (bits & 0x80)
                  *q = color;
         }
      }
   }
   else
   {
      /* opaque bitmap; draw 1's as fcolor, 0's as bcolor. */
      while (h-- > 0)
      {
         bit = bm->align;
         p_src = p_row;
         w = bm->w;

         while (w-- > 0)
         {
            if (*p_src & bitmask[bit])
               *p_dst++ = grd_gc.fcolor;
            else
               *p_dst++ = grd_gc.bcolor;
            if (++bit > 7)
            {
               bit = 0;
               p_src++;
            }
         }
         p_dst += grd_bm.row-bm->w;
         p_row += bm->row;
      }
   }
}

/* Draws what 8 strings around (x, y) would, in the current color: a shadow for a string
   there, which has to be drawn on top. Letters are widened by a pixel on all sides, so each
   is drawn once instead of 8 times. FALSE if it isn't possible, with nothing drawn. */
bool flat8_shadow_string (char *s, short x0, short y0)
{
   grs_font *f = (grs_font *)gr_get_font();
   uchar *chars = (uchar *)f + f->buf, color = grd_gc.fcolor;
   short *offsets = f->off_tab;
   short w, h, x = x0, y = y0;
   uchar c;

   if (grd_bm.type != BMT_FLAT8 || f->id == 0xcccc || f->h > 30 || grd_gc.fill_type != FILL_NORM)
      return FALSE;
   gr_string_size(s, &w, &h);
   if (x0 - 1 < grd_clip.left || y0 - 1 < grd_clip.top || x0 + w + 1 >= grd_clip.right || y0 + h + 1 >= grd_clip.bot)
      return FALSE;
   for (char *p = s; (c = (uchar)*p) != 0; p++)
      if (c >= f->min && c <= f->max && offsets[c - f->min + 1] - offsets[c - f->min] > 16)
         return FALSE;

   for (; (c = (uchar)*s) != 0; s++)
   {
      int offset, align;
      uchar *src, *dst;
      uint32_t above = 0, here = 0, mask;

      if (c == '\n' || c == CHAR_SOFTCR)
      {
         x = x0;
         y += f->h;
         continue;
      }
      if (c > f->max || c < f->min || c == CHAR_SOFTSP)
         continue;
      offset = offsets[c - f->min];
      w = offsets[c - f->min + 1] - offset;
      align = offset & 7;
      src = chars + (offset >> 3);
      dst = grd_bm.bits + (y - 1) * grd_bm.row + x - 1;
      mask = w == 0 ? 0 : ~0UL << (32 - w);
      for (int row = 0; row < f->h + 2; row++, src += f->w, dst += grd_bm.row)
      {
         uint32_t below = 0, bits;

         if (row < f->h)
         {
            below = (uint32_t)src[0] << 24;
            if (align + w > 8)
               below |= (uint32_t)src[1] << 16;
            if (align + w > 16)
               below |= (uint32_t)src[2] << 8;
            below = (below << align) & mask;
            below |= below >> 1 | below >> 2;
         }
         bits = above | here | below;
         above = here;
         here = below;
         for (uchar *q = dst; bits != 0; q++, bits = (bits << 1) & 0xffffffffUL)
            if (bits & 0x80000000UL)
               *q = color;
      }
      x += w;
   }
   return TRUE;
}
