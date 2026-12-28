/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The same sums on the Amiga and on the Mac (tests/smoke/ref.c). */
#include <stdint.h>

static uint32_t seed = 12345;

static int32_t rnd(void)
{
	seed = seed * 1103515245u + 12345;
	return (int32_t)(seed ^ (seed >> 15));
}

static uint32_t maths_sum(int32_t (*mul)(int32_t, int32_t), int *bad)
{
	uint32_t sum = 0;
	int i;

	*bad = 0;
	for (i = 0; i < 20000; i++) {
		int32_t a = rnd(), b = rnd() >> (i & 15);
		int32_t c = (int32_t)(((int64_t)a * b) >> 16);
		int32_t d = (int32_t)(((int64_t)(a >> 8) * 65536) / (b | 0x10000));
		if (mul && mul(a, b) != c) ++*bad;
		sum = sum * 31 + (uint32_t)c + (uint32_t)d;
	}
	return sum;
}
