/* Regression for negative absolute assembler constants.  The target branch
   also covers the '=' and '.equ' spelling and the .float/.single readers;
   the host branch keeps register_test.py's host-GCC expectation generator
   away from GAS's rejection of symbol expressions in .float. */
#include <stdio.h>

#ifdef __arm__
__asm__(
    ".set NEG_SET, -1\n"
    "NEG_EQ = -1\n"
    ".equ NEG_EQU, -1\n"
    ".set POS, 42\n"
    ".set NEG_SUM, NEG_SET + 5\n"
    ".set NEG_MASK, NEG_SET & 0xff\n"
    ".set NEG_MIN, -2147483648\n"
    ".data\n"
    ".global g_neg_set, g_neg_eq, g_neg_equ, g_pos, g_sum, g_mask, g_min\n"
    "g_neg_set: .long NEG_SET\n"
    "g_neg_eq: .long NEG_EQ\n"
    "g_neg_equ: .long NEG_EQU\n"
    "g_pos: .long POS\n"
    "g_sum: .long NEG_SUM\n"
    "g_mask: .long NEG_MASK\n"
    "g_min: .long NEG_MIN\n"
    ".global g_lt, g_eq, g_eq_eq, g_equ_lt, g_range, g_posok, g_minlt\n"
    "g_lt: .if NEG_SET < 0\n .long 1\n .else\n .long 0\n .endif\n"
    "g_eq: .if NEG_SET == -1\n .long 1\n .else\n .long 0\n .endif\n"
    "g_eq_eq: .if NEG_EQ == -1\n .long 1\n .else\n .long 0\n .endif\n"
    "g_equ_lt: .if NEG_EQU < 0\n .long 1\n .else\n .long 0\n .endif\n"
    "g_range: .if NEG_SUM > 0\n .if NEG_SUM < 5\n .long 1\n .else\n .long 0\n .endif\n .else\n .long 0\n .endif\n"
    "g_posok: .if POS > 0\n .long 1\n .else\n .long 0\n .endif\n"
    "g_minlt: .if NEG_MIN < 0\n .long 1\n .else\n .long 0\n .endif\n"
    ".global g_q_set, g_q_eq, g_q_equ\n"
    "g_q_set: .quad NEG_SET\n"
    "g_q_eq: .quad NEG_EQ\n"
    "g_q_equ: .quad NEG_EQU\n"
    ".global g_f_set, g_f_eq, g_f_equ, g_s_set\n"
    "g_f_set: .float NEG_SET\n"
    "g_f_eq: .float NEG_EQ\n"
    "g_f_equ: .float NEG_EQU\n"
    "g_s_set: .single NEG_SET\n"
    ".text\n"
);

extern int g_neg_set, g_neg_eq, g_neg_equ, g_pos, g_sum, g_mask, g_min;
extern int g_lt, g_eq, g_eq_eq, g_equ_lt, g_range, g_posok, g_minlt;
extern long long g_q_set, g_q_eq, g_q_equ;
extern float g_f_set, g_f_eq, g_f_equ, g_s_set;
#else
static int g_neg_set = -1, g_neg_eq = -1, g_neg_equ = -1;
static int g_pos = 42, g_sum = 4, g_mask = 255, g_min = -2147483648;
static int g_lt = 1, g_eq = 1, g_eq_eq = 1, g_equ_lt = 1;
static int g_range = 1, g_posok = 1, g_minlt = 1;
static long long g_q_set = -1, g_q_eq = -1, g_q_equ = -1;
static float g_f_set = -1, g_f_eq = -1, g_f_equ = -1, g_s_set = -1;
#endif

int main(void) {
    printf("%d %d %d %d %d %d %d\n",
           g_neg_set, g_neg_eq, g_neg_equ, g_pos, g_sum, g_mask, g_min);
    printf("%d %d %d %d %d %d %d\n",
           g_lt, g_eq, g_eq_eq, g_equ_lt, g_range, g_posok, g_minlt);
    printf("%lld %lld %lld\n", g_q_set, g_q_eq, g_q_equ);
    printf("%.1f %.1f %.1f %.1f\n", g_f_set, g_f_eq, g_f_equ, g_s_set);
    return 0;
}
