/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <devices/input.h>
#include <devices/inputevent.h>
#include <devices/keymap.h>
#include <exec/interrupts.h>
#include <intuition/intuition.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/keymap.h>
#include "display.h"
#include "pointer.h"
#include "rawinput.h"

#define SIZE 128

/* The interrupt writes at `in`, the program reads at `out`. */
static input_event ring[SIZE];
static UWORD qualifiers[SIZE];
static volatile int in, out;
static uint8_t buttons;
static int now_x = DISPLAY_W / 2, now_y = DISPLAY_H / 2;
static int min_x, min_y, max_x = DISPLAY_W - 1, max_y = DISPLAY_H - 1;

static struct MsgPort port;
static struct Interrupt interrupt;
static bool opened, following;
static struct IOStdReq *warp;

static int within(int v, int low, int high)
{
   return v < low ? low : v > high ? high : v;
}

static input_event *add(int type, UWORD qualifier)
{
   int next = (in + 1) % SIZE;
   input_event *e = &ring[in];

   if (next == out)
      return NULL;                        /* full */
   e->type = type;
   e->x = now_x;
   e->y = now_y;
   e->buttons = buttons;
   e->time = display_time();
   qualifiers[in] = qualifier;
   return e;
}

static void take(struct IntuiMessage *msg)
{
   UWORD code = msg->Code & ~IECODE_UP_PREFIX;
   bool up = (msg->Code & IECODE_UP_PREFIX) != 0;
   input_event *e;

   switch (msg->Class) {
   case IDCMP_MOUSEMOVE:
      now_x = within((following ? 0 : now_x) + msg->MouseX, min_x, max_x);
      now_y = within((following ? 0 : now_y) + msg->MouseY, min_y, max_y);
      pointer_move(now_x, now_y);
      /* Only where a movement ends counts. */
      e = in == out ? NULL : &ring[(in + SIZE - 1) % SIZE];
      if (e != NULL && e->type == INPUT_MOVE) {
         e->x = now_x;
         e->y = now_y;
         e->time = display_time();
         return;
      }
      e = add(INPUT_MOVE, msg->Qualifier);
      break;
   case IDCMP_MOUSEBUTTONS: {
      uint8_t b = code == IECODE_LBUTTON ? 1 : code == IECODE_RBUTTON ? 2 : 0;

      buttons = up ? buttons & ~b : buttons | b;
      e = add(INPUT_BUTTONS, msg->Qualifier);
      break;
   }
   case IDCMP_RAWKEY:
      if (msg->Qualifier & IEQUALIFIER_REPEAT)
         return;
      e = add(INPUT_KEY, msg->Qualifier);
      if (e != NULL) {
         e->code = code;
         e->down = !up;
      }
      break;
   case IDCMP_ACTIVEWINDOW:
   case IDCMP_INACTIVEWINDOW:
      pointer_away(msg->Class == IDCMP_INACTIVEWINDOW);
      return;
   default:
      return;
   }
   if (e != NULL)
      in = (in + 1) % SIZE;
}

static void arrived(void)
{
   struct IntuiMessage *msg;

   while ((msg = (struct IntuiMessage *)GetMsg(&port)) != NULL) {
      take(msg);
      ReplyMsg(&msg->ExecMessage);
   }
}

/* Puts the system's pointer where the game wants the mouse. */
static void lead(int x, int y)
{
   struct IEPointerPixel to = {0};
   struct InputEvent ie = {0};

   to.iepp_Screen = display_window()->WScreen;
   to.iepp_Position.X = x;
   to.iepp_Position.Y = y;
   ie.ie_Class = IECLASS_NEWPOINTERPOS;
   ie.ie_SubClass = IESUBCLASS_PIXEL;
   ie.ie_EventAddress = &to;
   warp->io_Command = IND_WRITEEVENT;
   warp->io_Data = &ie;
   warp->io_Length = sizeof(ie);
   DoIO((struct IORequest *)warp);
}

static bool open_warp(void)
{
   struct MsgPort *reply = CreateMsgPort();

   warp = reply != NULL ? CreateIORequest(reply, sizeof(*warp)) : NULL;
   if (warp != NULL && OpenDevice((STRPTR)"input.device", 0, (struct IORequest *)warp, 0) == 0)
      return true;
   if (warp != NULL)
      DeleteIORequest(warp);
   warp = NULL;
   if (reply != NULL)
      DeleteMsgPort(reply);
   return false;
}

static void close_warp(void)
{
   struct MsgPort *reply;

   if (warp == NULL)
      return;
   reply = warp->io_Message.mn_ReplyPort;
   CloseDevice((struct IORequest *)warp);
   DeleteIORequest(warp);
   DeleteMsgPort(reply);
   warp = NULL;
}

bool input_open(bool follow)
{
   struct Window *window = display_window();

   following = follow;
   if (following && !open_warp())
      return false;
   interrupt.is_Node.ln_Type = NT_INTERRUPT;
   interrupt.is_Node.ln_Name = (char *)"System Shock input";
   interrupt.is_Code = (void (*)())arrived;
   port.mp_Node.ln_Type = NT_MSGPORT;
   port.mp_Flags = PA_SOFTINT;
   port.mp_SigTask = &interrupt;
   port.mp_MsgList.lh_Head = (struct Node *)&port.mp_MsgList.lh_Tail;
   port.mp_MsgList.lh_Tail = NULL;
   port.mp_MsgList.lh_TailPred = (struct Node *)&port.mp_MsgList.lh_Head;
   display_time();                        /* opens its clock */
   window->UserPort = &port;
   opened = true;
   if (!ModifyIDCMP(window, IDCMP_MOUSEBUTTONS | IDCMP_RAWKEY | IDCMP_MOUSEMOVE | (following ? 0 : IDCMP_DELTAMOVE)
                            | IDCMP_ACTIVEWINDOW | IDCMP_INACTIVEWINDOW)) {
      input_close();
      return false;
   }
   if (following)
      lead(now_x, now_y);
   return true;
}

void input_close(void)
{
   struct Window *window = display_window();
   struct Message *msg;

   if (!opened)
      return;
   opened = false;
   /* As with any port of one's own: nothing may arrive or be left in it afterwards. */
   Forbid();
   port.mp_Flags = PA_IGNORE;
   while ((msg = GetMsg(&port)) != NULL)
      ReplyMsg(msg);
   window->UserPort = NULL;
   ModifyIDCMP(window, 0);
   Permit();
   close_warp();
}

void input_mouse(int dx, int dy, int left, int top, int right, int bottom)
{
   bool moved = dx != 0 || dy != 0;

   Disable();
   min_x = left;
   min_y = top;
   max_x = right;
   max_y = bottom;
   for (int i = out; i != in; i = (i + 1) % SIZE) {
      ring[i].x = within(ring[i].x + dx, left, right);
      ring[i].y = within(ring[i].y + dy, top, bottom);
   }
   now_x = within(now_x + dx, left, right);
   now_y = within(now_y + dy, top, bottom);
   pointer_move(now_x, now_y);
   dx = now_x;
   dy = now_y;
   Enable();
   if (following && moved)
      lead(dx, dy);
}

static uint8_t character(UWORD code, UWORD qualifier)
{
   struct InputEvent ie = {0};
   char text[8];

   ie.ie_Class = IECLASS_RAWKEY;
   ie.ie_Code = code;
   ie.ie_Qualifier = qualifier & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT | IEQUALIFIER_CAPSLOCK
                                  | IEQUALIFIER_NUMERICPAD);
   return MapRawKey(&ie, (STRPTR)text, sizeof(text), NULL) == 1 ? text[0] : 0;
}

bool input_next(input_event *e)
{
   UWORD q;

   Disable();                             /* the last movement may still grow */
   if (in == out) {
      Enable();
      return false;
   }
   *e = ring[out];
   q = qualifiers[out];
   out = (out + 1) % SIZE;
   Enable();
   e->shift = (q & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) != 0;
   e->ctrl = (q & IEQUALIFIER_CONTROL) != 0;
   e->alt = (q & (IEQUALIFIER_LALT | IEQUALIFIER_RALT)) != 0;
   if (e->type == INPUT_KEY)
      e->ascii = character(e->code, q);
   return true;
}
