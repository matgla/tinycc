/* ssa:early_unroll moves the step of a short `for` behind its body, tries to
 * unroll the loop and puts the step back when it stays a loop.  Every shape
 * must run the same trips in the same order either way. */
#include <stdio.h>

#define NOINLINE __attribute__((noinline))

static unsigned trace;
static NOINLINE void note(unsigned v) { trace = trace * 31 + v; }

static NOINLINE unsigned sum(const int *a)
{
  unsigned s = 0;
  for (int i = 0; i < 8; i++)
    s = s * 31 + a[i];
  return s;
}

static NOINLINE unsigned with_continue(const int *a)
{
  unsigned s = 1;
  for (int i = 0; i < 6; i++)
  {
    if (a[i] & 1)
      continue;
    s = s * 7 + a[i] + i;
  }
  return s;
}

static NOINLINE unsigned with_break(const int *a, int stop)
{
  unsigned s = 1;
  int i;
  for (i = 0; i < 7; i++)
  {
    if (a[i] == stop)
      break;
    s = s * 5 + a[i];
  }
  return s * 16 + i;
}

static NOINLINE unsigned with_switch(const int *a)
{
  unsigned s = 3;
  for (int i = 0; i < 5; i++)
  {
    switch (a[i] & 7)
    {
    case 0: s += 1; break;
    case 1: s *= 3; continue;
    case 2: s ^= 5; break;
    case 3: s -= 7; break;
    case 4: s += i; break;
    case 5: s *= 9; break;
    default: s += 11;
    }
    s = s * 2 + i;
  }
  return s;
}

static NOINLINE unsigned counting_down(const int *a)
{
  unsigned s = 0;
  for (int i = 5; i >= 0; i--)
    s = s * 3 + a[i];
  return s;
}

static NOINLINE unsigned wide_step(const int *a)
{
  unsigned s = 0;
  for (unsigned i = 1; i < 8; i += 3)
    s = s * 3 + a[i] * i;
  return s;
}

/* An unrolled inner loop brings the outer one within the budget. */
static NOINLINE unsigned nest(const unsigned char *p)
{
  unsigned acc = 0;
  for (int i = 0; i < 4; i++)
  {
    unsigned w = 0;
    for (int k = 3; k >= 0; k--)
      w = w << 8 | p[i * 4 + k];
    acc = (acc ^ w) * 3;
  }
  return acc;
}

/* Calls keep it a loop. */
static NOINLINE unsigned stays(const int *a)
{
  trace = 1;
  for (int i = 0; i < 5; i++)
  {
    if (a[i] > 4)
      note(a[i]);
    note(i);
  }
  return trace;
}

/* Locals of the body are fresh in each trip; their slots are read through a pointer. */
static NOINLINE unsigned slots(const int *a)
{
  unsigned s = 0;
  for (int i = 0; i < 4; i++)
  {
    int t[3] = {a[i], a[i + 1], i};
    int *p = t;
    s = s * 13 + p[0] - p[1] * p[2];
    t[1] = 99;
  }
  return s;
}

#define NI __attribute__((noinline))
/* One trip whatever the body decides: the back edge goes, the exit value of the
 * counter and what follows the loop stay. */
NI int one_trip(int k, int *out)
{
  int i = 0, r = 3;
  while (i < 1)
  {
    if (k & 1)
      r += k;
    else
      *out = k;
    i++;
  }
  return r * 10 + i;
}

/* The counter is set to a constant that does not leave the loop at first. */
NI int not_one_trip(int k)
{
  int i = 0, r = 0;
  while (i < 7)
  {
    r = r * 3 + k;
    i = r > 40 ? 7 : 5;
  }
  return r * 10 + i;
}

/* An array that keeps its initial values, one written before the loop, one
 * written in it. */
NI unsigned tables(int at, unsigned v)
{
  unsigned a[8] = {3, 1, 4, 1, 5, 9, 2, 6}, b[8] = {2, 7, 1, 8, 2, 8, 1, 8}, c[8] = {1, 1, 2, 3, 5, 8, 13, 21};
  unsigned h = 7;
  b[at & 7] = v;
  for (int i = 0; i < 8; i++)
    h = (h ^ (a[i] + (h << 6) + (h >> 2))) * 31;
  for (int i = 0; i < 8; i++)
    h = (h ^ (b[i] + (h << 6) + (h >> 2))) * 31;
  for (int i = 0; i < 8; i++)
  {
    h = (h ^ (c[i] + (h << 6) + (h >> 2))) * 31;
    c[(i + 1) & 7] = h & 15;
  }
  return h;
}

struct ctx { unsigned digest[5], count[2], data[16]; };
/* A copy from a constant distance off a pointer the loop never changes, and one
 * whose base it does change. */
NI unsigned copies(const struct ctx *c, const unsigned *p)
{
  unsigned w[16], u[12], h = 0;
  for (int i = 0; i < 16; i++)
    w[i] = c->data[i];
  for (int i = 0; i < 12; i++)
  {
    u[i] = p[i] + 1;
    p += i & 1;
  }
  for (int i = 0; i < 16; i++)
    h = h * 33 + w[i];
  for (int i = 0; i < 12; i++)
    h = h * 33 + u[i];
  return h;
}

int main(void)
{
  static const int a[8] = {4, 9, 2, 7, 6, 13, 8, 3};
  static const unsigned char b[16] = {1, 2, 3, 4, 250, 6, 7, 8, 9, 10, 200, 12, 13, 14, 15, 160};
  printf("%u %u %u %u\n", sum(a), with_continue(a), with_break(a, 6), with_break(a, 99));
  printf("%u %u %u %u\n", with_switch(a), counting_down(a), wide_step(a), nest(b));
  printf("%u %u\n", stays(a), slots(a));
  {
    int out = -1, a = one_trip(5, &out), b = one_trip(4, &out);
    printf("one %d %d %d not %d %d\n", a, b, out, not_one_trip(1), not_one_trip(50));
    printf("tables %08x %08x\n", tables(3, 99), tables(8, 2));
    struct ctx c;
    unsigned q[32];
    for (int i = 0; i < 16; i++)
      c.data[i] = i * 77u + 5;
    for (int i = 0; i < 32; i++)
      q[i] = i * i;
    printf("copies %08x\n", copies(&c, q));
  }
  return 0;
}
