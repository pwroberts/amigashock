/* SPDX-License-Identifier: GPL-3.0-or-later */
/* See loops.h. */
#include <stddef.h>
#include "loops.h"

#ifndef __amigaos__
void op_loop(struct op_loop *l)
{
   for (int i = 0; i < l->n; i++) {
      int m = 0;

      l->phase += l->step;
      if (l->in != NULL)
         m = l->in[i];
      else if (l->shift != 0)
         m = (l->coarse ? l->now * 2 : l->now + l->before) >> l->shift;
      l->before = l->now;
      l->out[i] = l->now = l->loud[l->shape[((l->phase >> 22) + m) & 1023]];
      if (l->add != NULL)
         l->add[i] += l->now;
   }
}

void filter_loop(struct filter_loop *l)
{
   for (int i = 0; i < l->n; i++) {
      const short *f = l->rows[l->part >> 12];
      int sum = 0;

      for (int t = 0; t < l->taps; t++)
         sum += l->in[t] * f[t];
      sum >>= 10;                          /* 16 times as big */
      l->slow += (sum - l->slow) >> 7;     /* takes off what is below 30 Hz */
      *l->out++ = sum - l->slow;
      l->part += l->step;
      l->in += l->part >> 16;
      l->part &= 65535;
   }
}
#endif
