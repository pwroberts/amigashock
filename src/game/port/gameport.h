/* SPDX-License-Identifier: GPL-3.0-or-later */
/* What every game source file gets first: the libraries, and stand-ins for the few
   Mac types that the game's headers mention. */
#ifndef GAMEPORT_H
#define GAMEPORT_H

#include "port.h"

typedef unsigned char Boolean;

#include "lg.h"
#include "error.h"
#include "fix.h"
#include "rect.h"
#include "hash.h"
#include "llist.h"
#include "array.h"
#include "pqueue.h"
#include "rnd.h"
#include "2d.h"
#include "res.h"
#include "2dres.h"
#include "3d.h"
#include "edms.h"
#include "event.h"
#include "region.h"
#include "cursors.h"
#include "kb.h"
#include "kbcook.h"
#include "keydefs.h"
#include "mouse.h"
#include "hotkey.h"
#include "palette.h"
#include "lgsndx.h"
#include "lgsprntf.h"
#include "vmouse.h"
#include "platform.h"
#include "mlimbs.h"


/* The progress bar while loading. */
/* The PC version was built with this, which the Mac sources never define: without it
   elevators don't move at all. */
#define ELEVATOR_PACKRAT

#define AdvanceProgress()
void numtostring(int num, char *string);

/* 60ths of a second, for what counted in those on the Mac. */
long TickCount(void);

/* Whether shift and so on are down: KB_MOD_ in platform.h. */
uchar kb_mods(void);

/* The Mac version could draw at half the resolution. We're always at the PC's. */
#define DoubleSize FALSE

#define STORE_CLIP(a,b,c,d) a = gr_get_clip_l(); \
   b = gr_get_clip_t();  c = gr_get_clip_r(); d = gr_get_clip_b()
#define RESTORE_CLIP(a,b,c,d) gr_set_cliprect(a,b,c,d)

#endif
