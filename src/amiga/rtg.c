/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <cybergraphx/cybergraphics.h>
#include <exec/execbase.h>
#include <exec/memory.h>
#include <graphics/gfxbase.h>
#include <graphics/modeid.h>
#include <intuition/intuition.h>
#include <proto/cybergraphics.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <stdio.h>
#include <string.h>
#include "display.h"
#include "rtg.h"

struct Library *CyberGfxBase;

static struct Screen *screen;
static struct ScreenBuffer *buffer[2];  /* both or none */
static struct RastPort port[2];
static struct MsgPort *safe;            /* where a buffer's message arrives once it is no longer on the monitor */
static int hidden;                      /* which one isn't on the monitor */
static bool waiting;                    /* for that message */
static int silent;                      /* how often in a row it didn't come */
static long late;                       /* and how often ever */
static uint32_t swapped;
static int scale, left, top, depth;
static uint8_t *scaled;                 /* the picture at that size, or NULL if it is 1 */
static const uint8_t *shown;            /* what rtg_show got last */

static bool checking;
static long checked, wrong;

bool rtg_there(void)
{
   bool running;

   if (CyberGfxBase != NULL)
      return true;
   Forbid();
   running = FindName(&SysBase->LibList, (STRPTR)"rtg.library") != NULL        /* Picasso96 */
             || FindName(&SysBase->LibList, (STRPTR)"cybergraphics.library") != NULL;
   Permit();
   if (running)
      CyberGfxBase = OpenLibrary((STRPTR)"cybergraphics.library", 40);
   return CyberGfxBase != NULL;
}

bool rtg_workbench(void)
{
   struct Screen *s = LockPubScreen((STRPTR)"Workbench");
   bool card;

   if (s == NULL)
      return false;
   card = GetCyberMapAttr(s->RastPort.BitMap, CYBRMATTR_ISCYBERGFX) != 0;
   UnlockPubScreen(NULL, s);
   return card;
}

/* The mode that the picture, enlarged by a whole number, fills best. The smallest of those, as it is the least work. One
   with 8 bits, if there is any, because there a new palette costs nothing. */
static ULONG choose_mode(int width)
{
   ULONG id = INVALID_ID, best = INVALID_ID;
   long best_fill = 0, best_size = 0;
   bool best_8 = false;

   while ((id = NextDisplayInfo(id)) != INVALID_ID) {
      long w, h, bits, times, fill;
      bool better;

      if (!IsCyberModeID(id) || ModeNotAvailable(id) != 0)
         continue;
      w = GetCyberIDAttr(CYBRIDATTR_WIDTH, id);
      h = GetCyberIDAttr(CYBRIDATTR_HEIGHT, id);
      bits = GetCyberIDAttr(CYBRIDATTR_DEPTH, id);
      times = w / DISPLAY_W < h / DISPLAY_H ? w / DISPLAY_W : h / DISPLAY_H;
      if ((width != 0 && w != width) || times < 1 || bits < 8 || w > 4096 || h > 4096)
         continue;
      fill = times * times * (DISPLAY_W * DISPLAY_H / 100) * 1000 / (w * h / 100);
      if ((bits == 8) != best_8)
         better = bits == 8;
      else if (fill != best_fill)
         better = fill > best_fill;
      else
         better = w * h < best_size;
      if (better || best == INVALID_ID) {
         best = id;
         best_8 = bits == 8;
         best_fill = fill;
         best_size = w * h;
         scale = times;
         left = (w - times * DISPLAY_W) / 2;
         top = (h - times * DISPLAY_H) / 2;
         depth = bits;
      }
   }
   return best;
}

static void open_buffers(void)
{
   safe = CreateMsgPort();
   if (safe == NULL)
      return;
   buffer[0] = AllocScreenBuffer(screen, NULL, SB_SCREEN_BITMAP);
   buffer[1] = AllocScreenBuffer(screen, NULL, SB_COPY_BITMAP);
   if (buffer[0] == NULL || buffer[1] == NULL) {
      for (int i = 0; i < 2; i++) {
         if (buffer[i] != NULL)
            FreeScreenBuffer(screen, buffer[i]);
         buffer[i] = NULL;
      }
      return;
   }
   for (int i = 0; i < 2; i++) {
      buffer[i]->sb_DBufInfo->dbi_SafeMessage.mn_ReplyPort = safe;
      port[i].BitMap = buffer[i]->sb_BitMap;
   }
   hidden = 1;
}

struct Screen *rtg_open(int width)
{
   ULONG mode = choose_mode(width);

   if (mode == INVALID_ID)
      return NULL;
   if (scale > 1) {
      scaled = AllocMem(scale * scale * DISPLAY_W * DISPLAY_H, MEMF_ANY);
      if (scaled == NULL)
         return NULL;
   }
   screen = OpenScreenTags(NULL, SA_DisplayID, mode, SA_Width, scale * DISPLAY_W + 2 * left,
                           SA_Height, scale * DISPLAY_H + 2 * top, SA_Depth, depth, SA_Type, CUSTOMSCREEN,
                           SA_Quiet, TRUE, SA_ShowTitle, FALSE, SA_Draggable, FALSE, TAG_DONE);
   if (screen == NULL) {
      rtg_close();
      return NULL;
   }
   for (int i = 0; i < 2; i++) {
      InitRastPort(&port[i]);
      port[i].BitMap = screen->RastPort.BitMap;
   }
   open_buffers();
   return screen;
}

/* Until the buffer that was shown before is off the monitor. A driver that never says so is asked only a few
   times; then it is two frames of the chipset, as if they were the card's. */
static void wait_safe(void)
{
   uint32_t most = silent < 5 ? 100 : 34;

   if (!waiting)
      return;
   while (GetMsg(safe) == NULL)
      if (display_time() - swapped >= most) {
         silent++;
         late++;
         waiting = false;
         return;
      }
   silent = 0;
   waiting = false;
}

static bool swap(void)
{
   for (int i = 0; i < 10; i++) {
      while (GetMsg(safe) != NULL)
         ;                                /* late ones */
      if (ChangeScreenBuffer(screen, buffer[hidden])) {
         swapped = display_time();
         hidden = 1 - hidden;
         waiting = true;
         return true;
      }
      WaitTOF();
   }
   return false;
}

void rtg_close(void)
{
   if (buffer[0] != NULL) {
      wait_safe();
      if (hidden == 0) {                  /* it has to close with the bitmap that it was opened with */
         swap();
         wait_safe();
      }
      for (int i = 0; i < 2; i++) {
         FreeScreenBuffer(screen, buffer[i]);
         buffer[i] = NULL;
      }
   }
   if (screen != NULL)
      CloseScreen(screen);
   if (safe != NULL) {
      while (GetMsg(safe) != NULL)
         ;
      DeleteMsgPort(safe);
   }
   if (scaled != NULL)
      FreeMem(scaled, scale * scale * DISPLAY_W * DISPLAY_H);
   if (CyberGfxBase != NULL)
      CloseLibrary(CyberGfxBase);
   screen = NULL;
   safe = NULL;
   scaled = NULL;
   shown = NULL;
   CyberGfxBase = NULL;
   hidden = 0;
   waiting = false;
   silent = 0;
}

static void enlarge(const uint8_t *from)
{
   uint8_t *to = scaled;
   int row = scale * DISPLAY_W;

   for (int y = 0; y < DISPLAY_H; y++) {
      uint8_t *first = to;

      if (scale == 2) {
         uint16_t *two = (uint16_t *)to;

         for (int x = 0; x < DISPLAY_W; x++)
            *two++ = *from++ * 0x0101;
         to += row;
      } else
         for (int x = 0; x < DISPLAY_W; x++, from++)
            for (int i = 0; i < scale; i++)
               *to++ = *from;
      for (int i = 1; i < scale; i++, to += row)
         memcpy(to, first, row);
   }
}

void rtg_read(uint8_t *pixels)
{
   struct RastPort *rp = &port[buffer[0] != NULL ? 1 - hidden : 0];

   for (int y = 0; y < DISPLAY_H; y++)
      for (int x = 0; x < DISPLAY_W; x++)
         pixels[y * DISPLAY_W + x] = ReadPixel(rp, left + x * scale, top + y * scale);
}

static void check(const uint8_t *pixels)
{
   uint8_t *is = AllocMem(DISPLAY_W * DISPLAY_H, MEMF_ANY);

   checked++;
   if (is == NULL)
      return;
   rtg_read(is);
   if (memcmp(is, pixels, DISPLAY_W * DISPLAY_H) != 0)
      wrong++;
   FreeMem(is, DISPLAY_W * DISPLAY_H);
}

void rtg_show(const uint8_t *pixels)
{
   struct RastPort *rp = &port[buffer[0] != NULL ? hidden : 0];

   shown = pixels;
   if (scaled != NULL)
      enlarge(pixels);
   wait_safe();
   WritePixelArray((APTR)(scaled != NULL ? scaled : pixels), 0, 0, scale * DISPLAY_W, rp, left, top,
                   scale * DISPLAY_W, scale * DISPLAY_H, RECTFMT_LUT8);
   if (buffer[0] != NULL)
      swap();
   if (checking && depth == 8)
      check(pixels);
}

void rtg_palette_changed(void)
{
   if (depth > 8 && shown != NULL)
      rtg_show(shown);
}

void rtg_check(bool on)
{
   checking = on;
   if (on)
      checked = wrong = 0;
   else
      printf("graphics card: mode %08lx, %d x %d, %d bits, picture times %d, %d pictures in its memory, "
             "no message that one is free %ld times. "
             "%ld checked, %ld wrong\n", GetVPModeID(&screen->ViewPort), screen->Width, screen->Height, depth, scale,
             buffer[0] != NULL ? 2 : 1, late, checked, wrong);
}
