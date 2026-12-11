/* A pending `.thumb_func` must be consumed only by a label definition, not by
 * an assignment (`name = expr` or `.set`) between the directive and the label:
 * the constant was typed as a function and got +1, and the label never got the
 * Thumb bit.  See docs/bugs/asm-thumb-func-consumed-by-assignment.md.
 * Cases 1-3 are the bug (the constant is read back); cases 4-6 are the
 * neighbouring correct patterns the fix must keep working. */
#include <stdio.h>
#ifdef __arm__

/* case 1: the report's reproducer, unchanged: K must stay ABS 4 */
__asm__(".text\n"
        ".global getk\n"
        ".thumb_func\n"
        "K = 4\n"
        "getk:\n"
        " mov r0, #K\n"
        " bx lr\n");
int getk(void);

/* case 2: `.set` is an assignment through the same path (set_symbol) */
__asm__(".text\n"
        ".global tf_sets\n"
        ".thumb_func\n"
        ".set S, 6\n"
        "tf_sets:\n"
        " mov r0, #S\n"
        " bx lr\n");
int tf_sets(void);

/* case 3: two assignments in between: neither may consume the flag */
__asm__(".text\n"
        ".global tf_getm\n"
        ".thumb_func\n"
        "M1 = 3\n"
        "M2 = 4\n"
        "tf_getm:\n"
        " mov r0, #M1\n"
        " add r0, r0, #M2\n"
        " bx lr\n");
int tf_getm(void);

/* case 4: `.thumb_func` straight before the label: the normal pattern, the
 * label still takes the flag (Thumb bit + STT_FUNC) */
__asm__(".text\n"
        ".global tf_direct\n"
        ".thumb_func\n"
        "tf_direct:\n"
        " mov r0, #9\n"
        " bx lr\n");
int tf_direct(void);

/* case 5: an assignment AFTER the label: the label already consumed the flag,
 * the constant stays as written */
__asm__(".text\n"
        ".global tf_after\n"
        ".thumb_func\n"
        "tf_after:\n"
        " mov r0, #11\n"
        " bx lr\n"
        "A = 7\n");
int tf_after(void);

/* case 6: the explicit `.thumb_func <symbol>` form still applies to the label */
__asm__(".text\n"
        ".global tf_expl\n"
        ".thumb_func tf_expl\n"
        "tf_expl:\n"
        " mov r0, #13\n"
        " bx lr\n");
int tf_expl(void);

#else
int getk(void) { return 4; }
int tf_sets(void) { return 6; }
int tf_getm(void) { return 7; }
int tf_direct(void) { return 9; }
int tf_after(void) { return 11; }
int tf_expl(void) { return 13; }
#endif

int main(void)
{
  printf("%d\n", getk());
  printf("%d\n", tf_sets());
  printf("%d\n", tf_getm());
  printf("%d\n", tf_direct());
  printf("%d\n", tf_after());
  printf("%d\n", tf_expl());
  return 0;
}