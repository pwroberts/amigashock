/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Plays the files of convert.c on Paula's four channels. The machine is behind struct mus_machine, so that the same code
   plays on the Amiga, in an interrupt, and into a file on the Mac. */
#ifndef MUSPLAY_H
#define MUSPLAY_H

struct mus_sample {
   const signed char *data;      /* in chip RAM */
   unsigned short words, loop, loop_words;       /* loop_words 0: it is played once */
};

struct mus_machine {
   unsigned (*free_channels)(void);              /* a bit for each that the music can use now */
   void (*note)(int channel, const struct mus_sample *s, int period, int volume);
   void (*change)(int channel, int period, int volume);     /* period 0: only the volume */
   void (*stop)(int channel);
};

struct mus {                     /* a theme in memory */
   const unsigned char *table;   /* THMn.BIN */
   const unsigned char *events, *seqs;
   struct mus_sample *sample;
   int samples, sequences;
};

#define MUS_NONE 255

/* What is in the file's first head bytes; samples come behind them. bytes: how much that is, or 0 if it isn't such a file. */
long mus_head(const unsigned char *file, long *pcm_bytes);
void mus_open(struct mus *m, const unsigned char *file, const signed char *pcm, struct mus_sample *room);

/* None of these may be interrupted by mus_tick. */
void mus_start(const struct mus_machine *hw, const struct mus *m, int seq, int layer);   /* at once; empties the queue */
void mus_stop(void);
int mus_queue(int seq, int layer);               /* after what is there, or false if there is no room */
void mus_layer(int layer);                       /* over the second half of what plays now */
void mus_volume(int percent);

/* Lets ticks (of 1/120 s) go by, and does what is due then. Returns how many until it has to be called again, or 0 when nothing plays. */
int mus_tick(int ticks);

/* For the game: what plays, how far it is, and how many wait. */
extern volatile int mus_playing, mus_time, mus_length, mus_waiting;
extern volatile int mus_started;                 /* set by mus_start: the time begins anew */
extern volatile unsigned mus_begun;              /* how many sequences have begun */

#endif
