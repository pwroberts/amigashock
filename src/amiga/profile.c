/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include <exec/memory.h>
#include <proto/exec.h>
#include "profile.h"

#define SAMPLES 20000

unsigned long *profile_next, *profile_end, profile_old;
static unsigned long *samples;
static unsigned long *vector;
extern void profile_stub(void);
extern unsigned long profile_vbr(void);
extern char first[] __asm__("_start");

/* Instead of the level 3 interrupt. The interrupted address is 2 bytes above the stack pointer. */
asm("	.text\n"
    "	.even\n"
    "	.globl _profile_stub\n"
    "_profile_stub:\n"
    "	move.l %a0,-(%sp)\n"
    "	btst #5,0xdff01f\n"                /* the vertical blank, not the blitter or copper */
    "	jeq 1f\n"
    "	move.l _profile_next,%a0\n"
    "	cmp.l _profile_end,%a0\n"
    "	jcc 1f\n"
    "	move.l 6(%sp),(%a0)+\n"
    "	move.l %a0,_profile_next\n"
    "1:	move.l (%sp)+,%a0\n"
    "	move.l _profile_old,-(%sp)\n"
    "	rts\n"
    "	.globl _profile_vbr\n"             /* for Supervisor() */
    "_profile_vbr:\n"
    "	.short 0x4e7a,0x0801\n"            /* movec vbr,d0 */
    "	rte\n");

int profile_start(void)
{
   samples = AllocMem(SAMPLES * 4, MEMF_ANY);
   if (samples == NULL)
      return 0;
   profile_next = samples;
   profile_end = samples + SAMPLES;
   vector = (unsigned long *)(Supervisor((unsigned long (*)())profile_vbr) + 0x6c);
   Disable();
   profile_old = *vector;
   *vector = (unsigned long)profile_stub;
   CacheClearU();
   Enable();
   return 1;
}

int profile_stop(const char *path)
{
   FILE *f;

   if (samples == NULL)
      return 0;
   Disable();
   *vector = profile_old;
   CacheClearU();
   Enable();
   f = fopen(path, "wb");
   if (f != NULL) {
      for (unsigned long *p = samples; p < profile_next; p++) {
         unsigned long at = *p - (unsigned long)first;

         fwrite(&at, 4, 1, f);
      }
      fclose(f);
   }
   FreeMem(samples, SAMPLES * 4);
   samples = NULL;
   return f != NULL;
}
