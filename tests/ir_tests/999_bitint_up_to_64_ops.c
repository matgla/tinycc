/* _BitInt(N) up to 64 bits, the cases the report's plan lists: widths 1, 2, 7,
 * 8, 9, 15, 16, 17, 31, 32, 33, 63, 64 signed and unsigned with wrap and
 * sign-extension, the C23 6.3.1.8 rank rules (no integer promotion), wb / uwb
 * literals, parameters and returns, conversions in and out, and constant
 * folding at width N.  Expected output: host gcc (the layout matches clang
 * --target=thumbv8m.main-none-eabi).  docs/bugs/bitint-up-to-64.md.
 *
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */
#include <stdio.h>

/* the container is the smallest standard integer type holding N bits */
static unsigned _BitInt(1) g_u1;
static _BitInt(2) g_s2;
static unsigned _BitInt(7) g_u7;
static _BitInt(8) g_s8;
static unsigned _BitInt(9) g_u9;
static _BitInt(16) g_s16;
static unsigned _BitInt(17) g_u17;
static _BitInt(31) g_s31;
static unsigned _BitInt(32) g_u32;
static _BitInt(33) g_s33;
static unsigned _BitInt(63) g_u63;
static _BitInt(64) g_s64;

/* a global initializer is the value of the type, not the constant's */
static unsigned _BitInt(7) g_wrap = 200;
static _BitInt(7) g_neg = 100;
static _BitInt(37) g_lit = -5wb;

static unsigned _BitInt(7) id7(unsigned _BitInt(7) v) { return v; }
static _BitInt(9) neg9(_BitInt(9) v) { return -v; }
static unsigned _BitInt(9) shl9(unsigned _BitInt(9) v, int k) { return v << k; }
static _BitInt(17) sub17(_BitInt(17) a, _BitInt(17) b) { return a - b; }
static unsigned _BitInt(33) mul33(unsigned _BitInt(33) a, unsigned _BitInt(33) b) { return a * b; }
static _BitInt(33) sar33(_BitInt(33) v) { return v >> 3; }
static unsigned _BitInt(64) mul64(unsigned _BitInt(64) a, unsigned _BitInt(64) b) { return a * b; }
static unsigned _BitInt(7) add7int(unsigned _BitInt(7) a, int b) { return a + b; }
static _BitInt(16) and16(_BitInt(16) a, _BitInt(16) b) { return a & b; }
static _BitInt(16) not16(_BitInt(16) a) { return ~a; }
static _BitInt(20) add20(_BitInt(20) a, unsigned _BitInt(9) b) { return a + b; }
static _BitInt(8) shr8(_BitInt(8) a, unsigned _BitInt(9) b) { return a >> b; }

/* a bit-field whose declared type is bit-precise keeps the field's width: the
   type's own width is not stored in it (the report's limitation) */
struct S { unsigned _BitInt(9) a : 9; _BitInt(7) c : 7; _BitInt(20) b; };

_Atomic unsigned _BitInt(9) g_atomic;

int main(void)
{
  printf("sizes %d %d %d %d %d %d %d %d %d %d %d %d\n", (int)sizeof g_u1, (int)sizeof g_s2, (int)sizeof g_u7,
         (int)sizeof g_s8, (int)sizeof g_u9, (int)sizeof g_s16, (int)sizeof g_u17, (int)sizeof g_s31,
         (int)sizeof g_u32, (int)sizeof g_s33, (int)sizeof g_u63, (int)sizeof g_s64);
  printf("align %d %d %d %d\n", (int)_Alignof(unsigned _BitInt(7)), (int)_Alignof(unsigned _BitInt(9)),
         (int)_Alignof(unsigned _BitInt(33)), (int)_Alignof(unsigned _BitInt(64)));
  printf("globals %u %d %lld\n", (unsigned)g_wrap, (int)g_neg, (long long)g_lit);

  /* unsigned: every operation wraps at N bits */
  {
    unsigned _BitInt(1) a = 1uwb; a = a + 1; printf("u1+1 %d\n", (int)a);
    a = 1uwb; a = a * 3; printf("u1*3 %d\n", (int)a);
    unsigned _BitInt(7) u = 127uwb; u = u + 1; printf("u7+1 %u\n", (unsigned)u);
    u = 0; u = u - 1; printf("u7-1 %u\n", (unsigned)u);
    u = 100uwb; u *= 3; printf("u7*3 %u\n", (unsigned)u);
    u = 1uwb; u <<= 7; printf("u7<<7 %u\n", (unsigned)u);
    u = 0xffuwb; printf("u7lit %u\n", (unsigned)u);
    u = 200; printf("u7int %u\n", (unsigned)u);
    u = -1; printf("u7neg %u\n", (unsigned)u);
    u = 126uwb; u++; u++; printf("u7++ %u\n", (unsigned)u);
    u = 127uwb; printf("u7~ %u\n", (unsigned)~u);
    unsigned _BitInt(9) v = 511uwb; v = v + 1; printf("u9+1 %u\n", (unsigned)v);
    v = 1uwb; v <<= 9; printf("u9<<9 %u\n", (unsigned)v);
    v = 500uwb; printf("u9>>2 %u\n", (unsigned)(v >> 2));
    v = 500uwb; printf("u9-1 %u\n", (unsigned)(v - 1));
    unsigned _BitInt(15) q = 0x7fffuwb; q += 1; printf("u15+1 %u\n", (unsigned)q);
    unsigned _BitInt(8) e = 255uwb; e += 1; printf("u8+1 %u\n", (unsigned)e);
    unsigned _BitInt(17) w = 0x1ffffuwb; w += 1; printf("u17+1 %u\n", (unsigned)w);
    unsigned _BitInt(32) x = 0xffffffffuwb; x += 1; printf("u32+1 %u\n", (unsigned)x);
    x = 0xdeadbeeff; printf("u32lit %u\n", (unsigned)x);
    unsigned _BitInt(63) y = 0x7fffffffffffffffuwb; y += 1; printf("u63+1 %llx\n", (unsigned long long)y);
    y = 0; y -= 2; printf("u63-2 %llx\n", (unsigned long long)y);
    unsigned _BitInt(64) z = 0xffffffffffffffffuwb; z += 1; printf("u64+1 %llx\n", (unsigned long long)z);
    z = 0x8000000000000000uwb; z <<= 1; printf("u64<<1 %llx\n", (unsigned long long)z);
  }

  /* signed: the value stays in range, sign-extended from bit N-1 */
  {
    _BitInt(2) a = 1wb; a <<= 1; printf("s2<<1 %d\n", (int)a);
    a = 1wb; a = ~a; printf("s2~ %d\n", (int)a);
    a = 0; a = -a; printf("s2-0 %d\n", (int)a);
    a = -2wb; a = a - 1; printf("s2-1 %d\n", (int)a);
    _BitInt(8) b = -100wb; b = b - 27; printf("s8-27 %d\n", (int)b);
    b = 100wb; b = -b; printf("s8-neg %d\n", (int)b);
    b = -1wb; b = ~b; printf("s8~ %d\n", (int)b);
    b = 5wb; b <<= 4; printf("s8<<4 %d\n", (int)b);
    b = -100wb; printf("s8>>2 %d\n", (int)(b >> 2));
    b = 100; printf("s8int %d\n", (int)b);
    _BitInt(16) c = -300wb; c += 100; printf("s16+100 %d\n", (int)c);
    c = 1wb; c <<= 14; printf("s16<<14 %d\n", (int)c);
    c = -300wb; printf("s16/3 %d\n", (int)(c / 3));
    _BitInt(31) d = -1000wb; d -= 1; printf("s31-1 %d\n", (int)d);
    d = 1wb; d <<= 29; printf("s31<<29 %d\n", (int)d);
    _BitInt(33) f = -1wb; f -= 1; printf("s33-2 %lld\n", (long long)f);
    f = 1wb; f <<= 31; printf("s33<<31 %lld\n", (long long)f);
    f = -1000wb; printf("s33>>3 %lld\n", (long long)(f >> 3));
    f = 0x100000001; printf("s33int %lld\n", (long long)f);
    _BitInt(64) g = -1wb; g -= 1; printf("s64-2 %lld\n", (long long)g);
    g = 1wb; g <<= 62; printf("s64<<62 %lld\n", (long long)g);
    g = 0; g = -g; printf("s64-0 %lld\n", (long long)g);
    _BitInt(63) h = 1wb; h <<= 61; printf("s63<<61 %lld\n", (long long)h);
  }

  /* the rank rules of C23 6.3.1.8: value bits, a tie goes to the standard type */
  {
    unsigned _BitInt(7) a = 100uwb;
    unsigned _BitInt(9) b = 500uwb;
    _BitInt(16) c = -300wb;
    _BitInt(33) d = -1000wb;
    printf("widen %u %d\n", (unsigned)(a + b), (int)(c + d));
    printf("cmp %d %d %d %d %d %d\n", (int)(a == 100uwb), (int)(b > (int)500), (int)(a < (int)500),
           (int)(d == (long long)-1000), (int)(c < d), (int)((unsigned _BitInt(17))0x20000uwb > a));
    printf("mod %u %d\n", (unsigned)(a % 7uwb), (int)(c % 3));
    printf("shift %u %d %lld\n", (unsigned)(a << 2), (int)(c >> 2), (long long)(d >> 1));
    printf("shlcount %d %d\n", (int)(a << 3uwb), (int)(c << 2));
  }

  /* parameters and returns */
  printf("id7 %u\n", (unsigned)id7(200));
  printf("neg9 %d\n", (int)neg9(200));
  printf("shl9 %u\n", (unsigned)shl9(1, 9));
  printf("sub17 %d\n", (int)sub17(0, 10000));
  printf("mul33 %llx\n", (unsigned long long)mul33(0x1ffffffffuwb, 3uwb));
  printf("sar33 %lld\n", (long long)sar33(-1000));
  printf("mul64 %llx\n", (unsigned long long)mul64(0x8000000000000000uwb, 2uwb));
  printf("add7int %u\n", (unsigned)add7int(120, 10));
  printf("and16 %d\n", (int)and16(-300, 0xff));
  printf("not16 %d\n", (int)not16(0));
  printf("add20 %d\n", (int)add20(100000, 500));
  printf("shr8 %d\n", (int)shr8(-100, 2));

  /* __builtin_add_overflow on an unsigned bit-precise type: the flag is the
     width N, and the result wraps at N bits (the signed builtins do not give
     the reduced value: reported in docs/bugs/bitint-up-to-64.md) */
  {
    unsigned _BitInt(9) a = 500uwb, r;
    int o1 = __builtin_add_overflow(a, 20uwb, &r);
    printf("ovf %d %u\n", o1, (unsigned)r);
    int o2 = __builtin_add_overflow(a, 10uwb, &r);
    printf("ovf2 %d %u\n", o2, (unsigned)r);
    int wide;
    int o3 = __builtin_add_overflow(a, 1000, &wide);
    printf("ovf3 %d %d\n", o3, wide);
  }

  /* constant folding keeps the width */
  printf("fold %d %d %d %d %llx\n", (int)(127uwb + 1 == 0), (int)(1uwb << 7 == 0), (int)(511uwb + 1 == 0),
         (int)(-2wb - 1 == 1), (unsigned long long)(0xffffffffuwb + 1));
  printf("fold2 %d %lld %d\n", (int)(100uwb * 3 == 44uwb), (long long)(-1wb - 1), (int)(1uwb * 3 == 1uwb));
  printf("fold3 %d %d\n", (int)(127uwb + 1uwb == 0uwb), (int)(511uwb * 2uwb == 510uwb));

  /* conversions into and out of the type */
  {
    _BitInt(8) a = -100wb;
    _BitInt(16) b = -300wb;
    unsigned _BitInt(32) c = 0xdeadbeefuwb;
    _BitInt(33) d = -5wb;
    unsigned _BitInt(63) e = 0x123456789abcdefeuwb;
    printf("conv %d %d %u %lld %llx\n", (int)(signed char)a, (int)b, (unsigned)(unsigned int)c,
           (long long)(long long)d, (unsigned long long)(unsigned long long)e);
    unsigned _BitInt(9) f = 511uwb;
    unsigned _BitInt(7) g = f;
    _BitInt(9) h = -200;
    _BitInt(7) i = h;
    _BitInt(7) j = 100;
    _BitInt(9) k = j;
    printf("narrow %u %d %d\n", (unsigned)g, (int)i, (int)k);
    printf("widen %u %d\n", (unsigned)(unsigned _BitInt(17))f, (int)(_BitInt(31))h);
  }

  /* wb / uwb: the smallest _BitInt holding the value (C23 6.4.4.1) */
  printf("lit %d %d %d %d %d\n", (int)sizeof(1wb), (int)sizeof(2wb), (int)sizeof(1uwb), (int)sizeof(255uwb),
         (int)sizeof(0x100000000uwb));
  printf("lit2 %d %d %d\n", (int)(-128wb == -128wb), (int)(255uwb == 1uwb), (int)(1wb + 1 == 2wb));

  /* _Generic sees the type by its width */
  {
    unsigned _BitInt(7) u = 1uwb;
    _BitInt(8) s = 1wb;
    printf("generic %d %d %d %d\n", _Generic(u, unsigned _BitInt(7): 1, default: 0),
           _Generic(u + u, unsigned _BitInt(7): 1, default: 0), _Generic(s + 1, int: 1, default: 0),
           _Generic(u, unsigned _BitInt(9): 1, default: 0));
  }

  /* aggregates, pointers, volatile, a switch on a bit-precise value */
  printf("struct %d %d\n", (int)sizeof(struct S), (int)sizeof(((struct S *)0)->b));
  {
    struct S s = { 511uwb, -100, 100000wb };
    printf("member %u %d %d\n", (unsigned)s.a, (int)s.c, (int)s.b);
    s.b += 1;
    printf("member2 %d\n", (int)s.b);
  }
  unsigned _BitInt(7) arr[4];
  {
    int i;
    for (i = 0; i < 4; i++)
      arr[i] = (unsigned _BitInt(7))(i * 100);
    printf("array %u %u %u %u\n", (unsigned)arr[0], (unsigned)arr[1], (unsigned)arr[2], (unsigned)arr[3]);
  }
  {
    unsigned _BitInt(7) v = 3uwb;
    unsigned _BitInt(7) *p = &v;
    *p = *p + 125;
    printf("ptr %u %d\n", (unsigned)v, (int)(*p == 0));
  }
  {
    volatile unsigned _BitInt(9) w = 300uwb;
    w = w + 1;
    printf("volatile %u\n", (unsigned)w);
  }
  /* _Atomic is the volatile qualifier here (VT_ATOMIC): it works on the type */
  g_atomic = 500uwb;
  g_atomic = g_atomic + 1;
  printf("atomic %u\n", (unsigned)g_atomic);
  {
    unsigned _BitInt(9) n = 200uwb;
    switch (n) {
    case 100uwb: printf("switch 1\n"); break;
    case 200uwb: printf("switch 2\n"); break;
    default: printf("switch 3\n"); break;
    }
    printf("index %u\n", (unsigned)arr[n & 3uwb]);
  }
  return 0;
}
