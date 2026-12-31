/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The two loops that take nearly all of the time: loops.s has them for the Amiga, and loops.c for the rest, with the same
   results to the last bit. */
#ifndef LOOPS_H
#define LOOPS_H

struct op_loop {
   unsigned phase, step;         /* a turn is 2^32; phase is changed */
   const unsigned short *shape;  /* wave[] and level[] of fm.c */
   const short *loud;
   const short *in;              /* what bends the phase, or NULL */
   short *out;
   int *add;                     /* out goes here too, or NULL */
   int now, before;              /* the last two, for the feedback; changed */
   short shift;                  /* 9 - feedback, or 0 for none; then in is NULL */
   short coarse;                 /* the feedback is of the last one only */
   int n;                        /* > 0 */
};
void op_loop(struct op_loop *l);

struct filter_loop {
   const short *in;              /* where the filter starts for the first one; changed */
   const short *const *rows;     /* the filter: 16 sets of taps */
   int *out;                     /* changed */
   unsigned part, step;          /* 65536ths of a sample; part, below 65536, is changed */
   int taps;                     /* even, up to 72 */
   int slow;                     /* changed */
   int n;                        /* > 0 */
};
void filter_loop(struct filter_loop *l);

#endif
