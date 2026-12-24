#include <stdio.h>

typedef int v4 __attribute__((vector_size(16)));

/* Nested function writes every element of a const-init vector; a later
 * __builtin_shuffle must see the written values, not the initializer. */
__attribute__((noinline)) void vec_write(int k)
{
  v4 m = {0, 1, 2, 3};
  auto void set(void);
  void set(void)
  {
    m[0] = k;
    m[1] = k - 1;
    m[2] = k - 2;
    m[3] = k - 3;
  }
  set();
  v4 v = {10, 20, 30, 40};
  v4 r = __builtin_shuffle(v, m);
  printf("%d %d %d %d\n", r[0], r[1], r[2], r[3]);
}

/* Nested function writes one element of a const-init int array; a later
 * vector load of the whole array must see the written value. */
__attribute__((noinline)) void arr_write(int x)
{
  int a[4] = {1, 2, 3, 4};
  void bump(void) { a[0] = x; }
  bump();
  v4 r = *(v4 *)a + *(v4 *)a;
  printf("%d %d\n", r[0], r[1]);
}

/* Nested function writes through an element address of a const-init array. */
__attribute__((noinline)) void arr_write_elem(int x)
{
  int a[4] = {1, 2, 3, 4};
  void bump(void) { a[1] = x; }
  bump();
  v4 r = *(v4 *)a + *(v4 *)a;
  printf("%d %d\n", r[0], r[1]);
}

/* Control: nested function only reads the const-init vector. */
__attribute__((noinline)) void vec_read_only(void)
{
  v4 m = {0, 1, 2, 3};
  auto int total(void);
  int total(void) { return m[0] + m[1] + m[2] + m[3]; }
  printf("%d\n", total());
}

/* Control: nested function defined but never called. */
__attribute__((noinline)) void vec_not_called(void)
{
  v4 m = {0, 1, 2, 3};
  void set(void) { m[0] = 99; }
  (void)set;
  printf("%d %d\n", m[0], m[3]);
}

/* Control: no initializer -- elements assigned one by one. */
__attribute__((noinline)) void arr_no_init(int x)
{
  int a[4];
  a[0] = 1;
  a[1] = 2;
  a[2] = 3;
  a[3] = 4;
  void bump(void) { a[0] = x; }
  bump();
  v4 r = *(v4 *)a + *(v4 *)a;
  printf("%d %d\n", r[0], r[1]);
}

int main(void)
{
  vec_write(3);
  arr_write(100);
  arr_write_elem(50);
  vec_read_only();
  vec_not_called();
  arr_no_init(200);
  return 0;
}
