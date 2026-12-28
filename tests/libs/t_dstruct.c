/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "test.h"
#include "hash.h"
#include "llist.h"
#include "pqueue.h"
#include "array.h"
#include "rect.h"

typedef struct {int key, value;} Pair;
typedef struct {llist node; int value;} Node;

static int hash_pair(void *e) { return ((Pair *)e)->key * 31; }
static int equ_pair(void *a, void *b) { return ((Pair *)a)->key - ((Pair *)b)->key; }
static int less(void *a, void *b) { return *(int *)a - *(int *)b; }

void test_dstruct(void)
{
   Hashtable h;
   PQueue q;
   Array arr;
   LlistHead list;
   Pair pair, *found;
   Node *node;
   int i, value, last, index;
   LGRect r1 = {{0, 0}, {10, 20}}, r2 = {{5, -5}, {15, 8}}, r;
   uint32_t crc = 0;

   CHECK(hash_init(&h, sizeof(Pair), 7, hash_pair, equ_pair) == OK);
   for (i = 0; i < 500; i++) {
      pair.key = i * 3;
      pair.value = i;
      CHECK(hash_set(&h, &pair) == OK);
   }
   for (i = 0; i < 500; i += 2) {
      pair.key = i * 3;
      CHECK(hash_delete(&h, &pair) == OK);
   }
   for (i = 0; i < 1500; i++) {
      pair.key = i;
      found = NULL;
      CHECK(hash_lookup(&h, &pair, (void **)&found) == OK);
      if (i % 6 == 3)
         CHECK(found != NULL && found->value == i / 3);
      else
         CHECK(found == NULL);
   }
   CHECK(hash_destroy(&h) == OK);

   CHECK(pqueue_init(&q, 4, sizeof(int), less, TRUE) == OK);
   for (i = 0; i < 300; i++) {
      value = random_long() >> 8;
      CHECK(pqueue_insert(&q, &value) == OK);
   }
   for (last = INT_MIN, i = 0; i < 300; i++) {
      CHECK(pqueue_extract(&q, &value) == OK);
      CHECK(value >= last);
      crc = crc_long(crc, last = value);
   }
   CHECK(pqueue_extract(&q, &value) != OK);
   CHECK(pqueue_destroy(&q) == OK);

   CHECK(array_init(&arr, sizeof(int), 2) == OK);
   for (i = 0; i < 50; i++) {
      CHECK(array_newelem(&arr, &index) == OK && index == i);
      ((int *)arr.vec)[index] = i;
   }
   CHECK(array_dropelem(&arr, 7) == OK);
   CHECK(((int *)arr.vec)[49] == 49);
   CHECK(array_newelem(&arr, &index) == OK && index == 7);
   CHECK(array_destroy(&arr) == OK);

   LlistInit(&list, sizeof(Node), 8);
   for (i = 0; i < 30; i++) {
      node = (Node *)(i & 1 ? LlistAddHead(&list) : LlistAddTail(&list));
      CHECK(node != NULL);
      node->value = i;
   }
   CHECK(((Node *)llist_head(&list))->value == 29 && ((Node *)llist_tail(&list))->value == 28);
   LlistFree(&list, llist_head(&list));
   CHECK(((Node *)llist_head(&list))->value == 27);
   CHECK(LlistNumNodes(&list) == 29);
   LlistDestroy(&list);

   CHECK(RectSect(&r1, &r2, &r) && r.ul.x == 5 && r.ul.y == 0 && r.lr.x == 10 && r.lr.y == 8);
   RectUnion(&r1, &r2, &r);
   CHECK(r.ul.x == 0 && r.ul.y == -5 && r.lr.x == 15 && r.lr.y == 20);
   printf("dstruct %08x\n", (unsigned)crc);
}
