/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Pages of text from a string resource, such as the credits. */
#ifndef SCRNTEXT_H
#define SCRNTEXT_H

void *scrntext_init(Id font, int color, Id text);
/* input: 0, a key, or -1 for a mouse button. FALSE when it's over. */
bool scrntext_advance(void *screen, int input);
void scrntext_free(void *screen);

/* The list of keys: keyhelp_hotkey_func asks for it, the game loop shows it. */
extern bool keyhelp_on;
void keyhelp_show(void);

#endif
