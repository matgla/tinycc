/* .float must accept the IEEE-754 special values inf, -inf and nan (any
 * case, plus the infinity spelling), as GNU as does; before the fix they
 * lexed as identifiers and .float rejected them with "constant expected"
 * (docs/bugs/asm-float-inf-nan-rejected.md).  The ordinary numeric operands
 * are checked in the same directive so a too-broad fix shows here too. */
#include <stdio.h>
#include <math.h>

__asm__(
    ".data\n"
    ".globl tfloat_inf_nan\n"
    "tfloat_inf_nan:\n"
    "  .float 1.5, -2, inf, -inf, nan, infinity, NAN, -INFINITY\n"
    ".text\n"
);

extern float tfloat_inf_nan[];

int main(void) {
    printf("%d %d %d %d %d %d %d %d\n",
           tfloat_inf_nan[0] == 1.5f,
           tfloat_inf_nan[1] == -2.0f,
           isinf(tfloat_inf_nan[2]) && tfloat_inf_nan[2] > 0,
           isinf(tfloat_inf_nan[3]) && tfloat_inf_nan[3] < 0,
           isnan(tfloat_inf_nan[4]),
           isinf(tfloat_inf_nan[5]) && tfloat_inf_nan[5] > 0,
           isnan(tfloat_inf_nan[6]),
           isinf(tfloat_inf_nan[7]) && tfloat_inf_nan[7] < 0);
    return 0;
}
