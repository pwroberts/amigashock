/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Keeps the picture of the 3D view while nothing in it changes. */
#ifndef KEEPVIEW_H
#define KEEPVIEW_H

/* Before the view is drawn, with the camera known: whether the kept picture is what would be drawn. */
bool keep_view_same(void);

/* A tile is about to be drawn. */
void keep_view_tile(void);

/* The view is drawn, or was the same, and nothing is on top of it yet. */
void keep_view_done(bool same, grs_bitmap *bm);

/* What is being drawn changes by itself, by chance or with time. */
void view_moves(void);

/* Textures or other art have changed. */
void keep_view_forget(void);

#endif
