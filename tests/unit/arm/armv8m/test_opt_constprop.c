/*
 *  test_opt_constprop.c - suite for ir/opt_constprop.c (constant propagation)
 *
 *  Covers TWO entry points from the same TU:
 *
 *  1. tcc_ir_opt_const_var_prop — finds VAR vregs assigned exactly once with an
 *     immediate (`ASSIGN Vp <- #k`, def_count==1, not addrtaken) and rewrites
 *     later src1/src2 uses of that VAR with the immediate.  When the only uses
 *     are rewritten, the defining ASSIGN is NOP-ed (Phase 3 dead-store cleanup);
 *     a LOAD whose address operand folds to a constant becomes an ASSIGN.
 *
 *  2. tcc_ir_opt_const_prop — folds constants into arithmetic and compares:
 *     `T0 = #5 ADD #3` collapses to `T0 = ASSIGN #8`, a single-def immediate VAR
 *     propagates into a use, and one-constant algebraic identities (X+0 -> X,
 *     X*0 -> 0) simplify.  Non-constant operands are left alone.
 *
 *  Key behaviours / guards verified here:
 *    - const_var_prop POSITIVE: a single-def immediate VAR folds into a later
 *      arithmetic use (src operand becomes the immediate) and, with no other
 *      uses, the def is NOP-ed -> changes > 0.
 *    - const_var_prop POSITIVE: LOAD of a constant VAR address flips to ASSIGN.
 *    - const_var_prop GUARD: a VAR whose interval->addrtaken is set AND whose
 *      address is taken by a *live* LEA must NOT propagate.  changes == 0.
 *    - const_var_prop NEGATIVE: multiply-defined / non-immediate-source VARs are
 *      not constant and are not propagated.  changes == 0.
 *    - const_prop POSITIVE: two-constant fold of an ADD into a single ASSIGN
 *      (no VAR dests -> needs no live intervals).
 *    - const_prop POSITIVE: single-def immediate VAR propagated into an ADD and
 *      then constant-folded to ASSIGN.
 *    - const_prop POSITIVE: X + 0 -> X algebraic simplify (ADD becomes ASSIGN).
 *    - const_prop NEGATIVE: an ADD of two non-constant TEMPs is not folded.
 *
 *  Both passes call tcc_ir_get_live_interval() for every VAR destination, which
 *  exit(1)s when ir->variables_live_intervals is NULL/zero-sized (utb_new()
 *  leaves it so).  Tests that emit VAR destinations therefore allocate a zeroed
 *  interval table first; that table is also where the addrtaken guard reads.
 *
 *  These are isolated tests: a hand-built IR sequence is run through the bare
 *  pass entry point and the resulting instructions are inspected directly.
 */

#include "ir_build.h"

#include "opt_utils.h"
#include "ut.h"

#include <limits.h>

/* Pass entry points (declared in ir/opt.h; forward-declared to avoid pulling in
 * the optimizer engine headers). */
int tcc_ir_opt_const_var_prop(TCCIRState *ir);

int tcc_ir_opt_const_prop_tmp(TCCIRState *ir);
int tcc_ir_opt_global_init_prop(TCCIRState *ir);
int tcc_ir_opt_symref_const_prop(TCCIRState *ir);
int tcc_ir_opt_self_arith_fold(TCCIRState *ir);

#define I32 IROP_BTYPE_INT32
#define I64 IROP_BTYPE_INT64
#define F32 IROP_BTYPE_FLOAT32

/* Encoded vreg helpers for assertions. */
#define VR_TMP(p) TCCIR_ENCODE_VREG(TCCIR_VREG_TYPE_TEMP, (p))
#define VR_VAR(p) TCCIR_ENCODE_VREG(TCCIR_VREG_TYPE_VAR, (p))

/* Both passes dereference ir->variables_live_intervals[pos] for every VAR
 * destination they see.  utb_new() zeroes that pointer/size, which would make
 * tcc_ir_get_live_interval() report "out of bounds" and exit(1).  Allocate a
 * zeroed interval table large enough for all VAR positions a test uses. */
static void utb_alloc_var_intervals(TCCIRState *ir, int count)
{
  ir->variables_live_intervals =
      (IRLiveInterval *)tcc_mallocz(sizeof(IRLiveInterval) * count);
  ir->variables_live_intervals_size = count;
}

/* ============================================================= const_var_prop */

/* POSITIVE: a single-def immediate VAR folds into a later ADD use.
 *   V0 <- #5            [constant def]
 *   T0 = V0 ADD #3      -> src1 rewritten to #5
 * V0 then has no remaining uses, so the def ASSIGN is NOP-ed (Phase 3).
 * changes > 0; the ADD's src1 becomes the immediate 5. */
UT_TEST(test_constvarprop_imm_var_folds_into_use)
{
  TCCIRState *ir = utb_new();
  utb_alloc_var_intervals(ir, 4);

  int idef = utb_emit(ir, TCCIR_OP_ASSIGN, utb_var(0, I32), utb_imm(5, I32), UTB_NONE);
  int iadd = utb_emit(ir, TCCIR_OP_ADD, utb_temp(0, I32), utb_var(0, I32), utb_imm(3, I32));

  int changes = tcc_ir_opt_const_var_prop(ir);

  UT_ASSERT(changes > 0);

  /* The ADD's src1 is now the immediate 5 (no longer a VAR reference). */
  IROperand s1 = utb_src1(ir, iadd);
  UT_ASSERT_EQ(irop_is_immediate(s1), 1);
  UT_ASSERT_EQ((int)irop_get_imm64_ex(ir, s1), 5);

  /* With the only use rewritten, the defining ASSIGN is dead and NOP-ed. */
  UT_ASSERT_EQ(utb_op(ir, idef), TCCIR_OP_NOP);

  utb_free(ir);
  return 0;
}

/* POSITIVE (LOAD -> ASSIGN rewrite): a LOAD whose address operand is a constant
 * VAR folds: src1 becomes the immediate AND the op flips LOAD -> ASSIGN, because
 * the local's address now resolves to a known constant value.
 *   V0 <- #7
 *   T0 = LOAD V0    -> T0 = ASSIGN #7 */
UT_TEST(test_constvarprop_load_of_const_var_becomes_assign)
{
  TCCIRState *ir = utb_new();
  utb_alloc_var_intervals(ir, 4);

  utb_emit(ir, TCCIR_OP_ASSIGN, utb_var(0, I32), utb_imm(7, I32), UTB_NONE);
  int iload = utb_emit(ir, TCCIR_OP_LOAD, utb_temp(0, I32), utb_var(0, I32), UTB_NONE);

  int changes = tcc_ir_opt_const_var_prop(ir);

  UT_ASSERT(changes > 0);
  UT_ASSERT_EQ(utb_op(ir, iload), TCCIR_OP_ASSIGN);
  IROperand s1 = utb_src1(ir, iload);
  UT_ASSERT_EQ(irop_is_immediate(s1), 1);
  UT_ASSERT_EQ((int)irop_get_imm64_ex(ir, s1), 7);

  utb_free(ir);
  return 0;
}

/* GUARD (address-taken): V0 is single-def immediate, BUT its address is taken by
 * a live LEA and interval->addrtaken is set, so the value can be mutated through
 * the alias.  The pass must NOT propagate V0 into the later use.
 *
 *   V0 <- #5
 *   V1 = &V0          [LEA: address of V0 taken]
 *   T0 = V1 ADD #1    [reads V1 -> the LEA is "live", so refresh keeps addrtaken]
 *   T1 = V0 ADD #9    [use of V0 that must remain a VAR reference]
 *
 * Without a live LEA, refresh_stale_var_addrtaken() would clear addrtaken and
 * the value would propagate; the live LEA + addrtaken flag is what blocks it. */
UT_TEST(test_constvarprop_addrtaken_var_not_propagated)
{
  TCCIRState *ir = utb_new();
  utb_alloc_var_intervals(ir, 4);
  /* Mark V0's address as taken (frontend would set this for `&v`). */
  ir->variables_live_intervals[0].addrtaken = 1;

  utb_emit(ir, TCCIR_OP_ASSIGN, utb_var(0, I32), utb_imm(5, I32), UTB_NONE);
  utb_emit(ir, TCCIR_OP_LEA, utb_var(1, I32), utb_var(0, I32), UTB_NONE);
  utb_emit(ir, TCCIR_OP_ADD, utb_temp(0, I32), utb_var(1, I32), utb_imm(1, I32));
  int iuse = utb_emit(ir, TCCIR_OP_ADD, utb_temp(1, I32), utb_var(0, I32), utb_imm(9, I32));

  int changes = tcc_ir_opt_const_var_prop(ir);

  UT_ASSERT_EQ(changes, 0);
  /* The use of V0 is untouched: src1 still references VAR 0, not an immediate. */
  IROperand s1 = utb_src1(ir, iuse);
  UT_ASSERT_EQ(irop_is_immediate(s1), 0);
  UT_ASSERT_EQ(utb_vreg(s1), VR_VAR(0));

  utb_free(ir);
  return 0;
}

/* POSITIVE (stale address-taken): if the only LEA of V0 writes to a dead TMP,
 * refresh_stale_var_addrtaken() clears interval->addrtaken and lets the
 * constant propagate in the same pass.
 *
 *   V0 <- #5
 *   T9 = &V0          [dead address value]
 *   T0 = V0 ADD #1    -> src1 rewritten to #5 */
UT_TEST(test_constvarprop_dead_lea_clears_addrtaken)
{
  TCCIRState *ir = utb_new();
  utb_alloc_var_intervals(ir, 4);
  ir->variables_live_intervals[0].addrtaken = 1;

  utb_emit(ir, TCCIR_OP_ASSIGN, utb_var(0, I32), utb_imm(5, I32), UTB_NONE);
  utb_emit(ir, TCCIR_OP_LEA, utb_temp(9, I32), utb_var(0, I32), UTB_NONE);
  int iuse = utb_emit(ir, TCCIR_OP_ADD, utb_temp(0, I32), utb_var(0, I32), utb_imm(1, I32));

  int changes = tcc_ir_opt_const_var_prop(ir);

  UT_ASSERT(changes > 0);
  UT_ASSERT_EQ(ir->variables_live_intervals[0].addrtaken, 0);
  IROperand s1 = utb_src1(ir, iuse);
  UT_ASSERT_EQ(irop_is_immediate(s1), 1);
  UT_ASSERT_EQ((int)irop_get_imm64_ex(ir, s1), 5);

  utb_free(ir);
  return 0;
}

/* GUARD: if a LEA writes &V0 into V1 and V1's own address is taken, &V0 has
 * escaped through an address-taken destination even when V1 is not value-read.
 * V0 must keep addrtaken and remain unpropagated. */
UT_TEST(test_constvarprop_lea_dest_addrtaken_keeps_source_addrtaken)
{
  TCCIRState *ir = utb_new();
  utb_alloc_var_intervals(ir, 4);
  ir->variables_live_intervals[0].addrtaken = 1;

  utb_emit(ir, TCCIR_OP_ASSIGN, utb_var(0, I32), utb_imm(5, I32), UTB_NONE);
  utb_emit(ir, TCCIR_OP_LEA, utb_var(1, I32), utb_var(0, I32), UTB_NONE);
  utb_emit(ir, TCCIR_OP_LEA, utb_temp(9, I32), utb_var(1, I32), UTB_NONE);
  int iuse = utb_emit(ir, TCCIR_OP_ADD, utb_temp(0, I32), utb_var(0, I32), utb_imm(9, I32));

  int changes = tcc_ir_opt_const_var_prop(ir);

  UT_ASSERT_EQ(changes, 0);
  UT_ASSERT_EQ(ir->variables_live_intervals[0].addrtaken, 1);
  IROperand s1 = utb_src1(ir, iuse);
  UT_ASSERT_EQ(irop_is_immediate(s1), 0);
  UT_ASSERT_EQ(utb_vreg(s1), VR_VAR(0));

  utb_free(ir);
  return 0;
}

/* GUARD: STORE through an lval TMP destination reads the pointer value.  A LEA
 * feeding that TMP is therefore live, so V0 remains address-taken and is not
 * propagated. */
UT_TEST(test_constvarprop_store_lval_dest_keeps_lea_live)
{
  TCCIRState *ir = utb_new();
  utb_alloc_var_intervals(ir, 4);
  ir->variables_live_intervals[0].addrtaken = 1;

  utb_emit(ir, TCCIR_OP_ASSIGN, utb_var(0, I32), utb_imm(5, I32), UTB_NONE);
  utb_emit(ir, TCCIR_OP_LEA, utb_temp(1, I32), utb_var(0, I32), UTB_NONE);
  utb_emit(ir, TCCIR_OP_STORE, utb_lval(utb_temp(1, I32)), utb_imm(99, I32), UTB_NONE);
  int iuse = utb_emit(ir, TCCIR_OP_ADD, utb_temp(0, I32), utb_var(0, I32), utb_imm(9, I32));

  int changes = tcc_ir_opt_const_var_prop(ir);

  UT_ASSERT_EQ(changes, 0);
  UT_ASSERT_EQ(ir->variables_live_intervals[0].addrtaken, 1);
  IROperand s1 = utb_src1(ir, iuse);
  UT_ASSERT_EQ(irop_is_immediate(s1), 0);
  UT_ASSERT_EQ(utb_vreg(s1), VR_VAR(0));

  utb_free(ir);
  return 0;
}

/* NEGATIVE (multiply defined): a VAR assigned an immediate twice is not a single
 * constant (def_count > 1 -> is_constant cleared), so it is not propagated.
 *   V0 <- #5
 *   V0 <- #6
 *   T0 = V0 ADD #1   -> NOT rewritten (still V0) */
UT_TEST(test_constvarprop_multiply_defined_not_propagated)
{
  TCCIRState *ir = utb_new();
  utb_alloc_var_intervals(ir, 4);

  utb_emit(ir, TCCIR_OP_ASSIGN, utb_var(0, I32), utb_imm(5, I32), UTB_NONE);
  utb_emit(ir, TCCIR_OP_ASSIGN, utb_var(0, I32), utb_imm(6, I32), UTB_NONE);
  int iuse = utb_emit(ir, TCCIR_OP_ADD, utb_temp(0, I32), utb_var(0, I32), utb_imm(1, I32));

  int changes = tcc_ir_opt_const_var_prop(ir);

  UT_ASSERT_EQ(changes, 0);
  IROperand s1 = utb_src1(ir, iuse);
  UT_ASSERT_EQ(irop_is_immediate(s1), 0);
  UT_ASSERT_EQ(utb_vreg(s1), VR_VAR(0));

  utb_free(ir);
  return 0;
}

/* NEGATIVE (non-immediate source): a VAR assigned from another vreg (not an
 * immediate, not a symref) is not constant, so it is not propagated.
 *   V0 <- T9          (source is a TEMP, not a constant)
 *   T0 = V0 ADD #1    -> NOT rewritten (still V0) */
UT_TEST(test_constvarprop_nonconst_source_not_propagated)
{
  TCCIRState *ir = utb_new();
  utb_alloc_var_intervals(ir, 4);

  utb_emit(ir, TCCIR_OP_ASSIGN, utb_var(0, I32), utb_temp(9, I32), UTB_NONE);
  int iuse = utb_emit(ir, TCCIR_OP_ADD, utb_temp(0, I32), utb_var(0, I32), utb_imm(1, I32));

  int changes = tcc_ir_opt_const_var_prop(ir);

  UT_ASSERT_EQ(changes, 0);
  IROperand s1 = utb_src1(ir, iuse);
  UT_ASSERT_EQ(irop_is_immediate(s1), 0);
  UT_ASSERT_EQ(utb_vreg(s1), VR_VAR(0));

  utb_free(ir);
  return 0;
}

/* Helper for 64-bit immediates that don't fit in int32_t. */
static IROperand utb_imm64(TCCIRState *ir, int64_t val, int btype)
{
  uint32_t pool_idx = tcc_ir_pool_add_i64(ir, val);
  return irop_make_i64(-1, pool_idx, btype);
}

/* ================================================= more const_var_prop tests */

/* IDEMPOTENCE: const_var_prop reaches a fixpoint in one iteration; a second
 * run makes no further changes. */
UT_TEST(test_constvarprop_idempotent)
{
  TCCIRState *ir = utb_new();
  utb_alloc_var_intervals(ir, 4);

  int idef = utb_emit(ir, TCCIR_OP_ASSIGN, utb_var(0, I32), utb_imm(5, I32), UTB_NONE);
  int iadd = utb_emit(ir, TCCIR_OP_ADD, utb_temp(0, I32), utb_var(0, I32), utb_imm(3, I32));

  int total = utb_run_to_fixpoint(ir, tcc_ir_opt_const_var_prop, 5);
  UT_ASSERT(total > 0);
  IROperand s1 = utb_src1(ir, iadd);
  UT_ASSERT_EQ(irop_is_immediate(s1), 1);
  UT_ASSERT_EQ((int)irop_get_imm64_ex(ir, s1), 5);
  UT_ASSERT_EQ(utb_op(ir, idef), TCCIR_OP_NOP);
  UT_ASSERT_EQ(utb_assert_wellformed(ir, 8), 0);

  utb_free(ir);
  return 0;
}

/* POSITIVE: a large (ARM pool-load) immediate assigned to a VAR is still
 * propagated when it has only a single use. */
UT_TEST(test_constvarprop_large_imm_single_use)
{
  TCCIRState *ir = utb_new();
  utb_alloc_var_intervals(ir, 4);

  int idef = utb_emit(ir, TCCIR_OP_ASSIGN, utb_var(0, I32), utb_imm(0x12345678, I32), UTB_NONE);
  int iuse = utb_emit(ir, TCCIR_OP_ADD, utb_temp(0, I32), utb_var(0, I32), utb_imm(0, I32));

  int changes = tcc_ir_opt_const_var_prop(ir);
  UT_ASSERT(changes > 0);
  IROperand s1 = utb_src1(ir, iuse);
  UT_ASSERT_EQ(irop_is_immediate(s1), 1);
  UT_ASSERT_EQ((int)irop_get_imm64_ex(ir, s1), 0x12345678);
  UT_ASSERT_EQ(utb_op(ir, idef), TCCIR_OP_NOP);
  UT_ASSERT_EQ(utb_assert_wellformed(ir, 8), 0);

  utb_free(ir);
  return 0;
}

/* GUARD: a VAR whose source is a stack-offset operand (not an immediate/symref)
 * is not treated as constant. */
UT_TEST(test_constvarprop_stackoff_source_not_propagated)
{
  TCCIRState *ir = utb_new();
  utb_alloc_var_intervals(ir, 4);

  IROperand slot = utb_stackoff(0, 0, 0, 0, I32);
  utb_emit(ir, TCCIR_OP_ASSIGN, utb_var(0, I32), slot, UTB_NONE);
  int iuse = utb_emit(ir, TCCIR_OP_ADD, utb_temp(0, I32), utb_var(0, I32), utb_imm(1, I32));

  int changes = tcc_ir_opt_const_var_prop(ir);
  UT_ASSERT_EQ(changes, 0);
  UT_ASSERT_EQ(utb_vreg(utb_src1(ir, iuse)), VR_VAR(0));
  UT_ASSERT_EQ(utb_assert_wellformed(ir, 8), 0);

  utb_free(ir);
  return 0;
}

/* GUARD: a 64-bit immediate assigned into a 32-bit temp must be tracked as the
 * truncated 32-bit value.  This mirrors `(int)(long long)(V2SI){2,2}` after
 * known_bits folds the 64-bit stack load to `0x0000000200000002`: the following
 * int temp is `2`, so `temp != 2` is false. */
UT_TEST(test_constproptmp_i64_to_i32_assign_truncates_fact)
{
  TCCIRState *ir = utb_new();
  utb_pools_init(ir);

  int64_t packed = ((int64_t)2 << 32) | 2;
  utb_emit(ir, TCCIR_OP_ASSIGN, utb_temp(0, I64), utb_imm64(ir, packed, I64), UTB_NONE);
  utb_emit(ir, TCCIR_OP_ASSIGN, utb_temp(1, I32), utb_temp(0, I64), UTB_NONE);
  int icmp = utb_emit(ir, TCCIR_OP_CMP, UTB_NONE, utb_temp(1, I32), utb_imm(2, I32));
  int iset = utb_emit(ir, TCCIR_OP_SETIF, utb_temp(2, I32), utb_imm(TOK_NE, I32), UTB_NONE);

  int changes = tcc_ir_opt_const_prop_tmp(ir);

  UT_ASSERT(changes > 0);
  UT_ASSERT_EQ(utb_op(ir, icmp), TCCIR_OP_NOP);
  UT_ASSERT_EQ(utb_op(ir, iset), TCCIR_OP_ASSIGN);
  UT_ASSERT_EQ((int)irop_get_imm64_ex(ir, utb_src1(ir, iset)), 0);
  UT_ASSERT_EQ(utb_assert_wellformed(ir, 4), 0);
  utb_free(ir);
  return 0;
}

/* GUARD: TMP constants are not propagated into IJUMP.  The target address must
 * remain a register operand for the backend. */
UT_TEST(test_constproptmp_ijump_keeps_register_operand)
{
  TCCIRState *ir = utb_new();

  utb_emit(ir, TCCIR_OP_ASSIGN, utb_temp(1, I32), utb_imm(123, I32), UTB_NONE);
  int ijump = utb_emit(ir, TCCIR_OP_IJUMP, UTB_NONE, utb_temp(1, I32), UTB_NONE);

  int changes = tcc_ir_opt_const_prop_tmp(ir);

  UT_ASSERT_EQ(changes, 0);
  UT_ASSERT_EQ(utb_vreg(utb_src1(ir, ijump)), VR_TMP(1));
  UT_ASSERT_EQ(utb_assert_wellformed(ir, 4), 0);
  utb_free(ir);
  return 0;
}

/* POSITIVE: SWITCH_TABLE with a known TMP index becomes a direct JUMP to the
 * selected case target. */
UT_TEST(test_constproptmp_switch_table_const_index_to_case_jump)
{
  TCCIRState *ir = utb_new();
  TCCIRSwitchTable *tables = tcc_mallocz(sizeof(*tables));
  int *targets = tcc_mallocz(sizeof(int) * 3);
  targets[0] = 10;
  targets[1] = 20;
  targets[2] = 30;
  tables[0].default_target = 99;
  tables[0].targets = targets;
  tables[0].num_entries = 3;
  ir->switch_tables = tables;
  ir->num_switch_tables = 1;

  utb_emit(ir, TCCIR_OP_ASSIGN, utb_temp(1, I32), utb_imm(2, I32), UTB_NONE);
  int isw = utb_emit(ir, TCCIR_OP_SWITCH_TABLE, UTB_NONE, utb_temp(1, I32), utb_imm(0, I32));

  int changes = tcc_ir_opt_const_prop_tmp(ir);

  UT_ASSERT(changes > 0);
  UT_ASSERT_EQ(utb_op(ir, isw), TCCIR_OP_JUMP);
  UT_ASSERT_EQ((int)irop_get_imm64_ex(ir, utb_dest(ir, isw)), 30);

  tcc_free(targets);
  tcc_free(tables);
  ir->switch_tables = NULL;
  ir->num_switch_tables = 0;
  utb_free(ir);
  return 0;
}

/* POSITIVE: out-of-range constant SWITCH_TABLE indices jump to the default
 * target rather than indexing the case array. */
UT_TEST(test_constproptmp_switch_table_const_index_to_default_jump)
{
  TCCIRState *ir = utb_new();
  TCCIRSwitchTable *tables = tcc_mallocz(sizeof(*tables));
  int *targets = tcc_mallocz(sizeof(int) * 2);
  targets[0] = 10;
  targets[1] = 20;
  tables[0].default_target = 77;
  tables[0].targets = targets;
  tables[0].num_entries = 2;
  ir->switch_tables = tables;
  ir->num_switch_tables = 1;

  utb_emit(ir, TCCIR_OP_ASSIGN, utb_temp(1, I32), utb_imm(5, I32), UTB_NONE);
  int isw = utb_emit(ir, TCCIR_OP_SWITCH_TABLE, UTB_NONE, utb_temp(1, I32), utb_imm(0, I32));

  int changes = tcc_ir_opt_const_prop_tmp(ir);

  UT_ASSERT(changes > 0);
  UT_ASSERT_EQ(utb_op(ir, isw), TCCIR_OP_JUMP);
  UT_ASSERT_EQ((int)irop_get_imm64_ex(ir, utb_dest(ir, isw)), 77);

  tcc_free(targets);
  tcc_free(tables);
  ir->switch_tables = NULL;
  ir->num_switch_tables = 0;
  utb_free(ir);
  return 0;
}

/* ============================================================ global_init_prop
 *
 * tcc_ir_opt_global_init_prop reads the initialized value of a const/static
 * global out of its section data and folds a LOAD (or read-side `is_sym &&
 * is_lval` deref operand) into an immediate.  In this isolated harness elfsym()
 * is stubbed to return NULL, so the data-read fold can never reach the section;
 * every test here therefore drives the GATE logic (linkage/attribute/type
 * filters) and asserts the pass makes no change.  The gates exercised are the
 * load-bearing safety filters that decide whether a symbol's value is foldable
 * at all. */

/* Build a SYMREF operand for a global `sym` with a chosen addend, lval flag and
 * btype.  is_local=0, is_const flag passed through; mirrors the production
 * `&sym` deref operand shape that global_init_prop inspects. */
static IROperand utb_gsymref(TCCIRState *ir, Sym *sym, int32_t addend, int is_lval, int is_const, int btype)
{
  uint32_t sidx = tcc_ir_pool_add_symref(ir, sym, addend, 0);
  return irop_make_symref(0, sidx, is_lval, btype);
}

/* NULL-IR guard. */
UT_TEST(test_globalinitprop_null_ir)
{
  UT_ASSERT_EQ(tcc_ir_opt_global_init_prop(NULL), 0);
  return 0;
}

/* GUARD: no instructions -> 0. */
UT_TEST(test_globalinitprop_empty)
{
  TCCIRState *ir = utb_new();
  UT_ASSERT_EQ(tcc_ir_opt_global_init_prop(ir), 0);
  utb_free(ir);
  return 0;
}

/* GUARD: a LOAD whose address operand is NOT a symref (a plain VAR) is ignored —
 * the pass only considers `is_sym && is_lval` operands. */
UT_TEST(test_globalinitprop_non_sym_operand_no_fold)
{
  TCCIRState *ir = utb_new();
  utb_alloc_var_intervals(ir, 4);
  int iload = utb_emit(ir, TCCIR_OP_LOAD, utb_temp(0, I32), utb_var(0, I32), UTB_NONE);
  int changes = tcc_ir_opt_global_init_prop(ir);
  UT_ASSERT_EQ(changes, 0);
  UT_ASSERT_EQ(utb_op(ir, iload), TCCIR_OP_LOAD);
  utb_free(ir);
  return 0;
}

/* GUARD: a symref operand that is NOT is_lval (an address-by-value, not a
 * read-side deref) is skipped — only is_sym && is_lval operands are folded. */
UT_TEST(test_globalinitprop_non_lval_symref_no_fold)
{
  TCCIRState *ir = utb_new();
  utb_pools_init(ir);
  static Sym gsym;
  gsym.a = (struct SymAttr){0};
  gsym.type.t = VT_INT | VT_CONSTANT;
  gsym.type.ref = NULL;
  /* is_lval=0 -> address-by-value, not a deref the pass folds. */
  IROperand sref = utb_gsymref(ir, &gsym, 0, /*is_lval*/ 0, /*is_const*/ 1, I32);
  int iadd = utb_emit(ir, TCCIR_OP_ADD, utb_temp(0, I32), sref, utb_imm(1, I32));
  int changes = tcc_ir_opt_global_init_prop(ir);
  UT_ASSERT_EQ(changes, 0);
  UT_ASSERT_EQ(utb_op(ir, iadd), TCCIR_OP_ADD);
  utb_free(ir);
  return 0;
}

/* GUARD (weak): a const+static global whose symbol is weak must not be folded —
 * a weak symbol may be overridden at link time with a different initializer. */
UT_TEST(test_globalinitprop_weak_sym_guard)
{
  TCCIRState *ir = utb_new();
  utb_pools_init(ir);
  static Sym gsym;
  gsym.a = (struct SymAttr){0};
  gsym.a.weak = 1;
  gsym.type.t = VT_INT | VT_CONSTANT | VT_STATIC;
  gsym.type.ref = NULL;
  IROperand addr = utb_gsymref(ir, &gsym, 0, /*is_lval*/ 1, /*is_const*/ 1, I32);
  int iload = utb_emit(ir, TCCIR_OP_LOAD, utb_temp(0, I32), addr, UTB_NONE);
  int changes = tcc_ir_opt_global_init_prop(ir);
  UT_ASSERT_EQ(changes, 0);
  UT_ASSERT_EQ(utb_op(ir, iload), TCCIR_OP_LOAD);
  utb_free(ir);
  return 0;
}

/* GUARD (volatile): a volatile-qualified global is never foldable — each access
 * must hit memory. */
UT_TEST(test_globalinitprop_volatile_guard)
{
  TCCIRState *ir = utb_new();
  utb_pools_init(ir);
  static Sym gsym;
  gsym.a = (struct SymAttr){0};
  gsym.type.t = VT_INT | VT_CONSTANT | VT_STATIC | VT_VOLATILE;
  gsym.type.ref = NULL;
  IROperand addr = utb_gsymref(ir, &gsym, 0, /*is_lval*/ 1, /*is_const*/ 1, I32);
  int iload = utb_emit(ir, TCCIR_OP_LOAD, utb_temp(0, I32), addr, UTB_NONE);
  int changes = tcc_ir_opt_global_init_prop(ir);
  UT_ASSERT_EQ(changes, 0);
  UT_ASSERT_EQ(utb_op(ir, iload), TCCIR_OP_LOAD);
  utb_free(ir);
  return 0;
}

/* GUARD (linkage): a non-static, non-const global (ordinary external/automatic
 * linkage) is not foldable — its definitive initializer is not knowable here. */
UT_TEST(test_globalinitprop_nonstatic_nonconst_guard)
{
  TCCIRState *ir = utb_new();
  utb_pools_init(ir);
  static Sym gsym;
  gsym.a = (struct SymAttr){0};
  gsym.type.t = VT_INT; /* neither VT_STATIC nor VT_CONSTANT */
  gsym.type.ref = NULL;
  IROperand addr = utb_gsymref(ir, &gsym, 0, /*is_lval*/ 1, /*is_const*/ 0, I32);
  int iload = utb_emit(ir, TCCIR_OP_LOAD, utb_temp(0, I32), addr, UTB_NONE);
  int changes = tcc_ir_opt_global_init_prop(ir);
  UT_ASSERT_EQ(changes, 0);
  UT_ASSERT_EQ(utb_op(ir, iload), TCCIR_OP_LOAD);
  utb_free(ir);
  return 0;
}

/* PATH (non-const static, not late-reopt phase): a non-const static global,
 * with its address never taken, is deferred — the pass flags the current
 * function for end-of-TU re-optimization (func_late_reopt) and makes no change
 * this pass.  This exercises the late_reopt recording branch.  We set/restore
 * tcc_state->cur_func_sym and ir_late_reopt_phase around the call so we don't
 * leave global state mutated for sibling tests. */
UT_TEST(test_globalinitprop_nonconst_static_records_late_reopt)
{
  TCCIRState *ir = utb_new();
  utb_pools_init(ir);

  static Sym gsym;
  gsym.a = (struct SymAttr){0};
  gsym.a.addrtaken = 0;
  gsym.type.t = VT_INT | VT_STATIC; /* static, not const */
  gsym.type.ref = NULL;

  static Sym func_sym, func_ref;
  func_ref.f.func_late_reopt = 0;
  func_sym.type.ref = &func_ref;

  Sym *saved_func = tcc_state->cur_func_sym;
  int saved_phase = tcc_state->ir_late_reopt_phase;
  tcc_state->cur_func_sym = &func_sym;
  tcc_state->ir_late_reopt_phase = 0; /* not the late phase */

  IROperand addr = utb_gsymref(ir, &gsym, 0, /*is_lval*/ 1, /*is_const*/ 0, I32);
  int iload = utb_emit(ir, TCCIR_OP_LOAD, utb_temp(0, I32), addr, UTB_NONE);
  int changes = tcc_ir_opt_global_init_prop(ir);

  tcc_state->cur_func_sym = saved_func;
  tcc_state->ir_late_reopt_phase = saved_phase;

  UT_ASSERT_EQ(changes, 0);
  UT_ASSERT_EQ(utb_op(ir, iload), TCCIR_OP_LOAD);
  /* The deferral branch must have recorded the function for late re-opt. */
  UT_ASSERT_EQ((int)func_ref.f.func_late_reopt, 1);
  utb_free(ir);
  return 0;
}

/* PATH (const global, all gates pass, no section): a const global passes every
 * linkage/attribute/type gate and reaches elfsym(), which the harness stub
 * returns NULL for — so the fold bails at the no-ELF-symbol check.  Confirms the
 * full gate chain is traversed without firing (changes==0) and the LOAD is
 * intact. */
UT_TEST(test_globalinitprop_const_reaches_elfsym_no_section)
{
  TCCIRState *ir = utb_new();
  utb_pools_init(ir);
  static Sym gsym;
  gsym.a = (struct SymAttr){0};
  gsym.type.t = VT_INT | VT_CONSTANT;
  gsym.type.ref = NULL;
  IROperand addr = utb_gsymref(ir, &gsym, 0, /*is_lval*/ 1, /*is_const*/ 1, I32);
  int iload = utb_emit(ir, TCCIR_OP_LOAD, utb_temp(0, I32), addr, UTB_NONE);
  int changes = tcc_ir_opt_global_init_prop(ir);
  UT_ASSERT_EQ(changes, 0);
  UT_ASSERT_EQ(utb_op(ir, iload), TCCIR_OP_LOAD);
  utb_free(ir);
  return 0;
}

/* =========================================================== symref_const_prop
 *
 * Propagate `ASSIGN T <- &S+addend` (a symref-by-value, not is_lval) into later
 * uses of T within the same straight-line block; each use becomes a fresh symref
 * carrying the same sym+addend, preserving the use-site lval/unsigned flags.
 * Restricted to TMP defs; cleared at control-flow boundaries. */

/* NULL / empty guards. */
UT_TEST(test_symrefconstprop_null_ir)
{
  UT_ASSERT_EQ(tcc_ir_opt_symref_const_prop(NULL), 0);
  return 0;
}

/* GUARD: no TMP destinations at all -> max_tmp_pos==0 early return. */
UT_TEST(test_symrefconstprop_no_tmp_dest)
{
  TCCIRState *ir = utb_new();
  utb_pools_init(ir);
  utb_alloc_var_intervals(ir, 4);
  utb_emit(ir, TCCIR_OP_ASSIGN, utb_var(0, I32), utb_imm(5, I32), UTB_NONE);
  int changes = tcc_ir_opt_symref_const_prop(ir);
  UT_ASSERT_EQ(changes, 0);
  utb_free(ir);
  return 0;
}

/* POSITIVE: `ASSIGN T0 <- &S` then a later `ADD T1 <- T0, #4`.  The use of T0 in
 * the ADD is rewritten to a symref for S; the tracked def stays.  changes>0 and
 * the ADD's src1 becomes a sym operand referencing the same Sym. */
UT_TEST(test_symrefconstprop_propagates_into_use)
{
  TCCIRState *ir = utb_new();
  utb_pools_init(ir);
  static Sym s;
  s.v = 0;
  IROperand sref = utb_gsymref(ir, &s, 0, /*is_lval*/ 0, /*is_const*/ 1, I32);
  utb_emit(ir, TCCIR_OP_ASSIGN, utb_temp(0, I32), sref, UTB_NONE);
  int iuse = utb_emit(ir, TCCIR_OP_ADD, utb_temp(1, I32), utb_temp(0, I32), utb_imm(4, I32));

  int changes = tcc_ir_opt_symref_const_prop(ir);
  UT_ASSERT(changes > 0);
  IROperand s1 = utb_src1(ir, iuse);
  UT_ASSERT_EQ((int)irop_is_sym(s1), 1);
  UT_ASSERT_EQ(irop_get_sym_ex(ir, s1), &s);
  utb_free(ir);
  return 0;
}

/* POSITIVE (addend + lval-flag preservation): `ASSIGN T0 <- &S+12`, then a
 * deref use `LOAD T1 <- T0` (src1 is_lval).  The substituted symref carries the
 * same Sym and addend, and preserves the use's is_lval flag so the result is a
 * lval-symref (a memory deref of &S+12). */
UT_TEST(test_symrefconstprop_preserves_addend_and_lval)
{
  TCCIRState *ir = utb_new();
  utb_pools_init(ir);
  static Sym s;
  s.v = 0;
  IROperand sref = utb_gsymref(ir, &s, 12, /*is_lval*/ 0, /*is_const*/ 1, I32);
  utb_emit(ir, TCCIR_OP_ASSIGN, utb_temp(0, I32), sref, UTB_NONE);
  /* Use is an lval deref of T0. */
  int iuse = utb_emit(ir, TCCIR_OP_LOAD, utb_temp(1, I32), utb_lval(utb_temp(0, I32)), UTB_NONE);

  int changes = tcc_ir_opt_symref_const_prop(ir);
  UT_ASSERT(changes > 0);
  IROperand s1 = utb_src1(ir, iuse);
  UT_ASSERT_EQ((int)irop_is_sym(s1), 1);
  UT_ASSERT_EQ((int)s1.is_lval, 1);
  IRPoolSymref *ref = irop_get_symref_ex(ir, s1);
  UT_ASSERT(ref != NULL);
  UT_ASSERT_EQ(ref->sym, &s);
  UT_ASSERT_EQ((int)ref->addend, 12);
  utb_free(ir);
  return 0;
}

/* GUARD (lval source not tracked): `ASSIGN T0 <- *(&S)` where the source symref
 * is is_lval (a memory deref, not an address constant) must NOT be tracked — the
 * tracked value is the address, not the loaded contents.  A later use of T0 is
 * left as a plain vreg. */
UT_TEST(test_symrefconstprop_lval_source_not_tracked)
{
  TCCIRState *ir = utb_new();
  utb_pools_init(ir);
  static Sym s;
  s.v = 0;
  /* is_lval=1 -> source is a deref, not an address-by-value. */
  IROperand sref = utb_gsymref(ir, &s, 0, /*is_lval*/ 1, /*is_const*/ 1, I32);
  utb_emit(ir, TCCIR_OP_ASSIGN, utb_temp(0, I32), sref, UTB_NONE);
  int iuse = utb_emit(ir, TCCIR_OP_ADD, utb_temp(1, I32), utb_temp(0, I32), utb_imm(4, I32));

  int changes = tcc_ir_opt_symref_const_prop(ir);
  UT_ASSERT_EQ(changes, 0);
  IROperand s1 = utb_src1(ir, iuse);
  UT_ASSERT_EQ((int)irop_is_sym(s1), 0);
  UT_ASSERT_EQ(utb_vreg(s1), VR_TMP(0));
  utb_free(ir);
  return 0;
}

/* GUARD (redefinition invalidates): a tracked T0 that is overwritten by a
 * non-ASSIGN op (an arithmetic def) before its use must not propagate the stale
 * symref — the pass's def-write branch clears map[T0].
 *   T0 <- &S
 *   T0 = T9 ADD #1  (redef -> map[T0] invalidated)
 *   T1 = T0 ADD #4  -> NOT substituted with a symref
 *
 * NOTE: the first use (T0 in the redefining ADD's src1) is itself substituted
 * with the symref before T0 is overwritten — that is the pass's documented
 * forward-substitution behaviour and is independent of the invalidation we are
 * pinning here.  We therefore assert specifically that the *post-redef* use
 * (the second ADD) is NOT a symref. */
UT_TEST(test_symrefconstprop_redef_invalidates)
{
  TCCIRState *ir = utb_new();
  utb_pools_init(ir);
  static Sym s;
  s.v = 0;
  IROperand sref = utb_gsymref(ir, &s, 0, /*is_lval*/ 0, /*is_const*/ 1, I32);
  utb_emit(ir, TCCIR_OP_ASSIGN, utb_temp(0, I32), sref, UTB_NONE);
  /* Redefine T0 via an ADD whose operands do NOT read T0 (use T9), so the only
   * effect is to overwrite T0 and invalidate the tracked symref. */
  utb_emit(ir, TCCIR_OP_ADD, utb_temp(0, I32), utb_temp(9, I32), utb_imm(1, I32));
  int iuse = utb_emit(ir, TCCIR_OP_ADD, utb_temp(1, I32), utb_temp(0, I32), utb_imm(4, I32));

  tcc_ir_opt_symref_const_prop(ir);
  /* The post-redef use of T0 must remain a plain vreg (no stale symref). */
  IROperand s1 = utb_src1(ir, iuse);
  UT_ASSERT_EQ((int)irop_is_sym(s1), 0);
  UT_ASSERT_EQ(utb_vreg(s1), VR_TMP(0));
  utb_free(ir);
  return 0;
}

/* GUARD (ASSIGN redefinition invalidates): a tracked T0 overwritten by a second
 * ASSIGN whose source is NOT a non-lval symref must also clear map[T0].  This
 * exercises the ASSIGN branch's fall-through to invalidation: the inner record
 * does nothing (source is a tmp, not an address-by-value symref), so the write
 * must still kill the stale tracking.
 *   T0 <- &S            (records T0 -> &S)
 *   T0 <- T9            (ASSIGN, source is a tmp: records nothing -> invalidate)
 *   T1 = T0 ADD #4      -> NOT substituted (no stale symref survives)
 * Before the fix the `else if` split skipped invalidation here and the final ADD
 * was rewritten to the stale symref (changes==1). */
UT_TEST(test_symrefconstprop_assign_redef_invalidates)
{
  TCCIRState *ir = utb_new();
  utb_pools_init(ir);
  static Sym s;
  s.v = 0;
  IROperand sref = utb_gsymref(ir, &s, 0, /*is_lval*/ 0, /*is_const*/ 1, I32);
  utb_emit(ir, TCCIR_OP_ASSIGN, utb_temp(0, I32), sref, UTB_NONE);
  /* Redefine T0 via a second ASSIGN from a plain tmp (T9): not a symref copy,
   * so the record branch must fall through and invalidate the tracked T0. */
  utb_emit(ir, TCCIR_OP_ASSIGN, utb_temp(0, I32), utb_temp(9, I32), UTB_NONE);
  int iuse = utb_emit(ir, TCCIR_OP_ADD, utb_temp(1, I32), utb_temp(0, I32), utb_imm(4, I32));

  int changes = tcc_ir_opt_symref_const_prop(ir);
  /* No use is rewritten: the only candidate (the ADD's T0) was invalidated. */
  UT_ASSERT_EQ(changes, 0);
  IROperand s1 = utb_src1(ir, iuse);
  UT_ASSERT_EQ((int)irop_is_sym(s1), 0);
  UT_ASSERT_EQ(utb_vreg(s1), VR_TMP(0));
  utb_free(ir);
  return 0;
}

/* GUARD (block boundary clears tracking): a JUMPIF between the def and the use
 * ends the straight-line region, so the symref must not cross the merge.
 *   T0 <- &S
 *   JUMPIF cond -> L     (clears tracked map)
 * L:T1 = T0 ADD #4       -> NOT substituted (jump target is a block start) */
UT_TEST(test_symrefconstprop_block_boundary_clears)
{
  TCCIRState *ir = utb_new();
  utb_pools_init(ir);
  static Sym s;
  s.v = 0;
  IROperand sref = utb_gsymref(ir, &s, 0, /*is_lval*/ 0, /*is_const*/ 1, I32);
  utb_emit(ir, TCCIR_OP_ASSIGN, utb_temp(0, I32), sref, UTB_NONE);
  /* JUMPIF to index 2 (the use) — makes index 2 a block start. */
  utb_emit(ir, TCCIR_OP_JUMPIF, utb_imm(2, I32), utb_imm(0x94, I32), UTB_NONE);
  int iuse = utb_emit(ir, TCCIR_OP_ADD, utb_temp(1, I32), utb_temp(0, I32), utb_imm(4, I32));

  int changes = tcc_ir_opt_symref_const_prop(ir);
  UT_ASSERT_EQ(changes, 0);
  UT_ASSERT_EQ(utb_vreg(utb_src1(ir, iuse)), VR_TMP(0));
  utb_free(ir);
  return 0;
}

/* IDEMPOTENCE: after one pass substitutes T0's use, a second pass finds the use
 * is already a symref (is_sym) and makes no further change. */
UT_TEST(test_symrefconstprop_idempotent)
{
  TCCIRState *ir = utb_new();
  utb_pools_init(ir);
  static Sym s;
  s.v = 0;
  IROperand sref = utb_gsymref(ir, &s, 0, /*is_lval*/ 0, /*is_const*/ 1, I32);
  utb_emit(ir, TCCIR_OP_ASSIGN, utb_temp(0, I32), sref, UTB_NONE);
  utb_emit(ir, TCCIR_OP_ADD, utb_temp(1, I32), utb_temp(0, I32), utb_imm(4, I32));

  int first = tcc_ir_opt_symref_const_prop(ir);
  UT_ASSERT(first > 0);
  int second = tcc_ir_opt_symref_const_prop(ir);
  UT_ASSERT_EQ(second, 0);
  utb_free(ir);
  return 0;
}

/* ================================================================ helper_eval
 *
 * ir_opt_helper_op_eval: the value of a runtime helper call on constants, or
 * "the call stays". */

static int utb_helper(const char *name, int64_t a0, int64_t a1, int64_t *out)
{
  const struct HelperOp *op = ir_opt_helper_op(name);
  *out = -12345;
  return op ? ir_opt_helper_op_eval(op, a0, a1, out) : -1;
}

#define HELPER_EQ(name, a0, a1, exp)                                                                                   \
  do                                                                                                                   \
  {                                                                                                                    \
    int64_t v_;                                                                                                        \
    UT_ASSERT_EQ(utb_helper((name), (a0), (a1), &v_), 1);                                                              \
    UT_ASSERT_EQ(v_, (int64_t)(exp));                                                                                  \
  } while (0)
#define HELPER_STAYS(name, a0, a1)                                                                                     \
  do                                                                                                                   \
  {                                                                                                                    \
    int64_t v_;                                                                                                        \
    UT_ASSERT_EQ(utb_helper((name), (a0), (a1), &v_), 0);                                                              \
  } while (0)

UT_TEST(test_helpereval_unknown_name)
{
  UT_ASSERT(ir_opt_helper_op(NULL) == NULL);
  UT_ASSERT(ir_opt_helper_op("memcpy") == NULL);
  return 0;
}

UT_TEST(test_helpereval_long)
{
  HELPER_EQ("__aeabi_lcmp", -1, 1, -1);
  HELPER_EQ("__aeabi_ulcmp", -1, 1, 1);
  HELPER_EQ("__aeabi_ldivmod", -1000000000007LL, 13, -76923076923LL);
  HELPER_EQ("__aeabi_uldivmod", -1, 10, 1844674407370955161LL);
  HELPER_EQ("__aeabi_lmod", -1000000000007LL, 13, -1);
  HELPER_EQ("__aeabi_ulmod", -1, 10, 5);
  HELPER_EQ("__aeabi_lmul", 1LL << 40, 1LL << 30, 0);
  HELPER_STAYS("__aeabi_lmod", 5, 0);
  HELPER_STAYS("__aeabi_uldivmod", 5, 0);
  HELPER_STAYS("__aeabi_ldivmod", INT64_MIN, -1);
  HELPER_STAYS("__aeabi_lmod", INT64_MIN, -1);
  return 0;
}

UT_TEST(test_helpereval_shifts)
{
  HELPER_EQ("__aeabi_llsl", 1, 40, 1LL << 40);
  HELPER_EQ("__aeabi_llsr", -1, 60, 15);
  HELPER_EQ("__aeabi_lasr", -256, 4, -16);
  HELPER_STAYS("__aeabi_llsl", 1, 64);
  HELPER_EQ("__bswapsi2", 0x11223344, 0, 0x44332211);
  HELPER_EQ("__bswapdi3", 0x1122334455667788LL, 0, (int64_t)0x8877665544332211ULL);
  return 0;
}

UT_TEST(test_helpereval_float)
{
  const int64_t nan_d = 0x7ff8000000000000LL, minus_inf = (int64_t)0xfff0000000000000ULL;
  HELPER_EQ("__aeabi_dadd", ir_d_to_bits(1.5), ir_d_to_bits(2.25), ir_d_to_bits(3.75));
  HELPER_EQ("__aeabi_fsub", ir_f_to_bits(1.5f), ir_f_to_bits(2.0f), ir_f_to_bits(-0.5f));
  HELPER_EQ("__aeabi_ddiv", ir_d_to_bits(1.0), ir_d_to_bits(4.0), ir_d_to_bits(0.25));
  HELPER_STAYS("__aeabi_ddiv", ir_d_to_bits(1.0), 0);
  HELPER_EQ("__aeabi_cdcmple", ir_d_to_bits(1.0), ir_d_to_bits(2.0), -1);
  HELPER_STAYS("__aeabi_cdcmple", nan_d, ir_d_to_bits(2.0));
  HELPER_EQ("isnan", nan_d, 0, 1);
  HELPER_EQ("isinf", minus_inf, 0, 1);
  HELPER_EQ("finite", minus_inf, 0, 0);
  HELPER_EQ("copysign", ir_d_to_bits(2.0), ir_d_to_bits(-0.0), ir_d_to_bits(-2.0));
  return 0;
}

UT_TEST(test_helpereval_conversions)
{
  HELPER_EQ("__aeabi_d2iz", ir_d_to_bits(-7.9), 0, -7);
  HELPER_EQ("__aeabi_d2iz", ir_d_to_bits(-2147483648.0), 0, INT32_MIN);
  HELPER_STAYS("__aeabi_d2iz", ir_d_to_bits(2147483648.0), 0);
  HELPER_STAYS("__aeabi_f2iz", 0x7fc00000, 0);
  HELPER_EQ("__aeabi_d2uiz", ir_d_to_bits(4294967295.0), 0, 4294967295LL);
  HELPER_STAYS("__aeabi_d2uiz", ir_d_to_bits(-1.0), 0);
  HELPER_EQ("__aeabi_ui2d", -1, 0, ir_d_to_bits(4294967295.0));
  HELPER_EQ("__aeabi_i2f", -3, 0, ir_f_to_bits(-3.0f));
  return 0;
}

/* ========================================================== self_arith_fold
 *
 * tcc_ir_opt_self_arith_fold rewrites x/x -> 1 and x%x -> 0 when both operands
 * provably read the same non-volatile, non-FP global value (`is_sym && is_lval`
 * symref, same sym + addend).  Safe because x/x is UB when x==0, so the compiler
 * may assume x!=0.  These drive the fold and each safety gate directly. */

/* Build the `Vdest <- Sref OP Sref` triple and return the instruction index. */
static int utb_self_arith(TCCIRState *ir, TccIrOp op, Sym *sym, int32_t addend, int is_lval, int btype)
{
  IROperand a = utb_gsymref(ir, sym, addend, is_lval, /*is_const*/ 1, btype);
  IROperand b = utb_gsymref(ir, sym, addend, is_lval, /*is_const*/ 1, btype);
  return utb_emit(ir, op, utb_temp(0, I32), a, b);
}

/* PATH: signed x/x on a plain int global folds to ASSIGN #1, src2 cleared. */
UT_TEST(test_selfarith_div_same_global_folds_to_one)
{
  TCCIRState *ir = utb_new();
  utb_pools_init(ir);
  static Sym gsym;
  gsym.a = (struct SymAttr){0};
  gsym.type.t = VT_INT;
  gsym.type.ref = NULL;
  int idiv = utb_self_arith(ir, TCCIR_OP_DIV, &gsym, 0, /*is_lval*/ 1, I32);
  int changes = tcc_ir_opt_self_arith_fold(ir);
  UT_ASSERT(changes > 0);
  UT_ASSERT_EQ(utb_op(ir, idiv), TCCIR_OP_ASSIGN);
  UT_ASSERT_EQ((int)irop_get_imm64_ex(ir, utb_src1(ir, idiv)), 1);
  UT_ASSERT_EQ(irop_get_tag(utb_src2(ir, idiv)), IROP_TAG_NONE);
  utb_free(ir);
  return 0;
}

/* PATH: unsigned x/x also folds to 1. */
UT_TEST(test_selfarith_udiv_same_global_folds_to_one)
{
  TCCIRState *ir = utb_new();
  utb_pools_init(ir);
  static Sym gsym;
  gsym.a = (struct SymAttr){0};
  gsym.type.t = VT_INT;
  gsym.type.ref = NULL;
  int idiv = utb_self_arith(ir, TCCIR_OP_UDIV, &gsym, 0, /*is_lval*/ 1, I32);
  UT_ASSERT(tcc_ir_opt_self_arith_fold(ir) > 0);
  UT_ASSERT_EQ(utb_op(ir, idiv), TCCIR_OP_ASSIGN);
  UT_ASSERT_EQ((int)irop_get_imm64_ex(ir, utb_src1(ir, idiv)), 1);
  utb_free(ir);
  return 0;
}

/* PATH: signed x%x folds to ASSIGN #0. */
UT_TEST(test_selfarith_imod_same_global_folds_to_zero)
{
  TCCIRState *ir = utb_new();
  utb_pools_init(ir);
  static Sym gsym;
  gsym.a = (struct SymAttr){0};
  gsym.type.t = VT_INT;
  gsym.type.ref = NULL;
  int imod = utb_self_arith(ir, TCCIR_OP_IMOD, &gsym, 0, /*is_lval*/ 1, I32);
  UT_ASSERT(tcc_ir_opt_self_arith_fold(ir) > 0);
  UT_ASSERT_EQ(utb_op(ir, imod), TCCIR_OP_ASSIGN);
  UT_ASSERT_EQ((int)irop_get_imm64_ex(ir, utb_src1(ir, imod)), 0);
  utb_free(ir);
  return 0;
}

/* PATH: unsigned x%x folds to 0. */
UT_TEST(test_selfarith_umod_same_global_folds_to_zero)
{
  TCCIRState *ir = utb_new();
  utb_pools_init(ir);
  static Sym gsym;
  gsym.a = (struct SymAttr){0};
  gsym.type.t = VT_INT;
  gsym.type.ref = NULL;
  int imod = utb_self_arith(ir, TCCIR_OP_UMOD, &gsym, 0, /*is_lval*/ 1, I32);
  UT_ASSERT(tcc_ir_opt_self_arith_fold(ir) > 0);
  UT_ASSERT_EQ(utb_op(ir, imod), TCCIR_OP_ASSIGN);
  UT_ASSERT_EQ((int)irop_get_imm64_ex(ir, utb_src1(ir, imod)), 0);
  utb_free(ir);
  return 0;
}

/* GUARD (volatile): a volatile global must re-read memory each access, so x/x is
 * not foldable. */
UT_TEST(test_selfarith_volatile_no_fold)
{
  TCCIRState *ir = utb_new();
  utb_pools_init(ir);
  static Sym gsym;
  gsym.a = (struct SymAttr){0};
  gsym.type.t = VT_INT | VT_VOLATILE;
  gsym.type.ref = NULL;
  int idiv = utb_self_arith(ir, TCCIR_OP_DIV, &gsym, 0, /*is_lval*/ 1, I32);
  UT_ASSERT_EQ(tcc_ir_opt_self_arith_fold(ir), 0);
  UT_ASSERT_EQ(utb_op(ir, idiv), TCCIR_OP_DIV);
  utb_free(ir);
  return 0;
}

/* GUARD (FP): a float global is excluded (x/x==1.0 is exact, but NaN/inf make the
 * integer identity unsound and the fold emits an integer immediate). */
UT_TEST(test_selfarith_float_no_fold)
{
  TCCIRState *ir = utb_new();
  utb_pools_init(ir);
  static Sym gsym;
  gsym.a = (struct SymAttr){0};
  gsym.type.t = VT_FLOAT;
  gsym.type.ref = NULL;
  int idiv = utb_self_arith(ir, TCCIR_OP_DIV, &gsym, 0, /*is_lval*/ 1, I32);
  UT_ASSERT_EQ(tcc_ir_opt_self_arith_fold(ir), 0);
  UT_ASSERT_EQ(utb_op(ir, idiv), TCCIR_OP_DIV);
  utb_free(ir);
  return 0;
}

/* GUARD (distinct symbols): x/y with two different globals is not a self-divide. */
UT_TEST(test_selfarith_distinct_syms_no_fold)
{
  TCCIRState *ir = utb_new();
  utb_pools_init(ir);
  static Sym gsym_a, gsym_b;
  gsym_a.a = (struct SymAttr){0};
  gsym_a.type.t = VT_INT;
  gsym_a.type.ref = NULL;
  gsym_b.a = (struct SymAttr){0};
  gsym_b.type.t = VT_INT;
  gsym_b.type.ref = NULL;
  IROperand a = utb_gsymref(ir, &gsym_a, 0, /*is_lval*/ 1, /*is_const*/ 1, I32);
  IROperand b = utb_gsymref(ir, &gsym_b, 0, /*is_lval*/ 1, /*is_const*/ 1, I32);
  int idiv = utb_emit(ir, TCCIR_OP_DIV, utb_temp(0, I32), a, b);
  UT_ASSERT_EQ(tcc_ir_opt_self_arith_fold(ir), 0);
  UT_ASSERT_EQ(utb_op(ir, idiv), TCCIR_OP_DIV);
  utb_free(ir);
  return 0;
}

/* GUARD (addend): same symbol at different addends reads different bytes. */
UT_TEST(test_selfarith_distinct_addend_no_fold)
{
  TCCIRState *ir = utb_new();
  utb_pools_init(ir);
  static Sym gsym;
  gsym.a = (struct SymAttr){0};
  gsym.type.t = VT_INT;
  gsym.type.ref = NULL;
  IROperand a = utb_gsymref(ir, &gsym, 0, /*is_lval*/ 1, /*is_const*/ 1, I32);
  IROperand b = utb_gsymref(ir, &gsym, 4, /*is_lval*/ 1, /*is_const*/ 1, I32);
  int idiv = utb_emit(ir, TCCIR_OP_DIV, utb_temp(0, I32), a, b);
  UT_ASSERT_EQ(tcc_ir_opt_self_arith_fold(ir), 0);
  UT_ASSERT_EQ(utb_op(ir, idiv), TCCIR_OP_DIV);
  utb_free(ir);
  return 0;
}

/* PATH (same register): `t / t` on the same vreg folds to 1 — both operands are
 * read at the one quad, so they are the identical value. */
UT_TEST(test_selfarith_same_vreg_div_folds_to_one)
{
  TCCIRState *ir = utb_new();
  utb_pools_init(ir);
  int idiv = utb_emit(ir, TCCIR_OP_DIV, utb_temp(0, I32), utb_temp(1, I32), utb_temp(1, I32));
  UT_ASSERT(tcc_ir_opt_self_arith_fold(ir) > 0);
  UT_ASSERT_EQ(utb_op(ir, idiv), TCCIR_OP_ASSIGN);
  UT_ASSERT_EQ((int)irop_get_imm64_ex(ir, utb_src1(ir, idiv)), 1);
  UT_ASSERT_EQ(irop_get_tag(utb_src2(ir, idiv)), IROP_TAG_NONE);
  utb_free(ir);
  return 0;
}

/* PATH (same register): `t % t` folds to 0. */
UT_TEST(test_selfarith_same_vreg_mod_folds_to_zero)
{
  TCCIRState *ir = utb_new();
  utb_pools_init(ir);
  int imod = utb_emit(ir, TCCIR_OP_UMOD, utb_temp(0, I32), utb_var(2, I32), utb_var(2, I32));
  UT_ASSERT(tcc_ir_opt_self_arith_fold(ir) > 0);
  UT_ASSERT_EQ(utb_op(ir, imod), TCCIR_OP_ASSIGN);
  UT_ASSERT_EQ((int)irop_get_imm64_ex(ir, utb_src1(ir, imod)), 0);
  utb_free(ir);
  return 0;
}

/* GUARD (distinct registers): `a / b` on different vregs is not a self-divide. */
UT_TEST(test_selfarith_distinct_vreg_no_fold)
{
  TCCIRState *ir = utb_new();
  utb_pools_init(ir);
  int idiv = utb_emit(ir, TCCIR_OP_DIV, utb_temp(0, I32), utb_temp(1, I32), utb_temp(2, I32));
  UT_ASSERT_EQ(tcc_ir_opt_self_arith_fold(ir), 0);
  UT_ASSERT_EQ(utb_op(ir, idiv), TCCIR_OP_DIV);
  utb_free(ir);
  return 0;
}

/* GUARD (non-lval): an address-by-value symref (not a deref) is not the value x;
 * `&g / &g` is a constant-address divide, not a self-value divide. */
UT_TEST(test_selfarith_non_lval_no_fold)
{
  TCCIRState *ir = utb_new();
  utb_pools_init(ir);
  static Sym gsym;
  gsym.a = (struct SymAttr){0};
  gsym.type.t = VT_INT;
  gsym.type.ref = NULL;
  int idiv = utb_self_arith(ir, TCCIR_OP_DIV, &gsym, 0, /*is_lval*/ 0, I32);
  UT_ASSERT_EQ(tcc_ir_opt_self_arith_fold(ir), 0);
  UT_ASSERT_EQ(utb_op(ir, idiv), TCCIR_OP_DIV);
  utb_free(ir);
  return 0;
}

UT_COVERS("const_var_prop");
UT_COVERS("const_prop_tmp");
UT_COVERS("global_init_prop");
UT_COVERS("symref_const_prop");
