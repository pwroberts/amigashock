/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Compiler and operating system glue for the libraries from the Mac source.
   Included before everything else, from the compiler command line. */

#ifndef PORT_H
#define PORT_H

#include <ctype.h>
#include <fcntl.h>
#include <limits.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* The game's `long' is 32 bits. On a 64-bit Mac (the test build) that needs help.
   Only code that comes after this point is affected, not the system headers. */
#if LONG_MAX > 0x7fffffffL
#define long int
#endif

/* A `long' that sometimes holds a pointer. */
typedef intptr_t longptr;

#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#define PORT_BIG_ENDIAN 1
#else
#define PORT_BIG_ENDIAN 0
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* Reading little-endian PC data, at any alignment. */
static inline uint16_t port_le16(const void *p)
{
   const uint8_t *b = (const uint8_t *)p;
   return (uint16_t)(b[0] | b[1] << 8);
}

static inline uint32_t port_le24(const void *p)
{
   const uint8_t *b = (const uint8_t *)p;
   return b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16;
}

static inline uint32_t port_le32(const void *p)
{
   const uint8_t *b = (const uint8_t *)p;
   return b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
}

/* Four pixels, the leftmost in the top byte, as a value to store with one write. */
static inline uint32_t port_pixels4(uint32_t v)
{
#if PORT_BIG_ENDIAN
   return v;
#else
   return __builtin_bswap32(v);
#endif
}

/* Turn n little-endian values into the machine's own order, in place. */
void port_swap16(void *p, size_t n);
void port_swap32(void *p, size_t n);

#ifndef TRUE
#define TRUE 1
#define FALSE 0
#endif
#ifndef __cplusplus
#define true 1
#define false 0
#endif

/* The same on every machine, and 15 bits as on the PC. */
int port_rand(void);
void port_srand(unsigned int seed);
#undef RAND_MAX
#define RAND_MAX 0x7fff
#define rand port_rand
#define srand port_srand

/* The few Mac toolbox calls that the libraries make. */
typedef char *Ptr;
Ptr NewPtr(size_t n);
Ptr NewPtrClear(size_t n);
int MemError(void);     /* whether the latest NewPtr or NewPtrClear failed */
#define DisposePtr(p) free(p)
#define BlockMove(from, to, n) memmove((to), (from), (n))
#define BlockMoveData(from, to, n) memmove((to), (from), (n))

/* Something is badly wrong: say so. Carries on, like the Mac version. */
void DebugStr(const char *msg);

#ifdef __cplusplus
}
#endif

#endif /* !PORT_H */
