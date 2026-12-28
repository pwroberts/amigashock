/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Fixed-point routines against plain 64-bit arithmetic. */
#include "test.h"

#define N 20000

static bool fits(int64_t v)
{
   return v >= -(int64_t)0x7fffffff && v <= 0x7fffffff;
}

/* What a division should return, and gOVResult */
static void check_div(int32_t got, int64_t num, int64_t den)
{
   int64_t want;

   if (den == 0) {
      CHECK(gOVResult == 2);
      CHECK(got == 0x7fffffff || got == -0x7fffffff);
      return;
   }
   want = num / den;
   if (fits(want)) {
      CHECK(got == want);
      CHECK(gOVResult == 0);
   } else if (want != -(int64_t)0x80000000) {
      CHECK(got == (want < 0 ? -0x7fffffff : 0x7fffffff));
      CHECK(gOVResult == 1);
   }
}

void test_fix(void)
{
   uint32_t crc = 0;
   fix s, c;

   for (int i = 0; i < N; i++) {
      int32_t a = random_fix(), b = random_fix(), d = random_fix();
      int64_t p = (int64_t)a * b;
      fix_wide w;

      CHECK(fix_mul(a, b) == (int32_t)(p >> 16));
      CHECK(fast_fix_mul_int(a, b) == (int32_t)(p >> 32));
      CHECK(fix24_mul(a, b) == (int32_t)(p >> 8));
      CHECK(fix_mul_3_3_3(a, b) == (int32_t)(p >> 29));
      CHECK(fix_mul_asm_safe(a, b) == ((int32_t)(p >> 16) == -1 && p != -65536 && (uint32_t)p != 0xffffffffu ? 0 : (int32_t)(p >> 16))
         || (int32_t)(p >> 16) == -1);
      w = fix_mul_wide_u(a, b);
      CHECK((uint32_t)w.hi == (uint32_t)((uint64_t)(uint32_t)a * (uint32_t)b >> 32));
      CHECK(w.lo == (uint32_t)a * (uint32_t)b);

      check_div(fix_div(a, b), (int64_t)a * 65536, b);
      check_div(fix_mul_div(a, b, d), p, d);
      if (d != 0) {
         ulong hi = (uint32_t)a % (uint32_t)d, rem, q;
         uint64_t n = (uint64_t)hi << 32 | (uint32_t)b;
         q = fix_div_wide_u(hi, b, d, &rem);
         CHECK(q == (uint32_t)(n / (uint32_t)d));
         CHECK(rem == (uint32_t)(n % (uint32_t)d));
      }

      if (a > 0) {
         uint32_t r = fix_sqrt(a);
         uint64_t n = (uint64_t)a << 16;
         /* it has 8 good bits after the point */
         CHECK(r < 256 || (uint64_t)(r - 256) * (r - 256) <= n);
         CHECK((uint64_t)(r + 256) * (r + 256) > n);
         crc = crc_long(crc, r);
      }
      crc = crc_long(crc, fix_div(a, b));
      crc = crc_long(crc, fix_pyth_dist(a >> 4, b >> 4));
      crc = crc_long(crc, fix_atan2(a >> 1, b >> 1));
      crc = crc_long(crc, fix_asin(a >> 15));
      crc = crc_long(crc, fix_exp(a >> 13));
      crc = crc_long(crc, fix_pow((a & 0xfffff) + 1, b >> 16));
   }
   printf("fix functions %08x\n", (unsigned)crc);

   for (int a = 0; a < 65536; a += 7) {
      fix_sincos(a, &s, &c);
      int64_t one = (int64_t)s * s + (int64_t)c * c;
      CHECK(one > 0xffe00000ll && one < 0x100200000ll);
      CHECK(fix_sin(a) == s && fix_cos(a) == c);
      crc = crc_long(crc_long(crc, s), c);
   }
   CHECK(fix_sin(0x4000) == 0x10000 && fix_cos(0) == 0x10000 && fix_cos(0x8000) == -0xfffc);
   CHECK(atofix("-12.75") == -0xcbfff && atofix("3") == 0x30000);
   printf("fix angles %08x\n", (unsigned)crc);
}
