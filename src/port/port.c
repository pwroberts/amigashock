/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "port.h"

void port_swap16(void *p, size_t n)
{
#if PORT_BIG_ENDIAN
   uint16_t *w = (uint16_t *)p;

   for (; n > 0; n--, w++)
      *w = (uint16_t)(*w << 8 | *w >> 8);
#else
   (void)p;
   (void)n;
#endif
}

void port_swap32(void *p, size_t n)
{
#if PORT_BIG_ENDIAN
   uint32_t *l = (uint32_t *)p;

   for (; n > 0; n--, l++)
      *l = port_le32(l);
#else
   (void)p;
   (void)n;
#endif
}

static int mem_error;

Ptr NewPtr(size_t n)
{
   Ptr p = (Ptr)malloc(n);

   mem_error = p == NULL;
   return p;
}

Ptr NewPtrClear(size_t n)
{
   Ptr p = (Ptr)calloc(1, n);

   mem_error = p == NULL;
   return p;
}

int MemError(void)
{
   return mem_error;
}

void DebugStr(const char *msg)
{
   fprintf(stderr, "%s\n", msg);
}

/* What the PC version's compiler came with. */
static uint32_t rand_state = 1;

int port_rand(void)
{
   rand_state = rand_state * 1103515245u + 12345u;
   return rand_state >> 16 & 0x7fff;
}

void port_srand(unsigned int seed)
{
   rand_state = seed;
}
