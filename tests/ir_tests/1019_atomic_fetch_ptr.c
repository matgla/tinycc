/* __atomic_add_fetch / __atomic_fetch_sub / __atomic_fetch_add /
   __atomic_sub_fetch on a pointer object. gcc and clang perform the add/sub
   fetch forms "as if the operands were of the uintptr_t type": the object is
   a pointer-sized unsigned integer, added/subtracted unscaled (not scaled by
   the pointee size), and the result is the pointer type. tcc rejected the
   pointer operand in the front end ("integral or integer-sized pointer target
   type expected"). Run as is they call the runtime helpers (armv8m_atomic.S);
   under -minline-atomics (test_qemu.py's inline atomics group) each is an
   LDREX/STREX loop -- both must agree, and the add/sub must stay unscaled. */
#include <stdio.h>

#define SEQ_CST 5
#define RELAXED 0

int g[8];
int *gp = g + 2;

int main(void)
{
  /* The report's reproducer, unchanged: add_fetch returns the new value,
     fetch_sub the old one, both unscaled. */
  int *r = __atomic_add_fetch(&gp, 4, __ATOMIC_SEQ_CST);
  int *s = __atomic_fetch_sub(&gp, 4, __ATOMIC_SEQ_CST);
  printf("%d %d %d\n", (int)((char *)r - (char *)g), (int)((char *)s - (char *)g), (int)((char *)gp - (char *)g));

  /* All four forms on int*, each step unscaled. */
  gp = g;
  int *f1 = __atomic_fetch_add(&gp, 3, SEQ_CST); /* old value: 0 */
  int *f2 = __atomic_sub_fetch(&gp, 1, SEQ_CST); /* new value: 2 */
  int *f3 = __atomic_add_fetch(&gp, 5, RELAXED); /* new value: 7 */
  int *f4 = __atomic_fetch_sub(&gp, 2, SEQ_CST); /* old value: 7 */
  printf("int*: %d %d %d %d gp=%d\n", (int)((char *)f1 - (char *)g),
         (int)((char *)f2 - (char *)g), (int)((char *)f3 - (char *)g),
         (int)((char *)f4 - (char *)g), (int)((char *)gp - (char *)g));

  /* int ** operand (the report's second program): the object holds a
     pointer, so +1 moves one byte, not one element. */
  int *arr[4];
  for (int i = 0; i < 4; i++)
    arr[i] = g + i;
  int **pp = arr;
  int **o1 = __atomic_add_fetch(&pp, 1, SEQ_CST); /* new value */
  int **o2 = __atomic_fetch_sub(&pp, 1, SEQ_CST); /* old value */
  printf("int**: %d %d pp=%d\n", (int)((char *)o1 - (char *)arr),
         (int)((char *)o2 - (char *)arr), (int)((char *)pp - (char *)arr));

  /* void * operand. */
  void *vp = g;
  void *v1 = __atomic_fetch_add(&vp, 7, SEQ_CST); /* old value: 0 */
  printf("void*: %d vp=%d\n", (int)((char *)v1 - (char *)g), (int)((char *)vp - (char *)g));

  /* The same ops on an integer object still work (the fix must not
     disturb them): fetch returns the old value, *_fetch the new one. */
  static int w = 10;
  int i1 = __atomic_fetch_add(&w, 5, SEQ_CST); /* old value: 10 */
  int i2 = __atomic_add_fetch(&w, 3, SEQ_CST); /* new value: 18 */
  int i3 = __atomic_fetch_sub(&w, 2, RELAXED); /* old value: 18 */
  printf("int: %d %d %d w=%d\n", i1, i2, i3, w);

  return 0;
}