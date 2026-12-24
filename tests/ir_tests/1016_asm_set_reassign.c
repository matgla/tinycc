/* docs/bugs/asm-set-reassign-keeps-earlier-references-at-old-value.md:
   re-assigning a `.set` symbol must change the value the references written
   before the assignment see (GAS keeps one symbol and its new value; tcc kept
   two entries and only the new one got the new value). */
#include <stdio.h>
#ifdef __arm__

/* case a: the report's reproducer, unchanged.  `a` is re-assigned to a later
   label (a pending assignment over the earlier constant); the `.long a`
   written before both assignments must see the new value. */
__asm__(".syntax unified\n"
        ".thumb\n"
        ".data\n"
        ".global ptr_a\n"
        "ptr_a:\n"
        ".long a\n"
        ".set a, 9\n"
        ".set a, later_a\n"
        "later_a:\n"
        ".long 13\n"
        ".text\n");
extern int *ptr_a;

/* case b: re-assigning to a constant updates in place: the word `.long b`
   holds b's value, so read the word, not through it.  The old compiler left
   the earlier reference at 9 (a second symbol took the 5). */
__asm__(".syntax unified\n"
        ".thumb\n"
        ".data\n"
        ".global ptr_b\n"
        "ptr_b:\n"
        ".long b\n"
        ".set b, 9\n"
        ".set b, 5\n"
        ".text\n");
extern int *ptr_b;

/* case c: a later assignment to an already-defined label wins over a pending
   `.set` to a label defined in between (the newer assignment cancels the
   pending one, as GAS does). */
__asm__(".syntax unified\n"
        ".thumb\n"
        ".data\n"
        ".global ptr_c\n"
        "ptr_c:\n"
        ".long c\n"
        ".set c, later_c\n"
        "later_c:\n"
        ".long 99\n"
        "other_c:\n"
        ".long 55\n"
        ".set c, other_c\n"
        ".text\n");
extern int *ptr_c;

#else
static int v_a = 13, v_c = 55;
int *ptr_a = &v_a, *ptr_c = &v_c;
int *ptr_b = (int *)(long)5;   /* the word `.long b` holds b's value */
#endif

static int deref(int *p)
{
  return p ? *p : -1;
}

int main(void)
{
  printf("%d\n", deref(ptr_a));         /* case a: 13 */
  printf("%d\n", (int)(long)ptr_b);     /* case b: 5 */
  printf("%d\n", deref(ptr_c));         /* case c: 55 */
  return 0;
}