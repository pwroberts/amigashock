/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Tests for the libraries. The same program runs on the Mac and on the Amiga, and
   prints the same text on both, except for the `res' lines (see tools/libs_test.py). */

#ifndef TEST_H
#define TEST_H

#include "lg.h"
#include "fix.h"
#include "2d.h"
#include "res.h"
#include "2dres.h"

extern int failures;
extern const char *data_dir;

#define CHECK(x) do { if (!(x)) check_failed(#x, __FILE__, __LINE__); } while (0)
void check_failed(const char *what, const char *file, int line);

uint32_t crc32(uint32_t crc, const void *data, size_t n);     /* start with 0 */
uint32_t crc_long(uint32_t crc, int32_t value);               /* same in either byte order */

/* Repeatable random numbers, with many small, large and special ones. */
int32_t random_long(void);
int32_t random_fix(void);

void test_fix(void);
void test_dstruct(void);
void test_res_files(int n, char **names);
void test_res_write(void);
void test_2d(void);
void test_3d(void);

/* The 320 x 200 screen that the drawing tests use. */
extern uchar screen[];
void open_screen(void);
void frame(const char *name);          /* print its checksum, save it, clear it */

#endif
