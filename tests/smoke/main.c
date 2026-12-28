/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Toolchain smoke test. Prints facts and results, shows a 256-colour AGA screen
   and reads it back into PROGDIR:screen.ppm. Returns 0 if everything passed. */
#include <stdio.h>
#include <exec/execbase.h>
#include <exec/memory.h>
#include <graphics/gfxbase.h>
#include <intuition/screens.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include "maths.h"

#define W 320
#define H 200
#define EXPECT 0xfc409670UL /* from ref.c */

int32_t fix_mul_asm(int32_t a, int32_t b);
int cxx_check(void);

static int fails;

static void check(const char *what, int ok)
{
	printf("%s: %s\n", ok ? "ok" : "FAILED", what);
	if (!ok) fails++;
}

static void maths(void)
{
	int bad;
	uint32_t sum = maths_sum(fix_mul_asm, &bad);
	printf("maths checksum 0x%08lx\n", (unsigned long)sum);
	check("vasm fix_mul equals C fix_mul", bad == 0);
	check("checksum equals the Mac's", sum == EXPECT);
}

static void screen(void)
{
	static UBYTE row[W + 16], rgb[W * 3];
	static ULONG pal[256 * 3 + 2], cm[256 * 3];
	struct Screen *s;
	struct RastPort tmp;
	struct BitMap *bm;
	FILE *f;
	int x, y, i, bad = 0;

	pal[0] = 256UL << 16;
	for (i = 0; i < 256; i++) {
		pal[1 + i * 3] = i * 0x01010101UL;
		pal[2 + i * 3] = ((i * 4) & 255) * 0x01010101UL;
		pal[3 + i * 3] = (255 - i) * 0x01010101UL;
	}
	s = OpenScreenTags(NULL, SA_Width, W, SA_Height, H, SA_Depth, 8,
		SA_DisplayID, LORES_KEY, SA_Quiet, TRUE, SA_ShowTitle, FALSE,
		SA_Colors32, (ULONG)pal, TAG_DONE);
	check("open a 320x200 screen in 256 colours",
		s && GetBitMapAttr(s->RastPort.BitMap, BMA_DEPTH) == 8);
	if (!s) return;
	bm = AllocBitMap(W + 16, 1, 8, 0, NULL);
	if (!bm) {
		check("allocate a bitmap", 0);
		CloseScreen(s);
		return;
	}
	tmp = s->RastPort;
	tmp.Layer = NULL;
	tmp.BitMap = bm;
	for (y = 0; y < H; y++) {
		for (x = 0; x < W; x++) row[x] = x ^ y;
		WritePixelLine8(&s->RastPort, 0, y, W, row, &tmp);
	}
	/* Read back the pixels and the palette, so the picture is what the OS has. */
	GetRGB32(s->ViewPort.ColorMap, 0, 256, cm);
	f = fopen("PROGDIR:screen.ppm", "wb");
	check("create screen.ppm", f != NULL);
	if (f) fprintf(f, "P6 %d %d 255\n", W, H);
	for (y = 0; y < H; y++) {
		ReadPixelLine8(&s->RastPort, 0, y, W, row, &tmp);
		for (x = 0; x < W; x++) {
			if (row[x] != (UBYTE)(x ^ y)) bad++;
			for (i = 0; i < 3; i++) rgb[x * 3 + i] = cm[row[x] * 3 + i] >> 24;
		}
		if (f) fwrite(rgb, 1, sizeof rgb, f);
	}
	if (f) fclose(f);
	check("pixels read back from the screen", bad == 0);
	Delay(50);
	WaitBlit();
	FreeBitMap(bm);
	CloseScreen(s);
}

int main(void)
{
	UWORD a = SysBase->AttnFlags;
	int aga = (GfxBase->ChipRevBits0 & GFXF_AA_ALICE) != 0;
	const char *cpu = a & 0x80 ? "68060" : a & AFF_68040 ? "68040" :
		a & AFF_68030 ? "68030" : a & AFF_68020 ? "68020" : "68000/010";

	printf("build %s, Kickstart %d.%d, CPU %s, FPU %s, AGA %s\n", BUILD_CPU,
		SysBase->LibNode.lib_Version, SysBase->SoftVer, cpu,
		a & (AFF_68881 | AFF_68882 | AFF_FPU40) ? "yes" : "no",
		aga ? "yes" : "no");
	printf("free memory: %lu KB chip, %lu KB fast\n",
		AvailMem(MEMF_CHIP) >> 10, AvailMem(MEMF_FAST) >> 10);
	check("AGA chipset", aga);
	check("C++ constructor, virtual call and new", cxx_check() == 42);
	maths();
	screen();
	printf("SMOKE TEST %s\n", fails ? "FAILED" : "PASSED");
	return fails ? 20 : 0;
}
