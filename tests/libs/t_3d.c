/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "test.h"
#include "3d.h"
#include "3dinterp.h"

/* Is anything drawn at the edge of the canvas? */
static bool touches_edge(grs_bitmap *bm)
{
   for (int x = 0; x < bm->w; x++)
      if (bm->bits[x] || bm->bits[(bm->h - 1) * bm->row + x])
         return TRUE;
   for (int y = 0; y < bm->h; y++)
      if (bm->bits[y * bm->row] || bm->bits[y * bm->row + bm->w - 1])
         return TRUE;
   return FALSE;
}

static void set_view(fix x, fix y, fix z, fixang pitch, fixang heading)
{
   g3s_vector pos;
   g3s_angvec angles = {pitch, heading, 0};

   pos.gX = x;
   pos.gY = y;
   pos.gZ = z;
   g3_start_frame();
   g3_set_view_angles(&pos, &angles, ORDER_YXZ, g3_get_zoom('X', 0x3800, grd_bm.w, grd_bm.h));
}

static void draw_objects(void)
{
   static uchar bits[64 * 50];
   grs_canvas c;
   short tex = ResOpenFile("citmat.res"), obj = ResOpenFile("obj3d.res");
   g3s_vector origin = {{{0, 0, 0}}}, light;
   int i, j, n = 0, tries;
   fix distance;
   uint32_t crc = 0;
   uchar *model;
   static uchar shades[32 * 256];       /* from black to normal */

   for (i = 0; i < 32; i++)
      memcpy(shades + 256 * i, gr_get_light_tab() + 256 * (15 - i / 2), 256);
   _g3d_light_tab = (longptr)shades;

   for (i = 0x1db, j = 0; j < 64; i++)
      if (ResInUse(i)) {
         FrameDesc *fd = (FrameDesc *)RefLock(MKREF(i, 0));
         fd->bm.bits = (uchar *)(fd + 1);
         g3_set_vtext(j, &fd->bm);
         j++;
      }
   for (j = 0; j < 32; j++)
      g3_set_vcolor(j, 32 + 6 * j);

   gr_init_canvas(&c, bits, BMT_FLAT8, 64, 50);
   for (i = 0x8fc; i <= 0x94b; i++, n++) {
      model = (uchar *)RefLock(MKREF(i, 0));
      CHECK(model != NULL);
      gr_push_canvas(&c);
      for (tries = 0, distance = 0x1000; tries < 24; tries++, distance += distance / 2) {
         memset(bits, 0, sizeof(bits));
         set_view(0, -distance / 3, -distance, 0xf800, 0);
         _g3d_light_type = n & 1 ? LT_DIFF : LT_NONE;
         _g3d_amb_light = 0x3000;
         _g3d_diff_light = 0xc000;
         light.gX = light.gY = -0x8000;
         light.gZ = -0xb504;
         g3_set_light_src(&light);
         g3_start_object_angles_xyz(&origin, 0, 0x2000 + 0x700 * n, 0, ORDER_YXZ);
         g3_eval_vec_light();
         g3_interpret_object(model);
         g3_end_object();
         g3_end_frame();
         crc = crc32(crc, bits, sizeof(bits));
         if (tries > 3 && !touches_edge(&c.bm))
            break;
      }
      CHECK(tries < 24);
      gr_pop_canvas();
      gr_ubitmap(&c.bm, n % 20 % 5 * 64, n % 20 / 5 * 50);
      ResUnlock(i);
      if (n % 20 == 19) {
         char name[16];
         sprintf(name, "objects%d", n / 20);
         frame(name);
      }
   }
   printf("objects %08x\n", (unsigned)crc);
   gr_set_fill_type(FILL_NORM);
   _g3d_light_type = LT_NONE;
   ResCloseFile(obj);
   ResCloseFile(tex);
}

/* A piece of corridor, drawn the way the game draws its walls, floors and ceilings. */
static void surface(int kind, bool lit, grs_bitmap *bm, const int xyz[4][3])
{
   g3s_phandle p[4];

   for (int i = 0; i < 4; i++) {
      g3s_vector v;
      v.gX = fix_make(xyz[i][0], 0);
      v.gY = fix_make(xyz[i][1], 0);
      v.gZ = fix_make(xyz[i][2], 0);
      p[i] = g3_transform_point(&v);
      p[i]->uv.u = i == 1 || i == 2 ? 0x100 : 0;
      p[i]->uv.v = i >= 2 ? 0x100 : 0;
      p[i]->i = (15 - xyz[i][2]) << 8;
      p[i]->p3_flags |= PF_U | PF_V | PF_I;
   }
   if (g3_check_poly_facing(p[0], p[1], p[2])) {
      if (kind == 0)
         (lit ? g3_light_floor_map : g3_draw_floor_map)(4, p, bm);
      else if (kind == 1)
         (lit ? g3_light_wall_map : g3_draw_wall_map)(4, p, bm);
      else
         (lit ? g3_light_tmap : g3_draw_tmap)(4, p, bm);
   }
   g3_free_list(4, p);
}

static void corridor(bool lit, bool general, grs_bitmap *floor, grs_bitmap *wall)
{
   gr_clear(0);
   for (int z = 10; z >= -1; z--)
      for (int x = -2; x <= 1; x++) {
         const int f[4][3] = {{x, 1, z + 1}, {x + 1, 1, z + 1}, {x + 1, 1, z}, {x, 1, z}};
         const int c[4][3] = {{x, -1, z}, {x + 1, -1, z}, {x + 1, -1, z + 1}, {x, -1, z + 1}};
         surface(general ? 2 : 0, lit, floor, f);
         surface(general ? 2 : 0, lit, floor, c);
      }
   for (int z = 10; z >= -1; z--)
      for (int y = -1; y <= 0; y++) {
         const int l[4][3] = {{-2, y, z}, {-2, y, z + 1}, {-2, y + 1, z + 1}, {-2, y + 1, z}};
         const int r[4][3] = {{2, y, z + 1}, {2, y, z}, {2, y + 1, z}, {2, y + 1, z + 1}};
         surface(general ? 2 : 1, lit, wall, l);
         surface(general ? 2 : 1, lit, wall, r);
      }
}

static void draw_corridor(void)
{
   short tex = ResOpenFile("texture.res");
   FrameDesc *a = (FrameDesc *)RefLock(MKREF(0x4f7, 0)), *b = (FrameDesc *)RefLock(MKREF(0x4f6, 0));

   a->bm.bits = (uchar *)(a + 1);
   b->bm.bits = (uchar *)(b + 1);
   set_view(0x4000, 0, 0, 0, 0);
   corridor(FALSE, FALSE, &a->bm, &b->bm);
   g3_end_frame();
   frame("corridor");
   set_view(-0x4000, 0x2000, 0, 0, 0x0c00);
   corridor(TRUE, FALSE, &a->bm, &b->bm);
   g3_end_frame();
   frame("litcorridor");
   set_view(0x4000, 0, 0, 0x0800, 0xf000);
   corridor(FALSE, TRUE, &a->bm, &b->bm);
   g3_end_frame();
   frame("tilted");
   set_view(-0x4000, 0x2000, 0, 0xfa00, 0x1400);
   corridor(TRUE, TRUE, &a->bm, &b->bm);
   CHECK(g3_end_frame() == 0);
   frame("littilted");
   ResCloseFile(tex);
}

void test_3d(void)
{
   open_screen();
   CHECK(g3_init(700, AXIS_RIGHT, AXIS_DOWN, AXIS_IN) == 700);
   draw_corridor();
   draw_objects();
   g3_shutdown();
}
