/* docs/bugs/asm-expr-shn-abs-zero-extended.md:
   asm_expr_unary read a .set / "=" symbol's 32-bit st_value zero-extended
   into the 64-bit ExprValue, so a negative absolute constant (.set NEG, -1)
   came back as 4294967295: comparisons went false, .quad emitted the
   unsigned value, .float (same read, via asm_float_value) too.  Also checks
   positive and derived constants, which were already correct, so a too-broad
   fix shows here too.  (.float NEG_ONE itself is not tested: the host GAS
   that writes the .expect rejects symbol expressions there.) */
#include <stdio.h>

__asm__(
    ".set NEG_ONE, -1\n"
    ".set POS, 42\n"
    ".set NEG_SUM, NEG_ONE + 5\n"
    ".set NEG_MASK, NEG_ONE & 0xff\n"
    ".set NEG_MIN, -2147483648\n"
    ".data\n"
    ".global g_neg\n"
    "g_neg:\n"
    "  .long NEG_ONE\n"
    ".global g_pos\n"
    "g_pos:\n"
    "  .long POS\n"
    ".global g_sum\n"
    "g_sum:\n"
    "  .long NEG_SUM\n"
    ".global g_mask\n"
    "g_mask:\n"
    "  .long NEG_MASK\n"
    ".global g_min\n"
    "g_min:\n"
    "  .long NEG_MIN\n"
    ".global g_lt\n"
    "g_lt:\n"
    ".if NEG_ONE < 0\n"
    "  .long 1\n"
    ".else\n"
    "  .long 0\n"
    ".endif\n"
    ".global g_eq\n"
    "g_eq:\n"
    ".if NEG_ONE == -1\n"
    "  .long 1\n"
    ".else\n"
    "  .long 0\n"
    ".endif\n"
    ".global g_range\n"
    "g_range:\n"
    ".if NEG_SUM > 0\n"
    ".if NEG_SUM < 5\n"
    "  .long 1\n"
    ".else\n"
    "  .long 0\n"
    ".endif\n"
    ".else\n"
    "  .long 0\n"
    ".endif\n"
    ".global g_posok\n"
    "g_posok:\n"
    ".if POS > 0\n"
    "  .long 1\n"
    ".else\n"
    "  .long 0\n"
    ".endif\n"
    ".global g_minlt\n"
    "g_minlt:\n"
    ".if NEG_MIN < 0\n"
    "  .long 1\n"
    ".else\n"
    "  .long 0\n"
    ".endif\n"
    ".global g_q\n"
    "g_q:\n"
    "  .quad NEG_ONE\n"
    ".text\n"
);

extern int g_neg;
extern int g_pos;
extern int g_sum;
extern int g_mask;
extern int g_min;
extern int g_lt;
extern int g_eq;
extern int g_range;
extern int g_posok;
extern int g_minlt;
extern long long g_q;

int main(void) {
    printf("%d %d %d %d %d\n", g_neg, g_pos, g_sum, g_mask, g_min);
    printf("%d %d %d %d %d\n", g_lt, g_eq, g_range, g_posok, g_minlt);
    printf("%lld\n", g_q);
    return 0;
}