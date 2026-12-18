/*
 *  test_ssa_opt_deref_indexed.c - SSA deref-to-indexed folding pass
 *
 *  Covers:
 *    - ssa_opt_deref_indexed(): multi-use `T = base + #k` across LOAD,
 *      INT8 STORE, and arithmetic consumers folds into LOAD_INDEXED /
 *      STORE_INDEXED while preserving source evaluation order and store width.
 */

#include "ssa_build.h"
#include "source/opt/ssa/include/ssa_opt.h"

#include "ut.h"

#define USING_GLOBALS
#include "tcc.h"
#include "source/opt/ssa/include/ssa_opt.h"

#define I32 IROP_BTYPE_INT32
#define I8  IROP_BTYPE_INT8

static void di_setup_state(void)
{
  static TCCState tcc_state_storage;
  memset(&tcc_state_storage, 0, sizeof(tcc_state_storage));
  tcc_state_storage.optimize = 1;
  tcc_state_storage.opt_indexed_memory = 1;
  tcc_enter_state(&tcc_state_storage);
}

static void di_teardown_state(void)
{
  static TCCState tcc_state_storage;
  memset(&tcc_state_storage, 0, sizeof(tcc_state_storage));
  tcc_exit_state(&tcc_state_storage);
}

/* Multi-use `T1 = T0 + #4` feeds an arithmetic consumer deref, a LOAD, and a
 * byte STORE.  The pass must eliminate T1's ADD, insert LOAD_INDEXED before
 * the arithmetic consumer, rewrite LOAD -> LOAD_INDEXED and STORE ->
 * STORE_INDEXED, and preserve INT8 store width on STORE_INDEXED's src1. */
UT_TEST(test_ssa_deref_indexed_multi_imm_load_store_consumer)
{
  di_setup_state();
  ssa_ctx c = ssa_ctx_new(/*blocks=*/1, /*temps=*/8);
  utb_pools_init(c.ir);
  c.ir->compact_instructions_size = UTB_MAX_INSTR;
  c.ir->temporary_variables_live_intervals_size = 64;
  c.ir->temporary_variables_live_intervals =
      (IRLiveInterval *)tcc_mallocz(sizeof(IRLiveInterval) * 64);

  ssa_add_instr(&c, TCCIR_OP_ASSIGN, utb_temp(0, I32), utb_imm(1000, I32));
  ssa_add_instr3(&c, TCCIR_OP_ADD, utb_temp(1, I32), utb_temp(0, I32), utb_imm(4, I32));
  ssa_add_instr3(&c, TCCIR_OP_ADD, utb_temp(2, I32), utb_lval(utb_temp(1, I32)), utb_imm(5, I32));
  ssa_add_instr(&c, TCCIR_OP_LOAD, utb_temp(3, I32), utb_lval(utb_temp(1, I32)));
  ssa_add_instr(&c, TCCIR_OP_STORE, utb_lval(utb_temp(1, I8)), utb_temp(3, I32));
  ssa_add_instr(&c, TCCIR_OP_RETURNVALUE, UTB_NONE, utb_temp(2, I32));

  ssa_ctx_build_cfg(&c);
  ssa_ctx_build_ssa_plain(&c);
  ssa_ctx_rebuild(&c);

  int changes = ssa_opt_deref_indexed(c.ctx);
  UT_ASSERT(changes > 0);

  int load_idx_count = 0;
  int store_idx_count = 0;
  int remaining_addr_add = 0;
  for (int i = 0; i < c.ir->next_instruction_index; i++) {
    TccIrOp op = utb_op(c.ir, i);
    if (op == TCCIR_OP_LOAD_INDEXED) {
      load_idx_count++;
      UT_ASSERT_EQ((int)irop_get_imm64_ex(c.ir, utb_src2(c.ir, i)), 4);
    } else if (op == TCCIR_OP_STORE_INDEXED) {
      store_idx_count++;
      UT_ASSERT_EQ(irop_get_btype(utb_src1(c.ir, i)), I8);
      UT_ASSERT_EQ((int)irop_get_imm64_ex(c.ir, utb_src2(c.ir, i)), 4);
    } else if (op == TCCIR_OP_ADD && irop_is_immediate(utb_src2(c.ir, i)) &&
               (int)irop_get_imm64_ex(c.ir, utb_src2(c.ir, i)) == 4) {
      remaining_addr_add++;
    }
  }
  UT_ASSERT_EQ(load_idx_count, 2);
  UT_ASSERT_EQ(store_idx_count, 1);
  UT_ASSERT_EQ(remaining_addr_add, 0);

  ssa_ctx_free(&c);
  di_teardown_state();
  return 0;
}

UT_COVERS("ssa:deref_indexed");
