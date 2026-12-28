/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <fcntl.h>
#include <unistd.h>
#include "alogfile.h"
#include "res_.h"

#define MOVIE_HEADER 1024
#define CHUNK_AUDIO  2

static int file = -1;
static long at, left;

static bool find(Id id, long *offset)
{
   uchar head[6], entry[32 * 10];
   long dir, pos;
   int n;

   if (!ResReadAt(file, 124, head, 4))
      return FALSE;
   dir = port_le32(head);
   if (!ResReadAt(file, dir, head, 6))
      return FALSE;
   pos = port_le32(head + 2);
   dir += 6;
   for (n = port_le16(head); n > 0; n -= 32, dir += sizeof(entry)) {
      int some = min(n, 32);

      if (!ResReadAt(file, dir, entry, some * 10))
         return FALSE;
      for (const uchar *e = entry; some > 0; some--, e += 10) {
         if (port_le16(e) == id) {
            *offset = pos;
            return TRUE;
         }
         pos += (port_le24(e + 6) + 3) & ~3L;
      }
   }
   return FALSE;
}

bool alogfile_open(const char *name, Id id, long *len, int *rate)
{
   uchar head[40], chunk[8];
   long offset;

   alogfile_close();
   file = ResOpenOnPath(name, O_RDONLY);
   if (file < 0)
      return FALSE;
   /* The pieces of sound follow each other, so where the first one starts is enough. */
   if (find(id, &offset) && ResReadAt(file, offset, head, sizeof(head)) && memcmp(head, "MOVI", 4) == 0
       && ResReadAt(file, offset + MOVIE_HEADER, chunk, sizeof(chunk)) && (chunk[3] & 15) == CHUNK_AUDIO) {
      left = *len = port_le32(head + 12);
      *rate = port_le32(head + 36) >> 16;
      at = offset + port_le32(chunk + 4);
      if (*rate > 0 && left > 0)
         return TRUE;
   }
   alogfile_close();
   return FALSE;
}

long alogfile_read(uchar *buf, long size)
{
   size = min(size, left);
   if (size <= 0 || !ResReadAt(file, at, buf, size)) {
      left = 0;
      return 0;
   }
   at += size;
   left -= size;
   return size;
}

void alogfile_close(void)
{
   if (file >= 0)
      close(file);
   file = -1;
   left = 0;
}
