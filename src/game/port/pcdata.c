/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "pcdata.h"

static size_t round_up(size_t n, size_t align)
{
   return (n + align - 1) / align * align;
}

#define ALIGN_OF(type) offsetof(struct { char c; type x; }, x)

/* One struct. Returns the end of the source; `end' gets that of the struct. */
static const uchar *convert_one(uchar *to, const uchar *from, const char *fields, uchar **end)
{
   size_t at = 0, most = 1;

   while (*fields != 0) {
      int count = 1;
      size_t align = 1;
      char type;

      if (isdigit((uchar)*fields))
         count = strtol(fields, (char **)&fields, 10);
      type = *fields++;
      if (type == '|')
         at = round_up(at, ALIGN_OF(int));
      if (type == ' ' || type == '|')
         continue;
      if (type == 's')
         align = ALIGN_OF(short);
      else if (type == 'i' || type == 'e')
         align = ALIGN_OF(int);
      else if (type == 'p' || type == 'n')
         align = ALIGN_OF(void *);
      at = round_up(at, align);
      if (align > most)
         most = align;
      for (; count > 0; count--)
         switch (type) {
         case 'b': to[at++] = *from++; break;
         case 'z': to[at++] = 0; break;
         case 's': *(short *)(to + at) = port_le16(from); from += 2; at += 2; break;
         case 'i': *(int *)(to + at) = port_le32(from); from += 4; at += 4; break;
         case 'e': *(int *)(to + at) = *from++; at += 4; break;
         case 'n': *(longptr *)(to + at) = (int32_t)port_le32(from); from += 4; at += sizeof(void *); break;
         case 'p': *(void **)(to + at) = NULL; from += 4; at += sizeof(void *); break;
         default: DebugStr("pc_convert: bad field"); return from;
         }
   }
   *end = to + round_up(at, most);
   return from;
}

size_t pc_convert(void *to, const void *from, size_t size, const char *fields)
{
   uchar *t = (uchar *)to, *end = t + size;
   const uchar *f = (const uchar *)from;

   while (t < end)
      f = convert_one(t, f, fields, &t);
   if (t != end)
      DebugStr("pc_convert: the fields don't fit the struct");
   return f - (const uchar *)from;
}

static uchar *put_le(uchar *to, ulong value, int bytes)
{
   for (; bytes > 0; bytes--, value >>= 8)
      *to++ = value;
   return to;
}

/* The reverse of convert_one. */
static uchar *pack_one(uchar *to, const uchar *from, const char *fields, const uchar **end)
{
   size_t at = 0, most = 1;

   while (*fields != 0) {
      int count = 1;
      size_t align = 1;
      char type;

      if (isdigit((uchar)*fields))
         count = strtol(fields, (char **)&fields, 10);
      type = *fields++;
      if (type == '|')
         at = round_up(at, ALIGN_OF(int));
      if (type == ' ' || type == '|')
         continue;
      if (type == 's')
         align = ALIGN_OF(short);
      else if (type == 'i' || type == 'e')
         align = ALIGN_OF(int);
      else if (type == 'p' || type == 'n')
         align = ALIGN_OF(void *);
      at = round_up(at, align);
      if (align > most)
         most = align;
      for (; count > 0; count--)
         switch (type) {
         case 'b': *to++ = from[at++]; break;
         case 'z': at++; break;
         case 's': to = put_le(to, *(const ushort *)(from + at), 2); at += 2; break;
         case 'i': to = put_le(to, *(const ulong *)(from + at), 4); at += 4; break;
         case 'e': *to++ = *(const int *)(from + at); at += 4; break;
         case 'n': to = put_le(to, *(const longptr *)(from + at), 4); at += sizeof(void *); break;
         case 'p': to = put_le(to, 0, 4); at += sizeof(void *); break;
         default: DebugStr("pack_one: bad field"); return to;
         }
   }
   *end = from + round_up(at, most);
   return to;
}

bool pc_save_resource(Id id, const void *from, size_t size, const char *fields, int fd)
{
   const uchar *f = (const uchar *)from, *end = f + size;
   /* Nothing gets larger than it is in memory. */
   uchar *data = (uchar *)ResMalloc(size + 1), *to = data;
   bool ok;

   if (data == NULL)
      return FALSE;
   while (f < end)
      to = pack_one(to, f, fields, &f);
   ResMake(id, data, to - data, RTYPE_APP, fd, to - data >= 1024 ? RDF_LZW : 0);
   ok = ResWrite(id) != -1;
   ResUnmake(id);
   DisposePtr((Ptr)data);
   return ok;
}

bool pc_resource(Id id, void *to, size_t size, const char *fields)
{
   size_t used;
   const void *from;

   if (!ResInUse(id) || (from = ResLock(id)) == NULL) {
      printf("no resource %x\n", id);
      return FALSE;
   }
   used = pc_convert(to, from, size, fields);
   ResUnlock(id);
   if (used != ResSize(id)) {
      printf("resource %x: %d bytes, not %d\n", id, (int)ResSize(id), (int)used);
      return FALSE;
   }
   return TRUE;
}

uchar *pc_file(const char *name, size_t *size)
{
   int fd = ResOpenOnPath(name, O_RDONLY);
   uchar *data = NULL;
   int n;

   if (fd < 0)
      return NULL;
   n = lseek(fd, 0, SEEK_END);
   lseek(fd, 0, SEEK_SET);
   if (n >= 0 && (data = (uchar *)NewPtr(n)) != NULL && read(fd, data, n) != n) {
      DisposePtr(data);
      data = NULL;
   }
   close(fd);
   *size = n;
   return data;
}
