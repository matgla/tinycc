/*
 * Bug: tcc_ir_opt_cmp_expr_fold (source/opt/flat/scalar/cmp_expr_fold.c) and
 * cpt_try_cmp_setif_fold (source/opt/flat/scalar/const_prop_tmp.c) fold
 * `CMP; SETIF; SETIF` and leave the second SETIF without its CMP.
 *
 * `j && <64-bit value>` lowers to a TEST_ZERO of j and then
 *
 *   CMP T1,#0;  T2 <-- SETIF;  T3 <-- SETIF
 *
 * where both SETIFs read the same flags and T3 is the value the program uses.
 * When the 64-bit operand folds to 0 the pass removed the CMP and turned only
 * the instruction after it into a constant, so T3 read the flags of the older
 * TEST_ZERO j and `1 && 3LL * 0` returned 1 at -O1, -O2 and -Os.  A CMP may be
 * removed only when the instruction the fold rewrites is its only flag reader.
 *
 * The "must be 1" cases below are the same shapes with a genuinely nonzero
 * 64-bit value, so a fix that forced 0 instead of keeping the compare cannot
 * pass either.  The if and ?: forms cover the JUMPIF and SELECT branches of the
 * same fold.
 */

#include <stdio.h>

/* The reported reproducer. */
__attribute__((noinline)) int and_mul_zero(int j, long long a)
{
  return j && (a * 0); /* 0 */
}

/* The second reported form: the 64-bit value is a shifted 0. */
__attribute__((noinline)) int and_shl_zero(int j, int q)
{
  return j && (0LL << (q & 15)); /* 0 */
}

__attribute__((noinline)) int and_mask_zero(int j, long long a)
{
  return j && (a & 0); /* 0 */
}

__attribute__((noinline)) int and_shr_zero(int j, long long a)
{
  return j && (a >> 40); /* 0 */
}

/* Control: the same shape, value genuinely nonzero: the fold is valid and must
 * still answer 1. */
__attribute__((noinline)) int and_mul_nonzero(int j, long long a)
{
  return j && (a * 3); /* 1 */
}

__attribute__((noinline)) int and_hi_bit_set(int j, long long a)
{
  return j && (1LL << 40); /* 1 */
}

/* Control: `||` of the same operands. */
__attribute__((noinline)) int or_mul_zero(int j, long long a)
{
  return j || (a * 0); /* 1 */
}

/* The JUMPIF branch of the fold: the compare drove a conditional jump. */
__attribute__((noinline)) int branch_zero(int j, long long a)
{
  if (j && (a * 0))
    return 7;
  return 9; /* 9 */
}

__attribute__((noinline)) int branch_nonzero(int j, long long a)
{
  if (j && (a * 3))
    return 7;
  return 9; /* 7 */
}

/* The SELECT branch of the fold. */
__attribute__((noinline)) int select_zero(int j, long long a)
{
  return (j && (a * 0)) ? 7 : 9; /* 9 */
}

__attribute__((noinline)) int select_nonzero(int j, long long a)
{
  return (j && (a * 3)) ? 7 : 9; /* 7 */
}

int main(void)
{
  __builtin_printf("and_mul_zero=%d\n", and_mul_zero(1, 3));       /* 0 */
  __builtin_printf("and_shl_zero=%d\n", and_shl_zero(1, 2));       /* 0 */
  __builtin_printf("and_mask_zero=%d\n", and_mask_zero(1, 3));     /* 0 */
  __builtin_printf("and_shr_zero=%d\n", and_shr_zero(1, 5));       /* 0 */
  __builtin_printf("and_mul_nonzero=%d\n", and_mul_nonzero(1, 3)); /* 1 */
  __builtin_printf("and_hi_bit=%d\n", and_hi_bit_set(1, 3));       /* 1 */
  __builtin_printf("or_mul_zero=%d\n", or_mul_zero(1, 3));         /* 1 */
  __builtin_printf("branch_zero=%d\n", branch_zero(1, 3));         /* 9 */
  __builtin_printf("branch_nonzero=%d\n", branch_nonzero(1, 3));   /* 7 */
  __builtin_printf("select_zero=%d\n", select_zero(1, 3));         /* 9 */
  __builtin_printf("select_nonzero=%d\n", select_nonzero(1, 3));   /* 7 */
  return 0;
}
