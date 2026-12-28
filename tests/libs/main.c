/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "test.h"

int failures;
const char *data_dir;

void check_failed(const char *what, const char *file, int line)
{
   if (++failures <= 50)
      printf("FAILED %s:%d: %s\n", file, line, what);
}

uint32_t crc32(uint32_t crc, const void *data, size_t n)
{
   static uint32_t table[256];
   const uint8_t *p = (const uint8_t *)data;

   if (table[1] == 0)
      for (int i = 0; i < 256; i++) {
         uint32_t c = i;
         for (int j = 0; j < 8; j++)
            c = c & 1 ? c >> 1 ^ 0xedb88320u : c >> 1;
         table[i] = c;
      }
   crc = ~crc;
   for (; n > 0; n--)
      crc = table[(crc ^ *p++) & 255] ^ crc >> 8;
   return ~crc;
}

uint32_t crc_long(uint32_t crc, int32_t value)
{
   uint8_t b[4] = {(uint8_t)(value >> 24), (uint8_t)(value >> 16), (uint8_t)(value >> 8), (uint8_t)value};

   return crc32(crc, b, 4);
}

int32_t random_long(void)
{
   static uint32_t x = 2463534242u;

   x ^= x << 13;
   x ^= x >> 17;
   x ^= x << 5;
   return (int32_t)x;
}

int32_t random_fix(void)
{
   static const int32_t special[] = {
      0, 1, -1, 0xffff, 0x10000, -0x10000, 0x7fffffff, (int32_t)0x80000000, (int32_t)0x80000001, 0x8000, 0xffff0000};
   uint32_t r = random_long();

   if (r % 16 == 0)
      return special[(r >> 8) % 11];
   return random_long() >> (r >> 8) % 32;
}

/* Names of resource files, one on a line */
static void test_list(const char *path)
{
   char name[64], *names[1] = {name};
   FILE *f = fopen(path, "r");

   CHECK(f != NULL);
   while (f != NULL && fgets(name, sizeof(name), f) != NULL) {
      name[strcspn(name, "\r\n")] = 0;
      test_res_files(1, names);
   }
   if (f != NULL)
      fclose(f);
}

/* libtest data-directory [resource files... or @file with their names] */
int main(int argc, char **argv)
{
   if (argc < 2) {
      printf("usage: libtest data-directory [resource files...]\n");
      return 20;
   }
   setvbuf(stdout, NULL, _IOLBF, 1024);
   data_dir = argv[1];
   test_fix();
   test_dstruct();
   ResInit();
   ResAddPath(data_dir);
   test_res_write();
   if (argc == 3 && argv[2][0] == '@')
      test_list(argv[2] + 1);
   else
      test_res_files(argc - 2, argv + 2);
   test_2d();
   test_3d();
   ResTerm();
   printf(failures ? "LIBRARY TESTS FAILED: %d\n" : "LIBRARY TESTS PASSED\n", failures);
   return failures ? 10 : 0;
}
