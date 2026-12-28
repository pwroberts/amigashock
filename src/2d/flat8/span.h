/* SPDX-License-Identifier: GPL-3.0-or-later
   Based on the Mac source, Copyright (C) 2015-2018 Night Dive Studios, LLC. */
/* The inner loops of the lit texture mappers: 68020 assembly on the Amiga, and otherwise
   C with exactly the same results.

   For each pixel: the texel at ((v's integer << wlog) + u's integer) & mask, through the
   shade table of the light's integer. */

#ifndef FL8_SPAN_H
#define FL8_SPAN_H

typedef struct {
   long u, v, i;           /* the order matters to the assembly */
   long scratch[2];
   long n;                 /* pixels, more than 0 */
   ulong mask, vmask;
   uchar *bits, *ltab, *dest;
   long du, dv, di, row;
} fl8_span;

#if defined(__mc68000__)

/* a row from left to right, a column downwards, and a column with a single u */
void fl8_span_row(fl8_span *s) __asm__("fl8_span_row");
void fl8_span_col(fl8_span *s) __asm__("fl8_span_col");
void fl8_span_col_1d(fl8_span *s) __asm__("fl8_span_col_1d");

#if !defined(__mc68060__)
/* All scans of a surface. The order matters to the assembly. */
typedef struct {
   ulong mask, vmask;      /* of a column: only the first, for the row's number too */
   uchar *bits, *ltab;
   long row, wlog;
   uchar *base;            /* of a floor: its first row. Of a wall: the first pixel of its first column */
   long delta;             /* from the left end of the scan to the right one */
   struct fl8_info *info;  /* really a grs_tmap_loop_info */
   long ffff, minus1;
   long i, du, dv, di, u, v;
} fl8_scan;

/* TRUE: the ends were the wrong way around */
long fl8_scan_floor(const fl8_scan *s) __asm__("fl8_scan_floor");
long fl8_scan_wall_1d(const fl8_scan *s) __asm__("fl8_scan_wall_1d");
#endif

/* along a line of equal depth: a row that steps a row (of row_ bytes) aside when y's fraction
   overflows, or a column that steps to the right when x's does. scratch is that fraction and what
   it grows by, both in the upper half. */
void fl8_span_per_row(fl8_span *s) __asm__("fl8_span_per_row");
void fl8_span_per_col(fl8_span *s) __asm__("fl8_span_per_col");
#define FL8_SPAN_PER(loop, u_, v_, i_, n_, du_, dv_, di_, bits_, ltab_, dest_, row_, vshift_, mask_, frac_, slope_) do { \
      fl8_span s_; int wlog_ = 16 - (vshift_); \
      s_.u = (u_); s_.v = (long)((ulong)(v_) << wlog_); s_.i = (long)((ulong)(i_) ^ 0x800000UL); \
      s_.scratch[0] = (long)((ulong)(frac_) << 16); s_.scratch[1] = (long)((ulong)(slope_) << 16); \
      s_.n = (n_); s_.mask = (mask_); s_.vmask = (0xffff0000UL << wlog_); \
      s_.bits = (uchar *)(bits_); s_.ltab = (uchar *)(ltab_) + 0x8000; s_.dest = (uchar *)(dest_); \
      s_.du = (du_); s_.dv = (long)((ulong)(dv_) << wlog_); s_.di = (di_); s_.row = (row_); \
      loop(&s_); \
   } while (0)

/* v is shifted so that its integer is already multiplied by the width. The light's top
   bit is flipped, because the assembly has a signed 16-bit index into the shade table. */
#define FL8_SPAN(loop, u_, v_, i_, n_, du_, dv_, di_, bits_, ltab_, dest_, row_, wlog_, mask_) do { \
      fl8_span s_; \
      s_.u = (u_); s_.v = (long)((ulong)(v_) << (wlog_)); s_.i = (long)((ulong)(i_) ^ 0x800000UL); \
      s_.n = (n_); s_.mask = (mask_); s_.vmask = (0xffff0000UL << (wlog_)); \
      s_.bits = (uchar *)(bits_); s_.ltab = (uchar *)(ltab_) + 0x8000; s_.dest = (uchar *)(dest_); \
      s_.du = (du_); s_.dv = (long)((ulong)(dv_) << (wlog_)); s_.di = (di_); s_.row = (row_); \
      loop(&s_); \
   } while (0)

#else

#define fl8_span_row 0
#define fl8_span_col 1
#define fl8_span_col_1d 2
#define FL8_SPAN(loop, u_, v_, i_, n_, du_, dv_, di_, bits_, ltab_, dest_, row_, wlog_, mask_) do { \
      long su_ = loop == 2 ? 0 : (u_), sv_ = (v_), si_ = (i_); \
      uchar *sd_ = (uchar *)(dest_); \
      for (int sn_ = (n_); sn_ > 0; sn_--) { \
         *sd_ = (ltab_)[(bits_)[((fix_fint(sv_) << (wlog_)) + fix_fint(su_)) & (mask_)] + fix_light(si_)]; \
         sd_ += loop == 0 ? 1 : (row_); \
         su_ += loop == 2 ? 0 : (du_); sv_ += (dv_); si_ += (di_); \
      } \
   } while (0)

#endif

#endif
