/* ssa:deref_indexed turned `base + (i << 4)` -- the shift already fused into
 * the ADD's barrel shifter -- into LOAD_INDEXED base, i and lost the shift. */
#include <stdio.h>
#include <string.h>

typedef struct
{
  unsigned name, value, size;
  unsigned char info, other;
  unsigned short shndx;
} Sym;

struct Table
{
  int n;
  Sym *data;
  const char *str;
};

static const char strings[] = "\0aa\0bb\0cc\0dd";
static Sym syms[5] = {{0}, {1}, {4}, {7}, {10}};

__attribute__((noinline)) int lookup(struct Table *t, const char *name, const int *chain, int i)
{
  while (i != 0)
  {
    Sym *sym = &t->data[i];
    const char *found = t->str + sym->name;
    if (!strcmp(name, found))
      return i;
    i = chain[i];
  }
  return 0;
}

__attribute__((noinline)) unsigned word_at(const Sym *tab, int i, unsigned add)
{
  return add + tab[i].name;
}

int main(void)
{
  static const int chain[5] = {0, 0, 1, 2, 3};
  struct Table t = {5, syms, strings};

  printf("%d %d %d %d %d\n", lookup(&t, "aa", chain, 4), lookup(&t, "bb", chain, 4), lookup(&t, "cc", chain, 4),
         lookup(&t, "dd", chain, 4), lookup(&t, "ee", chain, 4));
  printf("%u %u\n", word_at(syms, 2, 100), word_at(syms, 4, 200));
  return 0;
}
