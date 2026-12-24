/* `.set a, b` (or `a = b`) where `b` is defined later must follow `b`, not
 * become the absolute value 0.  Cases 1-5 are the bug (the alias is read back);
 * cases 6-8 are the neighbouring patterns the fix must keep working.
 * See docs/bugs/asm-set-to-later-label-evaluates-to-zero.md. */
#include <stdio.h>
#ifdef __arm__

/* case 1: the report's reproducer, unchanged: alias_b must be later_b */
__asm__(".syntax unified\n"
        ".thumb\n"
        ".data\n"
        ".set alias_b, later_b\n"
        ".global ptr_b\n"
        "ptr_b:\n"
        ".long alias_b\n"
        "later_b:\n"
        ".long 42\n"
        ".text\n");
extern int *ptr_b;

/* case 2: the `name = expr` path of the same function.  The reference comes
   first so that the unfixed compiler still links (it leaves `a_c` undefined,
   which tcc's linker reports as an undefined symbol). */
__asm__(".data\n"
        ".global ptr_c1\n"
        "ptr_c1:\n"
        ".long a_c\n"
        "a_c = b_c\n"
        ".global ptr_c2\n"
        "ptr_c2:\n"
        ".long b_c\n"
        "b_c:\n"
        ".long 43\n"
        ".text\n");
extern int *ptr_c1, *ptr_c2;

/* case 3: an addend with the forward reference: later_d + 4 */
__asm__(".data\n"
        ".global ptr_d\n"
        "ptr_d:\n"
        ".set alias_d, later_d + 4\n"
        ".long alias_d\n"
        "later_d:\n"
        ".long 44\n"
        ".long 45\n"
        ".text\n");
extern int *ptr_d;

/* case 4: a chain of two forward aliases: alias_f -> mid_f -> later_f */
__asm__(".data\n"
        ".global ptr_f\n"
        "ptr_f:\n"
        ".set alias_f, mid_f\n"
        ".set mid_f, later_f\n"
        ".long alias_f\n"
        "later_f:\n"
        ".long 47\n"
        ".text\n");
extern int *ptr_f;

/* case 5: the alias is referenced before the `.set` (the reference is a
   relocation, so it must resolve to the alias's final value) */
__asm__(".data\n"
        ".global ptr_g\n"
        "ptr_g:\n"
        ".long alias_g\n"
        ".set alias_g, later_g\n"
        "later_g:\n"
        ".long 49\n"
        ".text\n");
extern int *ptr_g;

/* case 6: the pattern that is correct today: the target is defined BEFORE the
   `.set` */
__asm__(".data\n"
        "earlier_e:\n"
        ".long 46\n"
        ".set alias_e, earlier_e\n"
        ".global ptr_e\n"
        "ptr_e:\n"
        ".long alias_e\n"
        ".text\n");
extern int *ptr_e;

/* case 7: a plain constant `.set`, read as an instruction immediate */
__asm__(".text\n"
        ".global get_k\n"
        ".set K7, 7\n"
        "get_k:\n"
        " mov r0, #K7\n"
        " bx lr\n");
int get_k(void);

/* case 8: an alias to a label in another section, defined later: its address
   must equal the label's own */
__asm__(".data\n"
        ".global addr_fn\n"
        "addr_fn:\n"
        ".set alias_fn, later_fn\n"
        ".long alias_fn\n"
        ".text\n"
        ".global later_fn\n"
        ".thumb_func\n"
        "later_fn:\n"
        " mov r0, #48\n"
        " bx lr\n");
extern unsigned long addr_fn;
extern int later_fn(void);

#else
static int v_b = 42, v_c = 43, v_d[2] = {44, 45}, v_e = 46, v_f = 47, v_g = 49;
int *ptr_b = &v_b, *ptr_c1 = &v_c, *ptr_c2 = &v_c, *ptr_d = &v_d[1], *ptr_e = &v_e, *ptr_f = &v_f, *ptr_g = &v_g;
int get_k(void) { return 7; }
static int later_fn(void) { return 48; }
unsigned long addr_fn = (unsigned long)&later_fn;
#endif

static int deref(int *p)
{
  return p ? *p : -1;
}

int main(void)
{
  printf("%d\n", deref(ptr_b));                        /* case 1: 42 */
  printf("%d\n", deref(ptr_c1));                       /* case 2: 43 */
  printf("%d\n", deref(ptr_c2));                       /* case 2: 43 (plain reference) */
  printf("%d\n", deref(ptr_d));                        /* case 3: 45 */
  printf("%d\n", deref(ptr_f));                        /* case 4: 47 */
  printf("%d\n", deref(ptr_g));                        /* case 5: 49 */
  printf("%d\n", deref(ptr_e));                        /* case 6: 46 */
  printf("%d\n", get_k());                             /* case 7: 7 */
  printf("%d\n", addr_fn == (unsigned long)later_fn);  /* case 8: 1 */
  return 0;
}
