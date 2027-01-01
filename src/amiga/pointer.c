/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The mouse pointer. The operating system's own has three colours, and no more than those.
   Two sprites on top of each other have 15, which may start at any multiple of 16 in the
   palette.

   On a screen with doubled lines (31 kHz) the bitplanes take the time in which the chipset
   would read all sprites but the first. The others then keep the last line they got: they are
   vertical lines from the top to the bottom. So there the pointer is the system's own.

   A graphics card doesn't show these sprites at all. */

#include <graphics/gfxbase.h>
#include <graphics/sprite.h>
#include <graphics/videocontrol.h>
#include <intuition/intuition.h>
#include <intuition/pointerclass.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include "display.h"
#include "pointer.h"

#define FIRST 2         /* sprites 2 and 3; the operating system's pointer is 0 */
#define NOWHERE 400     /* a line below any screen */

static struct ExtSprite *shown[2], *before[2];
static int spot_x, spot_y, at_x, at_y, bank_now;
static volatile bool ready, gone;
static bool have[2];
static bool single;
static Object *own;

static struct ViewPort *port(void)
{
   return &display_window()->WScreen->ViewPort;
}

/* The two sprites for a picture of 4 bitplanes. */
static bool make(struct ExtSprite *pair[2], const uint8_t *pixels, int h)
{
   static uint32_t planes[4][POINTER_H][2];
   struct BitMap bm = {0};

   for (int p = 0; p < 4; p++) {
      bm.Planes[p] = (PLANEPTR)planes[p];
      for (int y = 0; y < h; y++)
         for (int i = 0; i < 2; i++) {
            const uint8_t *from = pixels + y * POINTER_W + i * 32;
            uint32_t bits = 0;

            for (int x = 0; x < 32; x++)
               bits = bits << 1 | (from[x] >> p & 1);
            planes[p][y][i] = bits;
         }
   }
   bm.BytesPerRow = POINTER_W / 8;
   bm.Rows = h;
   bm.Depth = 4;
   pair[0] = AllocSpriteData(&bm, SPRITEA_Width, POINTER_W, SPRITEA_OutputHeight, h, TAG_DONE);
   pair[1] = AllocSpriteData(&bm, SPRITEA_Width, POINTER_W, SPRITEA_OutputHeight, h, SPRITEA_Attached, TRUE, TAG_DONE);
   if (pair[0] == NULL || pair[1] == NULL) {
      for (int i = 0; i < 2; i++)
         if (pair[i] != NULL)
            FreeSpriteData(pair[i]);
      return false;
   }
   if (GfxBase->LibNode.lib_Version < 40) {        /* a known fault of 3.0 */
      pair[1]->es_SimpleSprite.posctldata[1] |= SPRITE_ATTACHED;
      pair[1]->es_SimpleSprite.posctldata[4] |= SPRITE_ATTACHED;
   }
   return true;
}

static void place(void)
{
   int x = at_x - spot_x, y = gone ? NOWHERE : at_y - spot_y;

   MoveSprite(port(), &shown[0]->es_SimpleSprite, x, y);
   MoveSprite(port(), &shown[1]->es_SimpleSprite, x, y);
}

void pointer_move(int x, int y)
{
   at_x = x;
   at_y = y;
   if (ready)
      place();
}

void pointer_away(bool away)
{
   gone = away;
   if (ready)
      place();
}

int pointer_open(void)
{
   static const uint8_t nothing[POINTER_W];

   bank_now = -1;
   if (display_card())
      return 0;                           /* the game draws the pointer, in all its colours */
   single = display_sprites() < 4;
   if (single)
      return 3;
   if (!make(shown, nothing, 1))
      return 0;
   for (int i = 0; i < 2; i++)
      have[i] = GetExtSprite(shown[i], GSTAG_SPRITE_NUM, FIRST + i, TAG_DONE) == FIRST + i;
   if (!have[0] || !have[1]) {
      pointer_close();
      return 0;
   }
   ready = true;
   return 15;
}

void pointer_close(void)
{
   ready = false;
   if (own != NULL) {
      display_pointer(NULL);
      DisposeObject(own);
      own = NULL;
   }
   for (int i = 0; i < 2; i++) {
      if (have[i])
         FreeSprite(FIRST + i);
      have[i] = false;
   }
   if (shown[0] != NULL || before[0] != NULL)
      WaitTOF();
   for (int i = 0; i < 2; i++) {
      if (shown[i] != NULL)
         FreeSpriteData(shown[i]);
      if (before[i] != NULL)
         FreeSpriteData(before[i]);
      shown[i] = before[i] = NULL;
   }
}

static void use_bank(int bank)
{
   ULONG later = 0;

   VideoControlTags(port()->ColorMap, VTAG_SPEVEN_BASE_SET, bank * 16, VTAG_SPODD_BASE_SET, bank * 16,
                    VTAG_IMMEDIATE, (ULONG)&later, TAG_DONE);
   if (later) {
      MakeScreen(display_window()->WScreen);
      RethinkDisplay();
   }
   bank_now = bank;
}

static bool shape_own(const uint8_t *pixels, int h, int hot_x, int hot_y, int bank)
{
   static uint32_t planes[2][POINTER_H][2];
   struct BitMap bm = {0};
   Object *new;

   if (pixels == NULL) {
      display_pointer(NULL);
      return true;
   }
   for (int p = 0; p < 2; p++) {
      bm.Planes[p] = (PLANEPTR)planes[p];
      for (int y = 0; y < h; y++)
         for (int i = 0; i < 2; i++) {
            uint32_t bits = 0;

            for (int x = 0; x < 32; x++)
               bits = bits << 1 | (pixels[y * POINTER_W + i * 32 + x] >> p & 1);
            planes[p][y][i] = bits;
         }
   }
   bm.BytesPerRow = POINTER_W / 8;
   bm.Rows = h;
   bm.Depth = 2;
   new = NewObject(NULL, (STRPTR)POINTERCLASS, POINTERA_BitMap, (ULONG)&bm, POINTERA_WordWidth, POINTER_W / 16,
                   POINTERA_XOffset, -hot_x, POINTERA_YOffset, -hot_y, POINTERA_XResolution, POINTERXRESN_SCREENRES,
                   TAG_DONE);
   if (new == NULL)
      return false;
   if (bank != bank_now)
      use_bank(bank);
   display_pointer(new);
   if (own != NULL)
      DisposeObject(own);
   own = new;
   return true;
}

bool pointer_shape(const uint8_t *pixels, int h, int hot_x, int hot_y, int bank)
{
   static const uint8_t nothing[POINTER_W];
   struct ExtSprite *new[2];

   if (single)
      return shape_own(pixels, h, hot_x, hot_y, bank);
   if (shown[0] == NULL)
      return false;
   if (pixels == NULL) {
      pixels = nothing;
      h = 1;
      bank = bank_now;
   }
   if (!make(new, pixels, h))
      return false;
   ready = false;                         /* the interrupt keeps its hands off */
   /* The ones before these were shown until some picture ago. */
   for (int i = 0; i < 2; i++) {
      if (before[i] != NULL)
         FreeSpriteData(before[i]);
      before[i] = shown[i];
      new[i]->es_SimpleSprite.num = FIRST + i;
   }
   spot_x = hot_x;
   spot_y = hot_y;
   if (bank != bank_now)
      use_bank(bank);
   for (int i = 0; i < 2; i++) {
      MoveSprite(port(), &new[i]->es_SimpleSprite, at_x - spot_x, gone ? NOWHERE : at_y - spot_y);
      ChangeExtSprite(port(), before[i], new[i], TAG_DONE);
      shown[i] = new[i];
   }
   Disable();                             /* the mouse may have moved since */
   ready = true;
   place();
   Enable();
   return true;
}
