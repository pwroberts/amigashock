/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "test.h"

/* The checksum of a loaded resource. On the Mac, images are first put back into the
   layout they have in the file, as pointers take 8 bytes there. */
static uint32_t crc_resource(Id id, const uchar *p)
{
#if __SIZEOF_POINTER__ == 4
   return crc32(0, p, ResSize(id));
#else
   const RefTable *prt = (const RefTable *)p;
   long extra = sizeof(FrameDesc) - 28;
   uint32_t crc;

   if (ResType(id) != RTYPE_IMAGE)
      return crc32(0, p, ResSize(id));
   crc = crc32(0, &prt->numRefs, 2);
   for (long i = 0; i <= prt->numRefs; i++) {
      long offset = prt->offset[i] - i * extra;
      crc = crc32(crc, &offset, 4);
   }
   crc = crc32(crc, p + REFTABLESIZE(prt->numRefs), prt->offset[0] - REFTABLESIZE(prt->numRefs));
   for (long i = 0; i < prt->numRefs; i++) {
      FrameDesc fd = *(FrameDesc *)(p + prt->offset[i]);
      uchar bits[4] = {0};
      if (fd.pallOff)
         fd.pallOff -= (i + 1) * extra;
      crc = crc32(crc, bits, 4);
      crc = crc32(crc, &fd.bm.type, 12);
      crc = crc32(crc, &fd.updateArea, 8);
      crc = crc32(crc, &fd.pallOff, 4);
      crc = crc32(crc, p + prt->offset[i] + sizeof(FrameDesc), prt->offset[i + 1] - prt->offset[i] - sizeof(FrameDesc));
   }
   return crc;
#endif
}

/* An item read on its own must be the same as in the whole resource. */
static void check_extract(Id id, const uchar *whole, int index)
{
   RefTable *prt = ResReadRefTable(id);
   uchar *buff;

   CHECK(prt != NULL && index < prt->numRefs);
   CHECK(memcmp(prt, whole, REFTABLESIZE(prt->numRefs)) == 0);
   buff = (uchar *)malloc(RefSize(prt, index) + 1);
   buff[RefSize(prt, index)] = 0x5a;
   CHECK(RefExtract(prt, MKREF(id, index), buff) == buff);
   CHECK(memcmp(buff, whole + prt->offset[index], RefSize(prt, index)) == 0);
   CHECK(buff[RefSize(prt, index)] == 0x5a);
   free(buff);
   ResFreeRefTable(prt);
}

void test_res_files(int n, char **names)
{
   long max = 0, id, size;
   uchar *copy, *p;
   short file;

   for (; n > 0; n--, names++) {
      file = ResOpenFile(*names);
      CHECK(file >= 0);
      if (file < 0)
         continue;
      for (id = ID_MIN; id <= resDescMax; id++) {
         if (!ResInUse(id) || ResFilenum(id) != file)
            continue;
         size = ResSize(id);
         p = (uchar *)ResLock(id);
         CHECK(p != NULL);
         if (p == NULL)
            continue;
         printf("res %s %x %d %08x\n", *names, (unsigned)id, ResType(id), (unsigned)crc_resource(id, p));
         copy = NULL;
         if (id % 16 == 0 && (copy = (uchar *)malloc(size)) != NULL)
            memcpy(copy, p, size);
         ResUnlock(id);
         CHECK(ResPtr(id) == p && !ResLocked(id));
         ResDrop(id);
         CHECK(ResPtr(id) == NULL);
         if (copy != NULL) {
            if (ResIsCompound(id) && ResNumRefs(id) > 0) {
               check_extract(id, copy, 0);
               check_extract(id, copy, ResNumRefs(id) - 1);
            }
            p = (uchar *)malloc(size);
            CHECK(ResExtract(id, p) == p && memcmp(p, copy, size) == 0);
            free(p);
            free(copy);
         }
         ResGet(id);
         max = id;
      }

      /* The least recently used ones should go first. */
      if (max > 0) {
         CHECK(ResPtr(max) != NULL);
         ResPage(1);
         CHECK(ResPtr(max) != NULL || ResPage(1) == 0);
         ResPage(0x7fffffff);
         for (id = ID_MIN; id <= resDescMax; id++)
            CHECK(ResPtr(id) == NULL);
      }
      ResCloseFile(file);
      CHECK(!ResInUse(max));
      max = 0;
   }
}

/* Making, writing, replacing and removing resources. */

#define NAME "libtest.res"

static void fill(uchar *p, long n, int seed)
{
   for (long i = 0; i < n; i++)
      p[i] = seed == 0 ? random_long() : (i >> 6) * seed;
}

static void write_one(short file, Id id, uchar *p, long size, uchar flags)
{
   ResMake(id, p, size, RTYPE_APP, file, flags);
   CHECK(ResWrite(id) > 0);
   ResUnmake(id);
   CHECK(!ResInUse(id));
}

void test_res_write(void)
{
   static uchar a[40000], b[3000], c[500];
   short file;
   long reclaimed;

   fill(a, sizeof(a), 5);
   fill(b, sizeof(b), 0);
   fill(c, sizeof(c), 3);

   file = ResCreateFile(NAME);
   CHECK(file >= 0);
   ResSetComment(file, "library test");
   write_one(file, 100, a, sizeof(a), RDF_LZW);
   write_one(file, 101, b, sizeof(b), RDF_LZW);    /* random, so it can't be compressed */
   write_one(file, 5000, c, sizeof(c), 0);
   ResMakeCompound(102, RTYPE_STRING, file, RDF_LZW);
   ResAddRef(MKREF(102, 0), "hello", 6);
   ResAddRef(MKREF(102, 2), "world", 6);
   ResAddRef(MKREF(102, 1), "beautiful", 10);
   ResAddRef(MKREF(102, 0), "goodbye", 8);
   CHECK(ResNumRefs(102) == 3);
   CHECK(ResWrite(102) > 0);
   ResDelete(102);
   ResCloseFile(file);

   file = ResEditFile(NAME, FALSE);
   CHECK(file >= 0);
   CHECK(ResSize(100) == sizeof(a) && ResCompressed(100) && gResDesc[100].csize < (long)sizeof(a) / 2);
   CHECK(ResSize(101) == sizeof(b) && !ResCompressed(101));
   CHECK(memcmp(ResGet(100), a, sizeof(a)) == 0);
   CHECK(memcmp(ResGet(101), b, sizeof(b)) == 0);
   CHECK(memcmp(ResGet(5000), c, sizeof(c)) == 0);
   CHECK(strcmp((char *)RefGet(MKREF(102, 0)), "goodbye") == 0);
   CHECK(strcmp((char *)RefGet(MKREF(102, 1)), "beautiful") == 0);
   CHECK(strcmp((char *)RefLock(MKREF(102, 2)), "world") == 0);
   CHECK(RefGet(MKREF(102, 3)) == NULL);
   RefUnlock(MKREF(102, 2));
   ResKill(101);
   CHECK(!ResInUse(101));
   write_one(file, 100, b, 1000, 0);
   reclaimed = ResPack(file);
   CHECK(reclaimed > 3000);
   CHECK(memcmp(ResGet(5000), c, sizeof(c)) == 0);
   ResDrop(5000);
   CHECK(memcmp(ResGet(5000), c, sizeof(c)) == 0);
   ResCloseFile(file);

   file = ResOpenFile(NAME);
   CHECK(file >= 0);
   CHECK(!ResInUse(101) && ResSize(100) == 1000);
   CHECK(memcmp(ResGet(100), b, 1000) == 0);
   CHECK(memcmp(ResGet(5000), c, sizeof(c)) == 0);
   CHECK(strcmp((char *)RefGet(MKREF(102, 2)), "world") == 0);
   ResCloseFile(file);
   CHECK(ResOpenFile("no such file") == -1);
   printf("res write done\n");
}
