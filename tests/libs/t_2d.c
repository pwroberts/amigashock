/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "test.h"
#include "memdev.h"

#define W 320
#define H 200

uchar screen[W * H];
static uchar palette[768];
static uchar shade[256 * 16];
static uchar unpack[70000];
static uchar inverse[32768];

static void read_file(const char *name, void *buf, long size)
{
   char path[256];
   FILE *f;

   sprintf(path, "%s/%s", data_dir, name);
   f = fopen(path, "rb");
   CHECK(f != NULL);
   if (f != NULL) {
      CHECK((long)fread(buf, 1, size, f) == size);
      fclose(f);
   }
}

void open_screen(void)
{
   static grs_screen *s;
   short file;

   if (s != NULL) {
      gr_set_screen(s);
      return;
   }
   gr_set_memory_screen(screen, W);
   CHECK(gr_init() == 0);
   gr_set_mode(GRM_320x200x8, TRUE);
   s = gr_alloc_screen(W, H);
   CHECK(s != NULL && s->bm.row == W);
   gr_set_screen(s);

   file = ResOpenFile("gamepal.res");
   CHECK(ResExtract(0x2bc, palette) == palette);
   ResCloseFile(file);
   gr_set_pal(0, 256, palette);
   read_file("shadtabl.dat", shade, sizeof(shade));
   gr_set_light_tab(shade);
   gr_set_unpack_buf(unpack);
   read_file("ipal.dat", inverse, sizeof(inverse));
   grd_ipal = inverse;
}

/* Saved as a PCX-like raw file that tools/libs_test.py turns into a picture. */
void frame(const char *name)
{
   char path[64];
   FILE *f;

   printf("frame %s %08x\n", name, (unsigned)crc32(0, screen, sizeof(screen)));
   sprintf(path, "%s.raw", name);
   f = fopen(path, "wb");
   CHECK(f != NULL);
   if (f != NULL) {
      CHECK(fwrite(grd_memory_pal, 1, 768, f) == 768);
      CHECK(fwrite(screen, 1, sizeof(screen), f) == sizeof(screen));
      fclose(f);
   }
   memset(screen, 0, sizeof(screen));
}

static grs_bitmap *image(Ref ref)
{
   FrameDesc *fd = (FrameDesc *)RefLock(ref);

   CHECK(fd != NULL);
   fd->bm.bits = (uchar *)(fd + 1);
   return &fd->bm;
}

static void corner(grs_vertex *v, int x, int y, int u, int w, int i)
{
   v->x = fix_make(x, 0) + 0x4000;
   v->y = fix_make(y, 0) + 0x6000;
   v->u = fix_make(u, 0);
   v->v = fix_make(w, 0);
   v->w = FIX_UNIT;
   v->i = i << 8;
}

void test_2d(void)
{
   short tex, art, scr, side;
   grs_bitmap *wall, *hand, *sprite;
   grs_font *font;
   grs_vertex v[5], *vp[5] = {v, v + 1, v + 2, v + 3, v + 4};
   uchar clut[256];
   short w, h;
   int i, j;
   char text[80];

   open_screen();
   tex = ResOpenFile("texture.res");
   art = ResOpenFile("objart2.res");
   scr = ResOpenFile("gamescr.res");
   side = ResOpenFile("handart.res");
   wall = image(MKREF(0x4f6, 0));
   hand = image(MKREF(0x2a7, 0));
   sprite = image(MKREF(0x578, 0));
   CHECK(sprite->type == BMT_RSD8 && hand->type == BMT_FLAT8);
   for (i = 0; i < 256; i++)
      clut[i] = shade[8 * 256 + i];

   /* a whole packed screen */
   gr_ubitmap(image(MKREF(0x543, 0)), 0, 0);
   frame("screen");

   /* lines, boxes and pixels, on and off the screen */
   for (i = 0; i < 64; i++) {
      fix s, c;
      fix_sincos(i << 10, &s, &c);
      gr_set_fcolor(i + 32);
      gr_fix_line(fix_make(80, 0), fix_make(50, 0), fix_make(80, 0) + 120 * c, fix_make(50, 0) + 120 * s);
      gr_int_line(240 + i, 10, 200, 90 - i);
      gr_fix_sline(fix_make(160, 0), fix_make(100 + i, 0), i << 13, fix_make(400, 0), fix_make(60 + 3 * i, 0), 0xf0000 - (i << 13));
      gr_fix_cline(fix_make(10, 0), fix_make(110 + i, 0), gr_bind_rgb(255, 0, 0), fix_make(150, 0), fix_make(180 - i, 0), gr_bind_rgb(0, 4 * i, 255));
   }
   for (i = 0; i < 10; i++) {
      gr_set_fcolor(80 + i);
      gr_rect(290 + 5 * i, -20 + 9 * i, 310 + 5 * i, -5 + 9 * i);
      gr_box(-10 + 6 * i, 180 + 2 * i, 20 + 6 * i, 195 + 2 * i);
      gr_hline(-5, 100 + i, 5 + i);
      gr_vline(315, 185 + i, 230);
      gr_set_pixel(200, 150 + 2 * i, 195);
   }
   CHECK(gr_get_pixel(150, 195) == 200);
   CHECK(gr_set_pixel(1, 320, 0) != CLIP_NONE);
   frame("lines");

   /* polygons in the fill types */
   for (i = 0; i < 4; i++) {
      static const int fills[] = {FILL_NORM, FILL_CLUT, FILL_XOR, FILL_SOLID};
      if (i > 0)
         gr_bitmap(wall, 80 * i, 30);
      gr_set_fill_type(fills[i]);
      gr_set_fill_parm(i == 1 ? (longptr)clut : i == 2 ? 0x55 : 77);
      corner(&v[0], 80 * i + 10, 5, 0, 0, 0);
      corner(&v[1], 80 * i + 70, 25, 0, 0, 0x300);
      corner(&v[2], 80 * i + 60, 90, 0, 0, 0xf00);
      corner(&v[3], 80 * i + 30, 95, 0, 0, 0x800);
      corner(&v[4], 80 * i - 5, 50, 0, 0, 0x100);
      gr_poly(100 + i, 5, vp);
      gr_set_fcolor(150);
      gr_rect(80 * i + 40, 0, 80 * i + 50, 100);
      gr_set_fill_type(FILL_NORM);
      for (j = 0; j < 5; j++)
         v[j].y += fix_make(105, 0), v[j].i = v[j].i * 1 + 0x20000;
      gr_set_fcolor(120);
      gr_spoly(120, 5, vp);
   }
   for (j = 0; j < 5; j++) {
      v[j].u = (j * 63) << 16 | 0x100;
      v[j].v = 200 << 16;
      v[j].w = (255 - j * 60) << 16;
      v[j].x -= fix_make(120, 0);
   }
   gr_cpoly(0, 5, vp);
   frame("polygons");

   /* bitmaps: plain, clipped, flipped, scaled, shaded, translucent */
   gr_bitmap(wall, -40, -30);
   gr_clut_bitmap(wall, 250, -30, clut);
   gr_hflip_bitmap(hand, 90, 5);
   gr_bitmap(hand, 170, 5);
   gr_clut_hflip_bitmap(hand, -20, 175, clut);
   gr_scale_bitmap(wall, 100, 50, 60, 45);
   gr_scale_bitmap(hand, 170, 50, 200, 60);
   gr_clut_scale_bitmap(wall, 280, 150, 90, 90, clut);
   gr_bitmap(sprite, 10, 105);
   gr_bitmap(sprite, -15, 130);
   gr_scale_bitmap(sprite, 60, 100, 90, 130);
   gr_clut_bitmap(sprite, 160, 120, clut);
   gr_clut_scale_bitmap(sprite, 210, 110, 60, 40, clut);
   gr_set_cliprect(215, 155, 260, 190);
   gr_bitmap(sprite, 200, 140);
   gr_scale_bitmap(wall, 230, 160, 256, 256);
   gr_set_cliprect(0, 0, W, H);
   gr_set_fcolor(255);
   frame("bitmaps");

   /* doubled, which needs the blending tables */
   CHECK(gr_init_blend(1));
   {
      grs_bitmap dst = grd_bm;
      gr_double_v_ubitmap(hand, NULL);
      dst.bits += 100 * W;
      gr_smooth_double_h_ubitmap(hand, &dst);
      dst.bits += 160;
      gr_smooth_double_hv_ubitmap(hand, &dst);
      CHECK(dst.row == W);
   }
   frame("doubled");

   /* straight texture maps, with and without light */
   for (i = 0; i < 4; i++) {
      corner(&v[0], 80 * i + 5, 5, 0, 0, 0x100);
      corner(&v[1], 80 * i + 75 + 10 * i, 15, 127, 0, 0x500);
      corner(&v[2], 80 * i + 65, 90, 127, 127, 0xe80);
      corner(&v[3], 80 * i - 5, 70, 0, 127, 0x880);
      if (i == 0)
         gr_lin_map(wall, 4, vp);
      else if (i == 1)
         gr_clut_lin_map(wall, 4, vp, clut);
      else if (i == 2)
         gr_lit_lin_map(wall, 4, vp);
      else
         gr_per_map(wall, 4, vp);
      for (j = 0; j < 4; j++) {
         v[j].y += fix_make(100, 0);
         v[j].u = v[j].u ? fix_make(hand->w - 1, 0) : 0;
         v[j].v = v[j].v ? fix_make(hand->h - 1, 0) : 0;
      }
      if (i == 0)
         gr_lin_map(hand, 4, vp);
      else if (i == 1)
         gr_clut_lin_map(hand, 4, vp, clut);
      else if (i == 2)
         gr_lit_lin_map(hand, 4, vp);
      else
         gr_lit_per_map(hand, 4, vp);
   }
   frame("maps");

   /* every font */
   for (i = 0x25a, j = 0; i < 0x740; i++) {
      if (!ResInUse(i) || ResType(i) != RTYPE_FONT)
         continue;
      font = (grs_font *)ResLock(i);
      gr_set_font(font);
      gr_set_fcolor(40 + j);
      sprintf(text, "%x Citadel Station 0123", i);
      if (font->min > 32 || font->max < 122)
         strcpy(text, "0123");
      gr_string_size(text, &w, &h);
      printf("font %x: %d-%d %d x %d\n", i, font->min, font->max, w, h);
      gr_string(text, j & 1 ? 160 : -3, j / 2 * 24);
      if (j == 0) {
         gr_scale_string(text, 10, 170, 300, 40);
         gr_font_string_wrap(font, text, 50);
         gr_string(text, 280, 100);
         gr_font_string_unwrap(text);
         CHECK(strlen(text) == 24);
      }
      j++;
      ResUnlock(i);
   }
   frame("fonts");

   /* canvases, reading pixels back, and translucency tables */
   {
      static uchar bits[100 * 60];
      grs_canvas c, sub;
      gr_init_canvas(&c, bits, BMT_FLAT8, 100, 60);
      gr_init_sub_canvas(&c, &sub, 20, 10, 50, 40);
      gr_push_canvas(&c);
      gr_clear(33);
      gr_bitmap(wall, 0, 0);
      gr_set_canvas(&sub);
      gr_bitmap(hand, -5, 3);
      CHECK(gr_get_pixel(3, 3) == bits[13 * 100 + 23]);
      gr_pop_canvas();
      gr_bitmap(&c.bm, 10, 10);
      gr_scale_bitmap(&c.bm, 120, 10, 190, 120);
      gr_make_tluc8_table(250, fix_make(0, 0x5000), fix_make(0, 0x8000), gr_bind_rgb(0, 255, 0));
      printf("translucency %08x\n", (unsigned)crc32(0, tluc8tab[250], 256));
      c.bm.type = BMT_TLUC8;
      memset(bits, 250, 3000);
      gr_bitmap(&c.bm, 150, 60);
   }
   frame("canvases");

   ResCloseFile(side);
   ResCloseFile(scr);
   ResCloseFile(art);
   ResCloseFile(tex);
}
