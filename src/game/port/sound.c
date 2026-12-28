/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Digital sound: which sample gets a channel, and what is playing. */

#include "lgsndx.h"
#include "sounddev.h"

snd_digi_parms _snd_smp_prm[SND_MAX_SAMPLES];
int _snd_smp_cnt, snd_error;
void (*snd_finish)(snd_digi_parms *dprm);
uchar snd_stereo_reverse;
static int channels, most = SND_MAX_SAMPLES;

static int pan_of(const snd_digi_parms *p)
{
   return snd_stereo_reverse ? 128 - p->pan : p->pan;
}

void snd_set_digital_channels(int count)
{
   most = count;
   for (int i = min(channels, most); i < _snd_smp_cnt; i++)
      snd_end_sample(i);
   _snd_smp_cnt = min(channels, most);
}

int snd_start_digital(void)
{
   channels = min(sounddev_open(), SND_MAX_SAMPLES);
   _snd_smp_cnt = min(channels, most);
   return channels > 0 ? SND_OK : SND_NO_DRIVER;
}

int snd_stop_digital(void)
{
   snd_kill_all_samples();
   sounddev_close();
   _snd_smp_cnt = 0;
   return SND_OK;
}

static void finished(int id)
{
   _snd_smp_prm[id].flags &= ~SND_FLG_INUSE;
   if (snd_finish != NULL)
      snd_finish(&_snd_smp_prm[id]);
}

bool snd_sample_busy(int id)
{
   if (!(_snd_smp_prm[id].flags & SND_FLG_INUSE))
      return FALSE;
   if (sounddev_busy(id))
      return TRUE;
   finished(id);
   return FALSE;
}

void snd_end_sample(int id)
{
   if (!(_snd_smp_prm[id].flags & SND_FLG_INUSE))
      return;
   sounddev_stop(id);
   finished(id);
}

void snd_kill_all_samples(void)
{
   for (int i = 0; i < _snd_smp_cnt; i++)
      snd_end_sample(i);
}

int snd_find_free_handle(uchar pri, bool check_only)
{
   for (int i = 0; i < _snd_smp_cnt; i++)
      if (!snd_sample_busy(i))
         return i;
   for (int i = 0; i < _snd_smp_cnt; i++)
      if (_snd_smp_prm[i].pri < pri) {
         if (!check_only)
            snd_end_sample(i);
         return i;
      }
   return SND_PERROR;
}

snd_digi_parms *snd_sample_parms(int id)
{
   return &_snd_smp_prm[id];
}

void snd_sample_reload_parms(snd_digi_parms *sdp)
{
   if (sdp >= _snd_smp_prm && sdp < _snd_smp_prm + _snd_smp_cnt)
      sounddev_set(sdp - _snd_smp_prm, sdp->vol, pan_of(sdp));
}

/* Finds the sound in a Creative Voice File. They all have it in one block. */
static const uchar *voc_data(const uchar *voc, int *len, int *rate)
{
   int at, size;

   if (*len < 32 || memcmp(voc, "Creative Voice File", 19) != 0)
      return NULL;
   at = port_le16(voc + 20);
   if (at + 6 > *len || voc[at] != 1)
      return NULL;
   size = port_le24(voc + at + 1) - 2;
   *rate = 1000000 / (256 - voc[at + 4]);
   *len = min(size, *len - at - 6);
   return voc + at + 6;
}

int snd_sample_play(int snd_ref, int len, uchar *smp, snd_digi_parms *dprm)
{
   int id, rate;
   snd_digi_parms *p;
   const uchar *pcm;

   if (smp == NULL || (pcm = voc_data(smp, &len, &rate)) == NULL) {
      snd_error = SND_OUT_OF_MEMORY;
      return SND_PERROR;
   }
   id = snd_find_free_handle(dprm != NULL ? dprm->pri : SND_DEF_PRI, FALSE);
   if (id == SND_PERROR) {
      snd_error = SND_NO_HANDLE;
      return SND_PERROR;
   }
   p = &_snd_smp_prm[id];
   if (dprm != NULL)
      *p = *dprm;
   else {
      memset(p, 0, sizeof(*p));
      p->pan = SND_DEF_PAN;
      p->vol = 127;
      p->pri = SND_DEF_PRI;
      p->loops = 1;
   }
   p->len = len;
   p->snd_ref = snd_ref;
   if (!sounddev_play(id, pcm, len, rate, p->loops, p->vol, pan_of(p))) {
      p->flags = 0;
      snd_error = SND_NO_DRIVER;
      return SND_PERROR;
   }
   p->flags = SND_FLG_INUSE;
   return id;
}
