/* The ARM SHL+ADD -> STORE_INDEXED fusion (and the `a + b` register-offset form)
 * reads the index and the base at the memory access instead of at the SHL / ADD.
 * A parameter or local whose address was taken can be rewritten through that
 * pointer in between; that is not a definition under its name, so counting
 * definitions does not see it and the store takes the new value.  Covers the
 * index, the base, a call in between, the register-offset form and an
 * address-taken local, plus the same shapes with no write in between, where the
 * fusion stays correct and must still happen. */
#include <stdio.h>

#define N __attribute__((noinline))

static int a[16] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
static int b2[16];
static int *gp;

N int *keep(int *p)
{
  static int *volatile s;
  s = p;
  return s;
}

N char **keepc(char **p)
{
  static char **volatile s;
  s = p;
  return s;
}

N void setgp(int v) { *gp = v; }

/* Index is an address-taken parameter and a store through it sits between the
 * SHL and the store: the store must still go to b + 4*1, not b + 4*3. */
N void st_index(char *b, int i, int v)
{
  int *p = keep(&i);
  int off = i << 2;
  *p = 3;
  int *q = (int *)(b + off);
  *q = v;
}

/* Base is an address-taken parameter and a store through it sits between the ADD
 * and the store: the store must go to the original b, not the new one. */
N void st_base(char *b, int i, int v)
{
  char **p = keepc(&b);
  int off = i << 2;
  int *q = (int *)(b + off);
  *p = (char *)b2;
  *q = v;
}

/* A call writes through a pointer to the parameter between the two. */
N void st_call(char *b, int i, int v)
{
  int off = i << 2;
  gp = &i;
  setgp(3);
  int *q = (int *)(b + off);
  *q = v;
}

/* The register-offset form: base and index are both parameters, the index
 * address-taken and written through that pointer between the ADD and the store. */
N void st_addreg(int *base, int i, int v)
{
  int *p = keep(&i);
  int *q = base + i;
  *p = 3;
  *q = v;
}

/* An address-taken local instead of a parameter. */
N void st_local(char *b, int i, int v)
{
  int x = i;
  int *p = keep(&x);
  int off = x << 2;
  *p = 3;
  int *q = (int *)(b + off);
  *q = v;
}

/* The same shapes with nothing writing memory between the address and the
 * access: the value cannot change there, so the fusion is correct. */
N void st_index_clean(char *b, int i, int v)
{
  int *p = keep(&i);
  int off = i << 2;
  int *q = (int *)(b + off);
  *q = v;
  *p = 3;
}

N void st_base_clean(char *b, int i, int v)
{
  char **p = keepc(&b);
  int off = i << 2;
  int *q = (int *)(b + off);
  *q = v;
  *p = (char *)b2;
}

N void st_addreg_clean(int *base, int i, int v)
{
  int *p = keep(&i);
  int *q = base + i;
  *q = v;
  *p = 3;
}

static void dump(const char *tag)
{
  printf("%s", tag);
  for (int k = 0; k < 6; k++)
    printf(" %d", a[k]);
  printf(" | %d\n", b2[1]);
  for (int k = 0; k < 6; k++)
    a[k] = k + 1;
  for (int k = 0; k < 6; k++)
    b2[k] = 0;
}

int main(void)
{
  st_index((char *)a, 1, 55);
  dump("idx");
  st_base((char *)a, 1, 55);
  dump("base");
  st_call((char *)a, 1, 55);
  dump("call");

  int t[8] = {10, 11, 12, 13, 14, 15, 16, 17};
  st_addreg(t, 2, 77);
  printf("addreg %d %d %d %d\n", t[1], t[2], t[3], t[4]);
  st_local((char *)a, 1, 55);
  dump("local");

  st_index_clean((char *)a, 1, 55);
  dump("idxok");
  st_base_clean((char *)a, 1, 55);
  dump("baseok");
  st_addreg_clean(t, 2, 78);
  printf("addok %d %d %d %d\n", t[1], t[2], t[3], t[4]);
  return 0;
}
