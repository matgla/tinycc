/* docs/bugs/asm-output-narrow-lvalue-stored-as-word.md: an inline asm
 * output to a char/short lvalue was stored as a whole 32-bit word, and a
 * bit-field output over its whole containing word, overwriting neighbours.
 * Also a "+r" output bound to a struct char/short member. */
#include <stdio.h>

__attribute__((noinline)) void f(unsigned char *c, short *s, int v)
{
#ifdef __arm__
  asm volatile("" : "=r"(*c) : "0"(v));
  asm volatile("" : "=r"(*s) : "0"(v));
#else
  *c = (unsigned char)v;
  *s = (short)v;
#endif
}

__attribute__((noinline)) void f_int(int *p, int v)
{
#ifdef __arm__
  asm volatile("" : "=r"(*p) : "0"(v));
#else
  *p = v;
#endif
}

struct pair8 { signed char a; signed char b; };
struct pair16 { short a; short b; };

__attribute__((noinline)) static int narrow_char_store(signed char v)
{
    struct pair8 p;
    p.a = v;
    p.b = 0x7f;
#ifdef __arm__
    __asm__ volatile("" : "+r"(p.a) : : );
#endif
    return (unsigned char)p.a + 256u * (unsigned char)p.b;
}

__attribute__((noinline)) static int narrow_short_store(short v)
{
    struct pair16 p;
    p.a = v;
    p.b = (short)0x1234;
#ifdef __arm__
    __asm__ volatile("" : "+r"(p.a) : : );
#endif
    return (unsigned short)p.a + 65536u * (unsigned short)p.b;
}

struct bf { unsigned int a : 5; unsigned int b : 20; unsigned int c : 7; };

__attribute__((noinline)) void f_bf(struct bf *s, int v)
{
    s->b = 77;
    s->c = 42;
#ifdef __arm__
    asm volatile("" : "=r"(s->a) : "0"(v));
#else
    s->a = (unsigned)v;
#endif
}

unsigned char gc[4] = {9, 9, 9, 9};
short gs[2] = {9, 9};
struct bf gbf;

__attribute__((noinline)) void f_global(int v)
{
#ifdef __arm__
    asm volatile("" : "=r"(*gc) : "0"(v));
    asm volatile("" : "=r"(*gs) : "0"(v));
    asm volatile("" : "=r"(gbf.a) : "0"(v));
#else
    *gc = (unsigned char)v;
    *gs = (short)v;
    gbf.a = (unsigned)v;
#endif
}

__attribute__((noinline)) int f_local_bf(int v)
{
    struct bf s;
    s.a = 0;
    s.b = 77;
    s.c = 42;
#ifdef __arm__
    asm volatile("" : "=r"(s.a) : "0"(v));
#else
    s.a = (unsigned)v;
#endif
    return (int)s.a * 1000000 + (int)s.b * 1000 + (int)s.c;
}

struct sbf { unsigned short a : 4; unsigned short b : 12; };

__attribute__((noinline)) int f_short_bf(int v)
{
    struct sbf s;
    s.a = 0;
    s.b = 0xabc;
#ifdef __arm__
    asm volatile("" : "=r"(s.a) : "0"(v));
#else
    s.a = (unsigned)v;
#endif
    return (int)s.a * 10000 + (int)s.b;
}

int main(void)
{
    unsigned char c[4] = {9, 9, 9, 9};
    short s[2] = {9, 9};
    f(c, s, 1);
    printf("%d %d\n", c[0], c[1]);
    printf("%d %d\n", s[0], s[1]);

    int arr[2] = {9, 9};
    f_int(arr, 3);
    printf("%d %d\n", arr[0], arr[1]);

    printf("%d %d\n", narrow_char_store(0x02), narrow_char_store(0x80));
    printf("%d %d\n", narrow_short_store(0x0102), narrow_short_store(0x7f7f));

    struct bf bf;
    bf.a = 0;
    bf.b = 0;
    bf.c = 0;
    f_bf(&bf, 17);
    printf("%d %d %d\n", bf.a, bf.b, bf.c);

    gbf.a = 0;
    gbf.b = 77;
    gbf.c = 42;
    f_global(17);
    printf("%d %d %d %d %d %d\n", gc[0], gc[1], gs[0], gs[1], gbf.a, gbf.b * 1000 + gbf.c);
    printf("%d\n", f_local_bf(17));
    printf("%d\n", f_short_bf(9));
    return 0;
}
