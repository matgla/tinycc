#include <stdio.h>

/* docs/bugs/asm-cbz-forward-label-addend-dropped.md:
   cbz/cbnz to a forward `label+N` must branch to N bytes past the label,
   not to the label itself.  The addend is a REL relocation, so it must be
   carried in the instruction's i:imm5 field for R_ARM_THM_JUMP6. */

/* cbz taken (a == 0): land on the `adds #100` two bytes past 7:, so r = 100.
   Not taken: +1, +10, +100 = 111. */
__attribute__((noinline)) int f_cbz_addend2(int a)
{
  int r;
#ifdef __arm__
  __asm__ volatile("movs %0, #0\n\t"
                   "cbz %1, 7f + 2\n\t"
                   "adds %0, %0, #1\n"
                   "7:\n\t"
                   "adds %0, %0, #10\n\t"
                   "adds %0, %0, #100\n"
                   : "=&l"(r) : "l"(a) : "cc");
#else
  r = a ? 111 : 100;
#endif
  return r;
}

/* cbnz taken (a != 0): land on the `adds #100` two bytes past 8:, so r = 100.
   Not taken (a == 0): fall through +1, +10, +100 = 111. */
__attribute__((noinline)) int f_cbnz_addend2(int a)
{
  int r;
#ifdef __arm__
  __asm__ volatile("movs %0, #0\n\t"
                   "cbnz %1, 8f + 2\n\t"
                   "adds %0, %0, #1\n"
                   "8:\n\t"
                   "adds %0, %0, #10\n\t"
                   "adds %0, %0, #100\n"
                   : "=&l"(r) : "l"(a) : "cc");
#else
  r = a ? 100 : 111;
#endif
  return r;
}

/* Plain forward label, no addend: taken lands on `adds #10`, so r = 110;
   not taken adds the #1 first, so r = 111. */
__attribute__((noinline)) int f_cbz_plain(int a)
{
  int r;
#ifdef __arm__
  __asm__ volatile("movs %0, #0\n\t"
                   "cbz %1, 9f\n\t"
                   "adds %0, %0, #1\n"
                   "9:\n\t"
                   "adds %0, %0, #10\n\t"
                   "adds %0, %0, #100\n"
                   : "=&l"(r) : "l"(a) : "cc");
#else
  r = a ? 111 : 110;
#endif
  return r;
}

/* cbz taken (a == 0): land four bytes past 10:, on the `adds #1000`,
   so r = 1000.  Not taken: +1, +10, +100, +1000 = 1111. */
__attribute__((noinline)) int f_cbz_addend4(int a)
{
  int r;
#ifdef __arm__
  __asm__ volatile("movs %0, #0\n\t"
                   "cbz %1, 10f + 4\n\t"
                   "adds %0, %0, #1\n"
                   "10:\n\t"
                   "adds %0, %0, #10\n\t"
                   "adds %0, %0, #100\n\t"
                   "adds %0, %0, #1000\n"
                   : "=&l"(r) : "l"(a) : "cc");
#else
  r = a ? 1111 : 1000;
#endif
  return r;
}

/* cbz taken (a == 0): land 64 bytes past 11: -- the i bit of the
   i:imm5 field is set in the addend -- on the `adds #255`, so r = 255.
   Not taken: +1, then 32 `adds #0`, then +255 = 256. */
__attribute__((noinline)) int f_cbz_addend64(int a)
{
  int r;
#ifdef __arm__
  __asm__ volatile("movs %0, #0\n\t"
                   "cbz %1, 11f + 64\n\t"
                   "adds %0, %0, #1\n"
                   "11:\n\t"
                   "adds %0, %0, #0\n\t"
                   "adds %0, %0, #0\n\t"
                   "adds %0, %0, #0\n\t"
                   "adds %0, %0, #0\n\t"
                   "adds %0, %0, #0\n\t"
                   "adds %0, %0, #0\n\t"
                   "adds %0, %0, #0\n\t"
                   "adds %0, %0, #0\n\t"
                   "adds %0, %0, #0\n\t"
                   "adds %0, %0, #0\n\t"
                   "adds %0, %0, #0\n\t"
                   "adds %0, %0, #0\n\t"
                   "adds %0, %0, #0\n\t"
                   "adds %0, %0, #0\n\t"
                   "adds %0, %0, #0\n\t"
                   "adds %0, %0, #0\n\t"
                   "adds %0, %0, #0\n\t"
                   "adds %0, %0, #0\n\t"
                   "adds %0, %0, #0\n\t"
                   "adds %0, %0, #0\n\t"
                   "adds %0, %0, #0\n\t"
                   "adds %0, %0, #0\n\t"
                   "adds %0, %0, #0\n\t"
                   "adds %0, %0, #0\n\t"
                   "adds %0, %0, #0\n\t"
                   "adds %0, %0, #0\n\t"
                   "adds %0, %0, #0\n\t"
                   "adds %0, %0, #0\n\t"
                   "adds %0, %0, #0\n\t"
                   "adds %0, %0, #0\n\t"
                   "adds %0, %0, #0\n\t"
                   "adds %0, %0, #0\n\t"
                   "adds %0, %0, #255\n"
                   : "=&l"(r) : "l"(a) : "cc");
#else
  r = a ? 256 : 255;
#endif
  return r;
}

int main(void)
{
  printf("%d\n", f_cbz_addend2(0));
  printf("%d\n", f_cbz_addend2(1));
  printf("%d\n", f_cbnz_addend2(0));
  printf("%d\n", f_cbnz_addend2(1));
  printf("%d\n", f_cbz_plain(0));
  printf("%d\n", f_cbz_plain(1));
  printf("%d\n", f_cbz_addend4(0));
  printf("%d\n", f_cbz_addend4(1));
  printf("%d\n", f_cbz_addend64(0));
  printf("%d\n", f_cbz_addend64(1));
  return 0;
}
