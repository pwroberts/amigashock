/* SPDX-License-Identifier: GPL-3.0-or-later */
/* What plays the music: Paula on the Amiga, on the Mac only a clock. src/music/musplay.c does the rest. */
#ifndef MUSDEV_H
#define MUSDEV_H

#include "musplay.h"

extern const struct mus_machine musdev_hw;

bool musdev_open(void);
void musdev_close(void);

/* Memory for samples, where Paula sees them. keep: so much has to be free afterwards. */
signed char *musdev_alloc(long size, long keep);
void musdev_free(signed char *p, long size);

/* Around everything of musplay.h that the interrupt mustn't come into. musdev_unlock also has the interrupt look at what is
   new. */
void musdev_lock(void);
void musdev_unlock(void);

/* Once per frame. */
void musdev_poll(void);

#endif
