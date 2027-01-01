/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The game's picture on an Amiga screen, in 256 colours: AGA here, a graphics card (RTG) in rtg.c.

   The screen belongs to the operating system, so the game can be started from
   Workbench and left again. Only the bitplanes are written directly. */

#include <exec/memory.h>
#include <devices/timer.h>
#include <graphics/copper.h>
#include <graphics/gfxbase.h>
#include <graphics/modeid.h>
#include <graphics/monitor.h>
#include <intuition/intuition.h>
#include <intuition/pointerclass.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <proto/timer.h>
#include <stdio.h>
#include "c2p.h"
#include "display.h"
#include "rtg.h"

static struct Screen *screen;
static struct Window *window;
static struct BitMap bitmap[2];
static uint8_t *planes[2];              /* one after the other */
static struct ScreenBuffer *buffer[2];  /* both, or none if there is only the first picture */
static int hidden;                      /* which one is not on the monitor */
static ULONG swapped;                   /* the frame in which that changed */
static Object *no_pointer;
static struct BitMap *no_picture;
static uint8_t *last[2];                /* what the pictures are, or NULL */
static bool card;                       /* the screen is a graphics card's, and none of the above is used but the window */
struct Device *TimerBase;
static struct timerequest timer;

/* Whether the Workbench's screen has doubled lines (31 kHz). Its mode often names no monitor: then
   it is on the default one, and that can be a doubled one too (mode promotion). */
static bool workbench_doubled(void)
{
   struct Screen *s = LockPubScreen((STRPTR)"Workbench");
   struct MonitorSpec *m;
   bool doubled;

   if (s == NULL)
      return false;
   m = OpenMonitor(NULL, GetVPModeID(&s->ViewPort));
   UnlockPubScreen(NULL, s);
   doubled = m != NULL && m->total_colorclocks < 180;       /* 226 or 227 at 15 kHz */
   if (m != NULL)
      CloseMonitor(m);
   return doubled;
}

static ULONG choose_mode(bool tv, bool pal)
{
   ULONG mode;

   if (!tv && workbench_doubled())
      mode = pal ? DBLPAL_MONITOR_ID : DBLNTSC_MONITOR_ID;
   else
      mode = pal ? PAL_MONITOR_ID : NTSC_MONITOR_ID;
   if (ModeNotAvailable(mode | LORES_KEY) == 0)
      return mode | LORES_KEY;
   mode = GfxBase->DisplayFlags & PAL ? PAL_MONITOR_ID : NTSC_MONITOR_ID;
   return tv && ModeNotAvailable(mode | LORES_KEY) == 0 ? mode | LORES_KEY : LORES_KEY;
}

/* A second picture, unless chip RAM is short. Fast RAM doesn't matter: with 4 MB, the game leaves most of the chip RAM
   free, and with only one picture a slow processor shows each one unfinished for several frames. */
static void open_second(void)
{
   if (AvailMem(MEMF_CHIP) < 400000)
      return;
   planes[1] = AllocMem(8 * C2P_PLANE, MEMF_CHIP | MEMF_CLEAR);
   last[1] = AllocMem(C2P_LAST, MEMF_ANY | MEMF_CLEAR);
   if (planes[1] == NULL || last[1] == NULL)
      return;
   InitBitMap(&bitmap[1], 8, DISPLAY_W, DISPLAY_H);
   for (int i = 0; i < 8; i++)
      bitmap[1].Planes[i] = planes[1] + i * C2P_PLANE;
   /* Not SB_SCREEN_BITMAP: that always fails for a screen with a bitmap of our own. */
   buffer[0] = AllocScreenBuffer(screen, &bitmap[0], 0);
   buffer[1] = AllocScreenBuffer(screen, &bitmap[1], 0);
   if (buffer[0] != NULL && buffer[1] != NULL)
      hidden = 1;
}

/* The screen's window. The system's pointer shows nothing in it. words: how wide that pointer is, in 16 pixels. */
static bool open_window(int words)
{
   window = OpenWindowTags(NULL, WA_CustomScreen, (ULONG)screen, WA_Left, 0, WA_Top, 0,
                           WA_Width, screen->Width, WA_Height, screen->Height, WA_Borderless, TRUE,
                           WA_Backdrop, TRUE, WA_Activate, TRUE, WA_RMBTrap, TRUE, WA_NoCareRefresh, TRUE,
                           WA_ReportMouse, TRUE,
                           TAG_DONE);
   no_picture = AllocBitMap(16 * words, 1, 2, BMF_CLEAR | BMF_DISPLAYABLE, NULL);
   if (no_picture != NULL)
      no_pointer = NewObject(NULL, (STRPTR)POINTERCLASS, POINTERA_BitMap, (ULONG)no_picture, POINTERA_WordWidth, words,
                             POINTERA_XResolution, POINTERXRESN_LORES, TAG_DONE);
   if (window == NULL || no_pointer == NULL)
      return false;
   SetWindowPointer(window, WA_Pointer, (ULONG)no_pointer, TAG_DONE);
   return true;
}

const char *display_open(bool tv, bool pal, int akiko, int rtg, int rtg_width)
{
   bool aga;

   if (GfxBase->LibNode.lib_Version < 39)
      return "Kickstart 3.0 or higher is needed";
   /* SetPatch does this, but it isn't always there (CD32, bare boot disk). */
   SetChipRev(SETCHIPREV_BEST);
   aga = (GfxBase->ChipRevBits0 & GFXF_AA_LISA) != 0;

   if (OpenDevice((STRPTR)TIMERNAME, UNIT_MICROHZ, &timer.tr_node, 0) == 0)
      TimerBase = timer.tr_node.io_Device;

   /* Without AGA, a graphics card is the only way, whatever the Workbench is on. */
   if (rtg != 0 && rtg_there() && (rtg == 2 || !aga || rtg_workbench())) {
      screen = rtg_open(rtg_width);
      if (screen != NULL) {
         card = true;
         if (open_window(1))
            return NULL;
         display_close();
         return "can't open a window";
      }
      if (!aga) {
         display_close();
         return "the graphics card has no screen mode of 320 x 200 or more that works";
      }
   }
   if (!aga) {
      display_close();
      return "the AGA chipset or a graphics card (Picasso96 or CyberGraphX) is needed";
   }

   InitBitMap(&bitmap[0], 8, DISPLAY_W, DISPLAY_H);
   planes[0] = AllocMem(8 * C2P_PLANE, MEMF_CHIP | MEMF_CLEAR);
   for (int i = 0; i < 8; i++)
      bitmap[0].Planes[i] = planes[0] + i * C2P_PLANE;
   if (planes[0] == NULL) {
      display_close();
      return "not enough chip RAM for the screen";
   }
   if (akiko != 0)
      c2p_find_akiko(planes[0], akiko == 2);
   screen = OpenScreenTags(NULL, SA_BitMap, (ULONG)&bitmap[0], SA_Width, DISPLAY_W, SA_Height, DISPLAY_H, SA_Depth, 8,
                           SA_DisplayID, choose_mode(tv, pal), SA_Type, CUSTOMSCREEN, SA_Quiet, TRUE,
                           SA_ShowTitle, FALSE, SA_Draggable, FALSE, TAG_DONE);
   if (screen == NULL) {
      display_close();
      return "can't open a screen in 256 colours";
   }
   /* The pointer is as wide as the game's own (pointer.c), as all sprites have to be read in the same way. */
   if (!open_window(4)) {
      display_close();
      return "can't open a window";
   }
   /* The new screen is all 0 too. Without the memory, everything is converted each time. */
   last[0] = AllocMem(C2P_LAST, MEMF_ANY | MEMF_CLEAR);
   if (last[0] != NULL)
      open_second();
   return NULL;
}

void display_close(void)
{
   /* Everything has to close with the picture that it was opened with. */
   if (buffer[0] != NULL && buffer[1] != NULL && hidden == 0) {
      WaitTOF();
      while (!ChangeScreenBuffer(screen, buffer[0]))
         WaitTOF();
      WaitTOF();
      WaitTOF();
   }
   if (window != NULL) {
      ClearPointer(window);
      CloseWindow(window);
   }
   rtg_close();
   if (screen != NULL && !card) {
      for (int i = 0; i < 2; i++) {
         if (buffer[i] != NULL)
            FreeScreenBuffer(screen, buffer[i]);
         buffer[i] = NULL;
      }
      CloseScreen(screen);
   }
   hidden = 0;
   for (int i = 0; i < 2; i++) {
      if (planes[i] != NULL)
         FreeMem(planes[i], 8 * C2P_PLANE);
      if (last[i] != NULL)
         FreeMem(last[i], C2P_LAST);
      planes[i] = last[i] = NULL;
   }
   if (no_pointer != NULL)
      DisposeObject(no_pointer);
   if (no_picture != NULL)
      FreeBitMap(no_picture);
   if (TimerBase != NULL)
      CloseDevice(&timer.tr_node);
   window = NULL;
   screen = NULL;
   no_pointer = NULL;
   no_picture = NULL;
   TimerBase = NULL;
   card = false;
}

bool display_card(void)
{
   return card;
}

struct Window *display_window(void)
{
   return window;
}

void display_pointer(void *object)
{
   SetWindowPointer(window, WA_Pointer, (ULONG)(object != NULL ? object : no_pointer), TAG_DONE);
}

int display_sprites(void)
{
   const UWORD *c;

   WaitTOF();
   c = GfxBase->ActiView->LOFCprList->start;
   for (int i = 0; i < 4000 && !(c[0] == 0xffff && c[1] == 0xfffe); i++, c += 2)
      if ((c[0] & 0x1ff) == 0x092)        /* DDFSTRT; sprite n is read at 0x15 + 4n and 0x17 + 4n */
         return c[1] <= 0x18 ? 1 : c[1] >= 0x38 ? 8 : (c[1] - 0x15) / 4;
   return 8;
}

void display_palette(const uint8_t *pal)
{
   static ULONG table[1 + 256 * 3 + 1];

   table[0] = 256UL << 16;
   for (int i = 0; i < 256 * 3; i++)
      table[1 + i] = pal[i] * 0x01010101UL;
   LoadRGB32(&screen->ViewPort, table);
   if (card)
      rtg_palette_changed();
}

/* For the search for lines that flash on a real machine. */
static bool checking;
static long checked, wrong_groups, seen_writing;
static ULONG least_chip, least_fast;    /* free while checking */
static long shown_unfinished;           /* frames of the monitor with a picture that was being converted */

/* The first bitplane that the chipset reads, from its copper list. */
static ULONG shown_plane(void)
{
   const UWORD *c = GfxBase->ActiView->LOFCprList->start;
   ULONG at = 0;

   for (int i = 0; i < 4000 && !(c[0] == 0xffff && c[1] == 0xfffe); i++, c += 2)
      if ((c[0] & 0x1ff) == 0x0e0)
         at = (ULONG)c[1] << 16;
      else if ((c[0] & 0x1ff) == 0x0e2)
         return at | c[1];
   return at;
}

static void check_picture(const uint8_t *pixels, const uint8_t *chip)
{
   uint8_t *right = AllocMem(8 * C2P_PLANE, MEMF_ANY);
   bool was;

   if (right == NULL)
      return;
   was = c2p_use_akiko(false);
   c2p(pixels, right, NULL);
   c2p_use_akiko(was);
   for (int i = 0; i < C2P_PLANE; i += 4)
      for (int p = 0; p < 8; p++)
         if (*(ULONG *)(right + p * C2P_PLANE + i) != *(ULONG *)(chip + p * C2P_PLANE + i)) {
            wrong_groups++;
            break;
         }
   FreeMem(right, 8 * C2P_PLANE);
}

void display_check(bool on)
{
   checking = on;
   if (card) {
      rtg_check(on);
      return;
   }
   if (on)
      checked = wrong_groups = seen_writing = 0, least_chip = least_fast = ~0UL, shown_unfinished = 0;
   else {
      unsigned long cpu, chip;
      bool used = c2p_use_akiko(false);

      c2p_use_akiko(used);
      c2p_times(&cpu, &chip);
      printf("%d pictures in chip RAM, Akiko %s (ticks: processor %lu, Akiko %lu). %ld checked: %ld groups of 32 pixels wrong, %ld converted while shown\n",
             buffer[0] != NULL && buffer[1] != NULL ? 2 : 1, used ? "used" : "not used", cpu, chip, checked, wrong_groups,
             seen_writing);
      printf("least memory free: chip %lu, fast %lu. %ld frames shown unfinished\n", least_chip, least_fast, shown_unfinished);
   }
}

void display_test(int what, int ms, const uint8_t *pixels, const uint8_t *pal)
{
   uint32_t start = display_time();
   uint8_t *unseen = what == 4 && !card ? AllocMem(8 * C2P_PLANE, MEMF_CHIP) : NULL;
   bool was = c2p_use_akiko(what == 2);
   int turns = 0;

   for (; display_time() - start < ms; turns++) {
      WaitTOF();
      if (what == 1 || what == 2) {
         if (card)
            rtg_show(pixels);
         else if (buffer[1] == NULL || buffer[0] == NULL)
            c2p(pixels, planes[0], NULL);
         else {
            WaitTOF();
            c2p(pixels, planes[hidden], NULL);
            CopyMem((APTR)pixels, last[hidden], DISPLAY_W * DISPLAY_H);
            if (ChangeScreenBuffer(screen, buffer[hidden]))
               hidden = 1 - hidden;
            swapped = GfxBase->VBCounter;
         }
      } else if (what == 3)
         display_palette(pal);
      else if (unseen != NULL)
         c2p(pixels, unseen, NULL);
   }
   c2p_use_akiko(was);
   if (unseen != NULL)
      FreeMem(unseen, 8 * C2P_PLANE);
   printf("test %d: %d times\n", what, turns);
}

void display_show(const uint8_t *pixels)
{
   if (card) {
      rtg_show(pixels);
      return;
   }
   if (checking) {
      ULONG chip = AvailMem(MEMF_CHIP), fast = AvailMem(MEMF_FAST);

      least_chip = chip < least_chip ? chip : least_chip;
      least_fast = fast < least_fast ? fast : least_fast;
   }
   if (buffer[1] == NULL || buffer[0] == NULL) {
      ULONG from = GfxBase->VBCounter;

      c2p(pixels, planes[0], last[0]);
      if (checking) {
         checked++;
         shown_unfinished += GfxBase->VBCounter - from;
      }
      return;
   }
   /* The change shows from the next frame on. A picture of the game takes longer than that. */
   if (GfxBase->VBCounter == swapped)
      WaitTOF();
   if (checking && shown_plane() == (ULONG)planes[hidden])
      seen_writing++;
   c2p(pixels, planes[hidden], last[hidden]);
   if (checking) {
      check_picture(pixels, planes[hidden]);
      checked++;
   }
   if (ChangeScreenBuffer(screen, buffer[hidden])) {
      swapped = GfxBase->VBCounter;
      hidden = 1 - hidden;
   }
}

void display_read(uint8_t *pixels, uint8_t *pal)
{
   static ULONG colors[256 * 3];
   struct RastPort *rp = &screen->RastPort, temp = *rp;

   GetRGB32(screen->ViewPort.ColorMap, 0, 256, colors);
   for (int i = 0; i < 256 * 3; i++)
      pal[i] = colors[i] >> 24;
   if (card) {
      rtg_read(pixels);
      return;
   }

   WaitBlit();
   temp.Layer = NULL;
   temp.BitMap = AllocBitMap(DISPLAY_W + 16, 1, 8, 0, NULL);
   if (temp.BitMap == NULL)
      return;
   for (int y = 0; y < DISPLAY_H; y++)
      ReadPixelLine8(rp, 0, y, DISPLAY_W, pixels + y * DISPLAY_W, &temp);
   WaitBlit();
   FreeBitMap(temp.BitMap);
}

uint32_t display_time(void)
{
   static ULONG start;
   struct EClockVal t;
   ULONG rate;

   if (TimerBase == NULL)
      return 0;
   rate = ReadEClock(&t);       /* about 709 kHz */
   if (start == 0)
      start = t.ev_lo;
   return (t.ev_lo - start) / (rate / 1000);
}
