/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Speeds of this Amiga: a loop of additions, and reading and writing fast and chip RAM.
   To compare an emulator with real machines. */

#include <stdio.h>
#include <string.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <devices/timer.h>
#include <graphics/gfxbase.h>
#include <graphics/modeid.h>
#include <intuition/screens.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <proto/timer.h>
#include "../../src/amiga/c2p.h"
#include "c2p_old.h"

struct Device *TimerBase;

static unsigned long eclock(void)
{
   struct EClockVal v;

   ReadEClock(&v);
   return v.ev_lo;
}

#define LOOP(text, body, n, start) do { \
      unsigned long t0, t1, hz; long k = (n) - 1; void *a = (start); \
      struct EClockVal v; \
      Forbid(); \
      t0 = eclock(); \
      asm volatile("1:	" body "	subq.l #1,%0\n	jne 1b" : "+d" (k), "+a" (a) : : "d0", "d1", "cc", "memory"); \
      t1 = eclock(); \
      Permit(); \
      hz = ReadEClock(&v); \
      printf("%-42s %7lu ns per loop\n", text, (unsigned long)((unsigned long long)(t1 - t0) * 1000000000ULL / hz / (n))); \
   } while (0)

#define N 4096
#define R4(x) x x x x

/* The game's conversion to bitplanes, this version's and the one before: the whole screen new
   each time, and nothing new. CacheControl: 0x100 data cache, 0x1000 its burst mode, 1 and 0x10
   for the instruction cache. */
#define SCREEN 64000

static void convert(const char *when)
{
   static unsigned char *pixels, *last, *chip, *before;
   unsigned char *planes[8];
   struct EClockVal v;

   if (chip == NULL) {
      pixels = AllocMem(SCREEN, MEMF_ANY);
      last = AllocMem(C2P_LAST, MEMF_ANY | MEMF_CLEAR);
      before = AllocMem(SCREEN, MEMF_ANY);
      chip = AllocMem(SCREEN, MEMF_CHIP);
   }
   if (pixels == NULL || last == NULL || before == NULL || chip == NULL)
      return;
   for (int i = 0; i < 8; i++)
      planes[i] = chip + 8000 * i;
   printf("%s, caches %lx\n", when, (unsigned long)CacheControl(0, 0));
   for (int new = 1; new >= 0; new--) {
      unsigned long t0, t1, t2, hz;

      for (int i = 0; i < SCREEN; i++)
         pixels[i] = i * 37 >> 3;
      for (int i = 0; i < SCREEN; i++)
         last[i] = before[i] = new ? ~pixels[i] : pixels[i];
      for (int i = SCREEN; i < C2P_LAST; i++)
         last[i] = 0;
      Forbid();
      t0 = eclock();
      c2p(pixels, chip, last);
      t1 = eclock();
      c2p_8(pixels, 320, planes, 40, 320, 200, (uint32_t *)before);
      t2 = eclock();
      Permit();
      hz = ReadEClock(&v);
      printf("   screen to bitplanes, %s new: %lu us, version 0.2: %lu us\n", new ? "all" : "nothing",
             (unsigned long)((unsigned long long)(t1 - t0) * 1000000 / hz),
             (unsigned long)((unsigned long long)(t2 - t1) * 1000000 / hz));
   }
}

/* The CD32 has a chip for this conversion, Akiko: 8 longs of pixels in, 8 longs of planes out.
   Everything new, compared with what the game's conversion makes of it. If the data cache gets
   in the way, it is wrong with the cache and right without. */
static void akiko(BOOL cache)
{
   volatile ULONG *port = (ULONG *)0xb80038;
   unsigned char *pixels, *chip, *right;
   unsigned long t0, t1, hz;
   struct EClockVal v;
   ULONG was;

   if (*(volatile UWORD *)0xb80002 != 0xcafe) {
      printf("No Akiko\n");
      return;
   }
   pixels = AllocMem(SCREEN, MEMF_ANY);
   right = AllocMem(SCREEN, MEMF_ANY);
   chip = AllocMem(SCREEN, MEMF_CHIP);
   if (pixels != NULL && right != NULL && chip != NULL) {
      const ULONG *from = (ULONG *)pixels;
      unsigned char *to = chip, *end = chip + 8000;

      for (int i = 0; i < SCREEN; i++)
         pixels[i] = i * 37 >> 3;
      c2p(pixels, right, NULL);
      was = CacheControl(cache ? CACRF_EnableD : 0, CACRF_EnableD);
      Forbid();
      t0 = eclock();
      asm volatile("1:	" R4("move.l (%0)+,(%3)\n	") R4("move.l (%0)+,(%3)\n	")
                   "move.l (%3),(%1)\n	move.l (%3),8000(%1)\n	move.l (%3),16000(%1)\n	move.l (%3),24000(%1)\n"
                   "	lea 32000(%1),%%a0\n"
                   "	move.l (%3),(%%a0)\n	move.l (%3),8000(%%a0)\n	move.l (%3),16000(%%a0)\n	move.l (%3),24000(%%a0)\n"
                   "	addq.l #4,%1\n	cmp.l %2,%1\n	jne 1b"
                   : "+a" (from), "+a" (to) : "d" (end), "a" (port) : "a0", "cc", "memory");
      t1 = eclock();
      Permit();
      CacheControl(was, CACRF_EnableD);
      hz = ReadEClock(&v);
      printf("   by Akiko, data cache %s: %lu us, %s\n", cache ? "on" : "off", (unsigned long)((unsigned long long)(t1 - t0) * 1000000 / hz),
             memcmp(chip, right, SCREEN) == 0 ? "right" : "wrong");
   }
   if (pixels != NULL)
      FreeMem(pixels, SCREEN);
   if (right != NULL)
      FreeMem(right, SCREEN);
   if (chip != NULL)
      FreeMem(chip, SCREEN);
}

/* As in the game: several frames in which everything is new, then some in which nothing is. By the
   processor, then by Akiko if it works, with the same planes in the end. */
static void frames(void)
{
   unsigned char *pixels = AllocMem(SCREEN, MEMF_ANY), *right = AllocMem(SCREEN, MEMF_ANY);
   unsigned char *last = AllocMem(C2P_LAST, MEMF_ANY), *chip = AllocMem(SCREEN, MEMF_CHIP);
   struct EClockVal v;

   if (pixels != NULL && right != NULL && last != NULL && chip != NULL)
      for (int by = 0; by < 2; by++) {
         BOOL same = TRUE;

         memset(chip, 0, SCREEN);
         memset(last, 0, C2P_LAST);
         if (by == 1 && !c2p_find_akiko(chip, TRUE)) {
            printf("Akiko isn't used\n");
            break;
         }
         for (int new = 1; new >= 0; new--) {
            unsigned long t = 0;

            for (int f = 0; f < 21; f++) {
               unsigned long t0;

               if (new)
                  for (int i = 0; i < SCREEN; i++)
                     pixels[i] = (i * 37 >> 3) + 5 * f + 1;
               t0 = eclock();
               c2p(pixels, chip, last);
               t += eclock() - t0;
               if (f % 5 == 0 || !new) {
                  c2p_8(pixels, 320, (unsigned char *[8]){right, right + 8000, right + 16000, right + 24000, right + 32000,
                                     right + 40000, right + 48000, right + 56000}, 40, 320, 200, NULL);
                  if (memcmp(chip, right, SCREEN) != 0)
                     same = FALSE;
               }
            }
            printf("   21 frames, %s new, by %s: %lu us each%s\n", new ? "all" : "nothing", by ? "Akiko" : "the processor",
                   (unsigned long)((unsigned long long)t * 1000000 / ReadEClock(&v) / 21), same ? "" : ", WRONG");
         }
      }
   if (pixels != NULL)
      FreeMem(pixels, SCREEN);
   if (right != NULL)
      FreeMem(right, SCREEN);
   if (last != NULL)
      FreeMem(last, C2P_LAST);
   if (chip != NULL)
      FreeMem(chip, SCREEN);
}

/* The candidates for the whole screen, all new, without looking for differences. Kalms' routine with the
   blitter: the processor does three of the five passes, and the blitter the rest while the game goes on. */
void blit_init(long w asm("d0"), long h asm("d1"), long x asm("d2"), long y asm("d3"), long row asm("d4"),
               long plane asm("d5")) asm("_c2p1x1_8_c3b1_030_init");
void blit_start(const void *pixels asm("a0"), void *planes asm("a1"), void *chip asm("a2")) asm("_c2p1x1_8_c3b1_030");
void blit_wait(void) asm("_c2p1x1_8_c3b1_030_waitblit");

static unsigned long us(unsigned long ticks)
{
   struct EClockVal v;

   return (unsigned long long)ticks * 1000000 / ReadEClock(&v);
}

static void candidates(const char *when)
{
   unsigned char *pixels = AllocMem(SCREEN + 4, MEMF_ANY), *right = AllocMem(SCREEN, MEMF_ANY);
   unsigned char *last = AllocMem(C2P_LAST, MEMF_ANY), *chip = AllocMem(SCREEN, MEMF_CHIP | MEMF_CLEAR);
   unsigned char *between = AllocMem(SCREEN, MEMF_CHIP);

   printf("%s\n", when);
   if (pixels != NULL && right != NULL && last != NULL && chip != NULL && between != NULL) {
      BOOL found = c2p_find_akiko(chip, FALSE);
      unsigned long cpu, akiko;

      c2p_times(&cpu, &akiko);
      printf("   the game would use %s (8 lines: processor %lu us, Akiko %lu us)\n", found ? "Akiko" : "the processor",
             us(cpu), us(akiko));
      for (int i = 0; i < SCREEN; i++)
         pixels[i] = (i * 37 >> 3) ^ i >> 7;
      c2p_8(pixels, 320, (unsigned char *[8]){right, right + 8000, right + 16000, right + 24000, right + 32000,
                         right + 40000, right + 48000, right + 56000}, 40, 320, 200, NULL);
      for (int how = 0; how < 3; how++) {
         static const char *const name[] = {"processor", "Akiko", "processor and blitter"};
         unsigned long mine = ~0UL, all = ~0UL;

         c2p_use_akiko(how == 1);
         if (how == 1 && !c2p_use_akiko(TRUE))
            continue;
         memset(chip, 0, SCREEN);
         if (how == 2)
            blit_init(320, 200, 0, 0, 40, 8000);
         for (int i = 0; i < 10; i++) {
            unsigned long t0, t1, t2;

            WaitTOF();
            t0 = eclock();
            if (how == 2) {
               blit_start(pixels, chip, between);
               t1 = eclock();
               blit_wait();
            } else {
               c2p(pixels, chip, NULL);
               t1 = eclock();
            }
            t2 = eclock();
            mine = t1 - t0 < mine ? t1 - t0 : mine;
            all = t2 - t0 < all ? t2 - t0 : all;
         }
         printf("   whole screen, %-22s %6lu us", name[how], us(mine));
         if (how == 2)
            printf(", ready after %lu us", us(all));
         printf("%s\n", memcmp(chip, right, SCREEN) == 0 ? "" : ", WRONG");
      }
      /* As while turning in the window: 256 x 112 pixels change. */
      for (int how = 0; how < 2; how++) {
         unsigned long t = 0;

         c2p_use_akiko(how == 1);
         if (how == 1 && !c2p_use_akiko(TRUE))
            continue;
         memset(last, 255, C2P_LAST);
         memset(last + SCREEN, 0, C2P_LAST - SCREEN);
         c2p(pixels, chip, last);
         for (int f = 0; f < 21; f++) {
            unsigned long t0;

            for (int y = 24; y < 136; y++)
               for (int x = 32; x < 288; x++)
                  pixels[320 * y + x] += 5;
            t0 = eclock();
            c2p(pixels, chip, last);
            t += eclock() - t0;
         }
         c2p_8(pixels, 320, (unsigned char *[8]){right, right + 8000, right + 16000, right + 24000, right + 32000,
                            right + 40000, right + 48000, right + 56000}, 40, 320, 200, NULL);
         printf("   21 frames, window, %-20s %6lu us each%s\n", how ? "Akiko" : "processor", us(t / 21),
                memcmp(chip, right, SCREEN) == 0 ? "" : ", WRONG");
      }
      c2p_use_akiko(found);
   }
   if (pixels != NULL)
      FreeMem(pixels, SCREEN + 4);
   if (right != NULL)
      FreeMem(right, SCREEN);
   if (last != NULL)
      FreeMem(last, C2P_LAST);
   if (chip != NULL)
      FreeMem(chip, SCREEN);
   if (between != NULL)
      FreeMem(between, SCREEN);
}

/* The conversion while the chipset reads the game's kind of screen from the same RAM: as the
   user has it, maybe with doubled lines, and at 15 kHz. */
static void screens(BOOL only)
{
   static const char *const name[] = {"the game's screen", "a 15 kHz screen"};

   for (int tv = 0; tv < 2; tv++) {
      ULONG mode = LORES_KEY | (tv ? NTSC_MONITOR_ID : 0);
      struct Screen *s = OpenScreenTags(NULL, SA_Width, 320, SA_Height, 200, SA_Depth, 8, SA_DisplayID, mode,
                                        SA_Type, CUSTOMSCREEN, SA_Quiet, TRUE, TAG_DONE);

      if (s == NULL) {
         printf("No screen in %s mode\n", tv ? "15 kHz" : "the game's");
         continue;
      }
      WaitTOF();
      WaitTOF();
      printf("Showing %s, mode %lx\n", name[tv], (unsigned long)GetVPModeID(&s->ViewPort));
      if (only)
         candidates("As it is");
      else
         convert("As it is");
      CloseScreen(s);
   }
}

int main(int argc, char **argv)
{
   static struct timerequest timer;

   setvbuf(stdout, NULL, _IONBF, 0);
   char *fast = AllocMem(N * 16 + 64, MEMF_FAST), *chip = AllocMem(N * 16 + 64, MEMF_CHIP);
   unsigned char flags;

   if (OpenDevice((STRPTR)TIMERNAME, UNIT_MICROHZ, &timer.tr_node, 0) != 0)
      return 20;
   TimerBase = timer.tr_node.io_Device;
   printf("Kickstart %d, CPU flags %x, program at %p, fast %p, chip %p\n",
          SysBase->LibNode.lib_Version, SysBase->AttnFlags, (void *)main, fast, chip);
   LOOP("empty", "", 20000, chip);
   LOOP("16 add.l d0,d1", R4(R4("add.l %%d0,%%d1\n")), 20000, chip);
   LOOP("16 lsr.l #8,d1", R4(R4("lsr.l #8,%%d1\n")), 20000, chip);
   LOOP("muls.l", "muls.l %%d0,%%d1\n", 20000, chip);
   LOOP("divu.l", "moveq #7,%%d0\n	move.l %0,%%d1\n	divu.l %%d0,%%d1\n", 20000, chip);
   if (fast != NULL) {
      LOOP("4 longs read, fast RAM", R4("move.l (%1)+,%%d1\n"), N, fast);
      LOOP("4 longs written, fast RAM", R4("move.l %%d1,(%1)+\n"), N, fast);
      LOOP("4 bytes read, fast RAM", R4("move.b (%1)+,%%d1\n"), N, fast);
      LOOP("4 bytes written, fast RAM", R4("move.b %%d1,(%1)+\n"), N, fast);
   }
   LOOP("4 longs read, chip RAM", R4("move.l (%1)+,%%d1\n"), N, chip);
   LOOP("4 longs written, chip RAM", R4("move.l %%d1,(%1)+\n"), N, chip);
   LOOP("256 add.l, too long for the cache", R4(R4(R4(R4("add.l %%d0,%%d1\n")))), 2000, chip);
   if (argc > 1) {                     /* only the conversions */
      candidates("Workbench showing");
      screens(TRUE);
      goto end;
   }
   convert("As it is");
   if ((SysBase->AttnFlags & (AFF_68030 | AFF_68040)) == AFF_68030) {
      ULONG was = CacheControl(0, 0), burst = CACRF_IBE | CACRF_DBE;

      for (int on = 1; on >= 0; on--) {
         CacheControl(on ? burst : 0, burst);
         convert(on ? "With burst" : "Without burst");
         if (fast != NULL) {
            LOOP("4 longs read, fast RAM", R4("move.l (%1)+,%%d1\n"), N, fast);
            LOOP("256 add.l, too long for the cache", R4(R4(R4(R4("add.l %%d0,%%d1\n")))), 2000, chip);
         }
      }
      CacheControl(was, burst);
   }
   akiko(TRUE);
   akiko(FALSE);
   frames();
   candidates("All ways, Workbench showing");
   screens(FALSE);
   (void)flags;
end:
   if (fast != NULL)
      FreeMem(fast, N * 16 + 64);
   FreeMem(chip, N * 16 + 64);
   CloseDevice(&timer.tr_node);
   return 0;
}
