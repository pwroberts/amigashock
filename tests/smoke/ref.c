/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Runs on the Mac: prints the checksum that main.c expects. */
#include <stdio.h>
#include "maths.h"

int main(void)
{
	int bad;
	printf("0x%08x\n", maths_sum(0, &bad));
	return 0;
}
