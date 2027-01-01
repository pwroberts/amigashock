/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Starts the game as a player would, and plays it with input from "the keyboard and mouse",
   through the operating system's input.device.

     typer shell|workbench|workbench+ script program [arguments]

   workbench gives the small stack of a plain icon, workbench+ a large one.
   The script has a command per line:
     wait MS            key CODE         presses a key, by its Amiga number (hexadecimal)
     down CODE          up CODE
     move DX DY         mouse movement, in steps
     left MS            right MS         presses a mouse button for so long
     shot NAME          the front screen to NAME.raw: palette and 320 x 200 pixels
     memory             says how much memory is free
     end                waits until the program has ended */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <devices/input.h>
#include <devices/inputevent.h>
#include <dos/dostags.h>
#include <exec/memory.h>
#include <graphics/gfxbase.h>
#include <intuition/intuitionbase.h>
#include <workbench/startup.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/intuition.h>

static struct MsgPort *port;
static struct IOStdReq *input;
static UWORD held;               /* qualifiers */
static struct WBStartup startup;
static struct WBArg arg;
static BOOL by_workbench;

static void event(UBYTE class, UWORD code, WORD x, WORD y, UWORD more)
{
   struct InputEvent e;

   memset(&e, 0, sizeof(e));
   e.ie_Class = class;
   e.ie_Code = code;
   e.ie_Qualifier = held | more;
   e.ie_X = x;
   e.ie_Y = y;
   input->io_Command = IND_WRITEEVENT;
   input->io_Flags = 0;
   input->io_Length = sizeof(e);
   input->io_Data = &e;
   DoIO((struct IORequest *)input);
}

static void wait_ms(int ms)
{
   Delay((ms + 19) / 20);
}

static void key(int code, BOOL down)
{
   static const struct { UBYTE code; UWORD qualifier; } mods[] = {
      { 0x60, IEQUALIFIER_LSHIFT }, { 0x61, IEQUALIFIER_RSHIFT }, { 0x63, IEQUALIFIER_CONTROL },
      { 0x64, IEQUALIFIER_LALT }, { 0x65, IEQUALIFIER_RALT },
   };

   for (int i = 0; i < 5; i++)
      if (mods[i].code == code)
         held = down ? held | mods[i].qualifier : held & ~mods[i].qualifier;
   event(IECLASS_RAWKEY, code | (down ? 0 : IECODE_UP_PREFIX), 0, 0, 0);
}

static void button(UWORD code, UWORD qualifier, int ms)
{
   held |= qualifier;
   event(IECLASS_RAWMOUSE, code, 0, 0, IEQUALIFIER_RELATIVEMOUSE);
   wait_ms(ms);
   held &= ~qualifier;
   event(IECLASS_RAWMOUSE, code | IECODE_UP_PREFIX, 0, 0, IEQUALIFIER_RELATIVEMOUSE);
}

/* Draws sprites 2 and 3 over the picture, from what the copper list tells the hardware: it
   is all that can be known of them. */
static void sprites(UBYTE *pixels)
{
   UWORD *lists[2] = { (UWORD *)GfxBase->copinit, GfxBase->ActiView->LOFCprList->start };
   ULONG at[8] = {0};
   UWORD diw = 0, con4 = 0, con3 = 0, fmode = 0, *a, *b;
   int x, y, h, words;
   BOOL single;

   /* The sprites are in the list that comes before the view's own. */
   for (int l = 0; l < 2; l++) {
      UWORD *c = lists[l];

      for (int i = 0; i < (l == 0 ? 60 : 4000) && !(c[0] == 0xffff && c[1] == 0xfffe); i++, c += 2) {
         UWORD r = c[0] & 0x1fe;

         if (c[0] & 1)
            continue;
         if (r >= 0x120 && r < 0x140) {
            int n = (r - 0x120) / 4;

            at[n] = r & 2 ? (at[n] & 0xffff0000) | c[1] : (at[n] & 0xffff) | (ULONG)c[1] << 16;
         } else if (r == 0x8e)
            diw = c[1];
         else if (r == 0x106 && !(c[1] & 0x200))
            con3 = c[1];
         else if (r == 0x10c)
            con4 = c[1];
         else if (r == 0x1fc)
            fmode = c[1];
      }
   }
   words = (fmode >> 2 & 3) == 3 ? 4 : fmode >> 2 & 3 ? 2 : 1;
   a = (UWORD *)at[2];
   b = (UWORD *)at[3];
   if (a == NULL || b == NULL) {
      printf("  no sprites: copper list %p, %p %p, diw %x con4 %x fmode %x\n", GfxBase->ActiView->LOFCprList->start,
             a, b, diw, con4, fmode);
      return;
   }
   y = (a[0] >> 8 | (a[words] & 4) << 6) - (diw >> 8);
   h = (a[words] >> 8 | (a[words] & 2) << 7) - (a[0] >> 8 | (a[words] & 4) << 6);
   x = ((a[0] & 255) << 1 | (a[words] & 1)) - (diw & 255);
   single = h == 0;                       /* the system's own pointer, sprite 0 */
   if (single) {
      a = b = (UWORD *)at[0];
      y = (a[0] >> 8 | (a[words] & 4) << 6) - (diw >> 8);
      h = (a[words] >> 8 | (a[words] & 2) << 7) - (a[0] >> 8 | (a[words] & 4) << 6);
      x = ((a[0] & 255) << 1 | (a[words] & 1)) - (diw & 255);
   }
   if (fmode & 0x8000 && a[0] & 0x80) {     /* doubled lines, and half the time for each pixel */
      x = ((a[0] & 127) << 1 | (a[words] & 1)) - (diw & 255);
      y /= 2;
      h /= 2;
   }
   if (fmode & 0x8000)
      x *= 2;
   printf("  raw %04x %04x, diw %04x, spr res %x\n", a[0], a[words], diw, con3 >> 6 & 3);
   printf("  sprites at %d %d, %d x %d, colours from %d and %d, attached %d, together %d, at %lx and %lx\n", x, y, words * 16, h,
          (con4 >> 4 & 15) * 16, (con4 & 15) * 16, b[words] >> 7 & 1, a[0] == b[0], (unsigned long)a, (unsigned long)b);
   for (int i = 0; i < h; i++) {
      UWORD *p = a + 2 * words * (i + 1), *q = b + 2 * words * (i + 1);

      for (int j = 0; j < words * 16; j++) {
         int w = j / 16, s = 15 - j % 16, u = x + j, v = y + i;
         int color = (p[w] >> s & 1) | (p[words + w] >> s & 1) << 1 | (single ? 0 : (q[w] >> s & 1) << 2 | (q[words + w] >> s & 1) << 3);

         if (color != 0 && u >= 0 && v >= 0 && u < 320 && v < 200)
            pixels[v * 320 + u] = (con4 & 15) * 16 + color;
      }
   }
}

static void shot(const char *name)
{
   static ULONG colors[256 * 3];
   static UBYTE pixels[336 * 200];
   struct Screen *s = IntuitionBase->FirstScreen;
   struct RastPort temp = s->RastPort;
   char path[80];
   FILE *f;

   sprintf(path, "%s.raw", name);
   f = fopen(path, "wb");
   if (f == NULL || s->Width != 320 || s->Height != 200) {
      printf("shot %s: the front screen is %d x %d\n", name, s->Width, s->Height);
      return;
   }
   GetRGB32(s->ViewPort.ColorMap, 0, 256, colors);
   for (int i = 0; i < 256 * 3; i++)
      fputc(colors[i] >> 24, f);
   temp.Layer = NULL;
   temp.BitMap = AllocBitMap(336, 1, 8, 0, NULL);
   for (int y = 0; y < 200; y++)
      ReadPixelLine8(&s->RastPort, 0, y, 320, pixels + y * 320, &temp);
   if (GetBitMapAttr(s->RastPort.BitMap, BMA_FLAGS) & BMF_STANDARD)       /* not on a graphics card */
      sprites(pixels);
   fwrite(pixels, 1, 320 * 200, f);
   WaitBlit();
   FreeBitMap(temp.BitMap);
   fclose(f);
   printf("shot %s, mouse at %d %d\n", name, s->MouseX, s->MouseY);
}

/* Any front screen: its size, its colors and a byte per pixel. */
static void screenshot(const char *name)
{
   static ULONG colors[256 * 3];
   struct Screen *s = IntuitionBase->FirstScreen;
   char path[80];
   FILE *f;

   sprintf(path, "%s.scr", name);
   f = fopen(path, "wb");
   if (f == NULL)
      return;
   fprintf(f, "%d %d\n", s->Width, s->Height);
   GetRGB32(s->ViewPort.ColorMap, 0, 256, colors);
   for (int i = 0; i < 256 * 3; i++)
      fputc(colors[i] >> 24, f);
   for (int y = 0; y < s->Height; y++)
      for (int x = 0; x < s->Width; x++)
         fputc(ReadPixel(&s->RastPort, x, y), f);
   fclose(f);
   printf("screenshot %s: %s, mouse at %d %d\n", name, s->Title ? (char *)s->Title : "", s->MouseX, s->MouseY);
}

/* Which lines the chipset itself draws sprites 0 to 3 on: it notes when a sprite that isn't
   transparent meets the picture. Also the fetch modes in the copper lists. */
static void lines(void)
{
   volatile UWORD *custom = (UWORD *)0xdff000;
   static UWORD seen[512];
   UWORD *lists[2] = { (UWORD *)GfxBase->copinit, GfxBase->ActiView->LOFCprList->start };

   for (int y = 0; y < 512; y++)
      seen[y] = 0;
   for (int value = 0; value < 2; value++) {
      Forbid();
      WaitTOF();
      Disable();
      custom[0x098 / 2] = 0xf040 | value;  /* the odd sprites too, against the first bitplane being 0, then 1 */
      custom[0x10e / 2] = 0;
      for (int y = 20, line = 0, was = 0; y < 510 && line >= was; y++) {
         while ((line = *(volatile ULONG *)0xdff004 >> 8 & 0x1ff) < y && line >= was)
            was = line;
         if (line >= was)
            seen[y] |= custom[0x00e / 2] & 0x1fe;    /* what the line before did */
      }
      Enable();
      Permit();
   }
   for (int y = 41, from = 41; y < 511; y++)
      if (y == 510 || seen[y] != seen[from]) {
         printf("  lines %d-%d: %04x\n", from - 1, y - 2, seen[from]);
         from = y;
      }
   for (int l = 0; l < 2; l++) {
      UWORD *c = lists[l];
      int line = 0;

      for (int i = 0; i < 4000 && !(c[0] == 0xffff && c[1] == 0xfffe); i++, c += 2) {
         if (c[0] & 1)
            line = c[0] >> 8;
         else if ((c[0] & 0x1fe) == 0x1fc || (c[0] & 0x1fe) == 0x92 || (c[0] & 0x1fe) == 0x96 || (c[0] & 0x1fe) == 0x100)
            printf("  list %d after line %d: %x = %x\n", l, line, c[0] & 0x1fe, c[1]);
      }
   }
}

/* The front screen's mode, and how many pictures the monitor gets per second. */
static void mode(void)
{
   ULONG from = GfxBase->VBCounter;

   wait_ms(2000);
   printf("mode %lx, %ld Hz\n", (unsigned long)GetVPModeID(&IntuitionBase->FirstScreen->ViewPort),
          (long)(GfxBase->VBCounter - from + 1) / 2);
}

static BOOL start(const char *how, const char *program, char *args)
{
   if (strncmp(how, "workbench", 9) == 0) {
      struct Process *p;
      BPTR seg = LoadSeg((STRPTR)program);

      if (seg == 0)
         return FALSE;
      p = CreateNewProcTags(NP_Seglist, seg, NP_FreeSeglist, FALSE, NP_StackSize, how[9] ? 65536 : 4096,
                            NP_Name, (ULONG)"program", TAG_DONE);
      if (p == NULL)
         return FALSE;
      arg.wa_Lock = Lock((STRPTR)"", ACCESS_READ);
      arg.wa_Name = (BYTE *)program;
      startup.sm_Message.mn_ReplyPort = port;
      startup.sm_Message.mn_Length = sizeof(startup);
      startup.sm_Process = &p->pr_MsgPort;
      startup.sm_Segment = seg;
      startup.sm_NumArgs = 1;
      startup.sm_ArgList = &arg;
      PutMsg(&p->pr_MsgPort, &startup.sm_Message);
      by_workbench = TRUE;
      return TRUE;
   }
   {
      static char line[300];

      sprintf(line, "%s >program.txt %s\nEcho >ended.txt $RC\n", program, args);
      return SystemTags((STRPTR)line, SYS_Asynch, TRUE, SYS_Input, Open((STRPTR)"NIL:", MODE_OLDFILE),
                        SYS_Output, Open((STRPTR)"NIL:", MODE_NEWFILE), NP_StackSize, 4096, TAG_DONE) == 0;
   }
}

static void end(void)
{
   if (by_workbench) {
      for (int i = 0; i < 500; i++) {
         if (GetMsg(port) != NULL) {
            printf("the program ended\n");
            return;
         }
         Delay(5);
      }
   } else
      for (int i = 0; i < 500; i++) {
         BPTR lock = Lock((STRPTR)"ended.txt", ACCESS_READ);

         if (lock != 0) {
            UnLock(lock);
            printf("the program ended\n");
            return;
         }
         Delay(5);
      }
   printf("the program is still running\n");
}

int main(int argc, char **argv)
{
   char line[200], args[200] = "";
   FILE *f;

   for (int i = 4; i < argc; i++)
      strcat(strcat(args, argv[i]), " ");
   DeleteFile((STRPTR)"ended.txt");
   setvbuf(stdout, NULL, _IONBF, 0);
   printf("typer\n");
   port = CreateMsgPort();
   input = (struct IOStdReq *)CreateIORequest(port, sizeof(*input));
   if (argc < 4 || (f = fopen(argv[2], "r")) == NULL
       || OpenDevice((STRPTR)"input.device", 0, (struct IORequest *)input, 0) != 0)
      return 20;
   printf("free before: chip %ld, fast %ld\n", (long)AvailMem(MEMF_CHIP), (long)AvailMem(MEMF_FAST));
   if (!start(argv[1], argv[3], args)) {
      printf("can't start %s\n", argv[3]);
      return 20;
   }
   while (fgets(line, sizeof(line), f) != NULL) {
      char what[20] = "", rest[80] = "";
      int a = 0, b = 0;

      sscanf(line, "%19s %79s", what, rest);
      sscanf(rest, "%d", &a);
      if (strcmp(what, "wait") == 0)
         wait_ms(a);
      else if (strcmp(what, "key") == 0) {
         key(strtol(rest, NULL, 16), TRUE);
         wait_ms(120);
         key(strtol(rest, NULL, 16), FALSE);
         wait_ms(120);
      } else if (strcmp(what, "down") == 0)
         key(strtol(rest, NULL, 16), TRUE);
      else if (strcmp(what, "up") == 0)
         key(strtol(rest, NULL, 16), FALSE);
      else if (strcmp(what, "move") == 0) {
         sscanf(line, "%*s %d %d", &a, &b);
         while (a != 0 || b != 0) {
            int x = a > 10 ? 10 : a < -10 ? -10 : a, y = b > 10 ? 10 : b < -10 ? -10 : b;

            event(IECLASS_RAWMOUSE, IECODE_NOBUTTON, x, y, IEQUALIFIER_RELATIVEMOUSE);
            a -= x;
            b -= y;
            Delay(1);
         }
      } else if (strcmp(what, "left") == 0)
         button(IECODE_LBUTTON, IEQUALIFIER_LEFTBUTTON, a);
      else if (strcmp(what, "right") == 0)
         button(IECODE_RBUTTON, IEQUALIFIER_RBUTTON, a);
      else if (strcmp(what, "shot") == 0)
         shot(rest);
      else if (strcmp(what, "lines") == 0)
         lines();
      else if (strcmp(what, "screenshot") == 0)
         screenshot(rest);
      else if (strcmp(what, "double") == 0)
         for (int i = 0; i < 2; i++) {
            button(IECODE_LBUTTON, IEQUALIFIER_LEFTBUTTON, 60);
            wait_ms(60);
         }
      else if (strcmp(what, "mode") == 0)
         mode();
      else if (strcmp(what, "memory") == 0)
         printf("free: chip %ld, fast %ld\n", (long)AvailMem(MEMF_CHIP), (long)AvailMem(MEMF_FAST));
      else if (strcmp(what, "end") == 0)
         end();
   }
   fclose(f);
   printf("free after: chip %ld, fast %ld\n", (long)AvailMem(MEMF_CHIP), (long)AvailMem(MEMF_FAST));
   CloseDevice((struct IORequest *)input);
   return 0;
}
