/*
 *  test_opt_memory.c - suite for ir/opt_memory.c
 */

#include "ir_build.h"

#include "ut.h"

int tcc_ir_opt_memmove_global_load_fwd(TCCIRState *ir);
int ssa_opt_diamond_store_fwd_core(TCCIRState *ir);

#define I32 IROP_BTYPE_INT32
#define VR_VAR(p) TCCIR_ENCODE_VREG(TCCIR_VREG_TYPE_VAR, (p))

static IROperand slot_lval(int32_t off)
{
  return irop_make_stackoff(0, off, 1, 0, I32);
}

static IROperand slot_addr(int32_t off)
{
  return irop_make_stackoff(0, off, 0, 0, I32);
}

static IROperand var_slot_lval(int pos, int32_t off)
{
  return irop_make_stackoff(VR_VAR(pos), off, 1, 0, I32);
}

static void utb_alloc_var_intervals(TCCIRState *ir, int count)
{
  ir->variables_live_intervals = (IRLiveInterval *)tcc_mallocz(sizeof(IRLiveInterval) * count);
  ir->variables_live_intervals_size = count;
}

static void utb_alloc_tmp_intervals(TCCIRState *ir, int count)
{
  ir->temporary_variables_live_intervals = (IRLiveInterval *)tcc_mallocz(sizeof(IRLiveInterval) * count);
  ir->temporary_variables_live_intervals_size = count;
  ir->next_temporary_variable = count - 1;
}

/* Emit a 3-arg FUNCPARAMVAL x3 + FUNCCALLVOID call; returns the call index. */
static int emit_call3(TCCIRState *ir, IROperand callee, int call_id,
                      IROperand p0, IROperand p1, IROperand p2)
{
  utb_emit(ir, TCCIR_OP_FUNCPARAMVAL, UTB_NONE, p0,
           utb_imm((int32_t)TCCIR_ENCODE_PARAM(call_id, 0), I32));
  utb_emit(ir, TCCIR_OP_FUNCPARAMVAL, UTB_NONE, p1,
           utb_imm((int32_t)TCCIR_ENCODE_PARAM(call_id, 1), I32));
  utb_emit(ir, TCCIR_OP_FUNCPARAMVAL, UTB_NONE, p2,
           utb_imm((int32_t)TCCIR_ENCODE_PARAM(call_id, 2), I32));
  return utb_emit(ir, TCCIR_OP_FUNCCALLVOID, UTB_NONE, callee,
                  utb_imm((int32_t)TCCIR_ENCODE_CALL(call_id, 3), I32));
}

#define TOK_MEMCPY4 70

/* ========================================================= memmove_global_load_fwd */

/* POSITIVE: __aeabi_memcpy4 from a global into a local stack slot, followed by a
 * direct LOAD from that slot, is forwarded so the load reads the global directly
 * and the memcpy call is removed. */
UT_TEST(test_memmove_global_load_fwd_direct_local_load)
{
  TCCIRState *ir = utb_new();
  utb_pools_init(ir);

  static Sym g;
  memset(&g, 0, sizeof(g));
  utb_set_tok_str(TOK_MEMCPY4, "__aeabi_memcpy4");
  g.v = TOK_MEMCPY4;
  IROperand callee = utb_symref(ir, &g, 0, 0, 0, I32);
  IROperand g_src = utb_symref(ir, &g, 0, 0, 0, I32);

  /* Real codegen materializes the copy destination &y as an LEA temp before
   * passing it to the memcpy; that LEA is what seeds the pass's dest-slot
   * worklist.  The field read stays a direct StackLoc load (the case this
   * test targets). */
  utb_emit(ir, TCCIR_OP_LEA, utb_temp(1, I32), slot_addr(100), UTB_NONE);
  int call = emit_call3(ir, callee, 1,
                        utb_temp(1, I32), g_src, utb_imm(4, I32));
  int load = utb_emit(ir, TCCIR_OP_LOAD, utb_temp(0, I32), slot_lval(100), UTB_NONE);
  utb_emit(ir, TCCIR_OP_RETURNVALUE, UTB_NONE, utb_temp(0, I32), UTB_NONE);

  int changes = tcc_ir_opt_memmove_global_load_fwd(ir);

  UT_ASSERT(changes > 0);
  UT_ASSERT_EQ(utb_op(ir, call), TCCIR_OP_NOP);
  UT_ASSERT_EQ(utb_op(ir, load), TCCIR_OP_LOAD);
  UT_ASSERT_EQ(irop_get_tag(utb_src1(ir, load)), IROP_TAG_SYMREF);

  utb_free(ir);
  return 0;
}

/* NEGATIVE (guard): a STORE into the destination slot between the memcpy and the
 * load means the slot's value is no longer the global copy, so forwarding must not
 * happen. */
UT_TEST(test_memmove_global_load_fwd_intervening_store_blocks)
{
  TCCIRState *ir = utb_new();
  utb_pools_init(ir);

  static Sym g;
  memset(&g, 0, sizeof(g));
  utb_set_tok_str(TOK_MEMCPY4, "__aeabi_memcpy4");
  g.v = TOK_MEMCPY4;
  IROperand callee = utb_symref(ir, &g, 0, 0, 0, I32);
  IROperand g_src = utb_symref(ir, &g, 0, 0, 0, I32);

  int call = emit_call3(ir, callee, 1,
                        slot_addr(100), g_src, utb_imm(4, I32));
  utb_emit(ir, TCCIR_OP_STORE, slot_lval(100), utb_imm(0xAA, I32), UTB_NONE);
  int load = utb_emit(ir, TCCIR_OP_LOAD, utb_temp(0, I32), slot_lval(100), UTB_NONE);
  utb_emit(ir, TCCIR_OP_RETURNVALUE, UTB_NONE, utb_temp(0, I32), UTB_NONE);

  int changes = tcc_ir_opt_memmove_global_load_fwd(ir);

  UT_ASSERT_EQ(changes, 0);
  UT_ASSERT_EQ(utb_op(ir, call), TCCIR_OP_FUNCCALLVOID);
  UT_ASSERT_EQ(irop_get_tag(utb_src1(ir, load)), IROP_TAG_STACKOFF);

  utb_free(ir);
  return 0;
}

/* NEGATIVE (guard): a non-global source operand means the copy cannot be folded
 * into a direct global reference, so the call and load survive. */
UT_TEST(test_memmove_global_load_fwd_non_global_src_kept)
{
  TCCIRState *ir = utb_new();
  utb_pools_init(ir);

  static Sym g;
  memset(&g, 0, sizeof(g));
  utb_set_tok_str(TOK_MEMCPY4, "__aeabi_memcpy4");
  g.v = TOK_MEMCPY4;
  IROperand callee = utb_symref(ir, &g, 0, 0, 0, I32);

  int call = emit_call3(ir, callee, 1,
                        slot_addr(100), slot_addr(200), utb_imm(4, I32));
  utb_emit(ir, TCCIR_OP_LOAD, utb_temp(0, I32), slot_lval(100), UTB_NONE);
  utb_emit(ir, TCCIR_OP_RETURNVALUE, UTB_NONE, utb_temp(0, I32), UTB_NONE);

  int changes = tcc_ir_opt_memmove_global_load_fwd(ir);

  UT_ASSERT_EQ(changes, 0);
  UT_ASSERT_EQ(utb_op(ir, call), TCCIR_OP_FUNCCALLVOID);

  utb_free(ir);
  return 0;
}

/* ========================================================= diamond_store_fwd */

/* POSITIVE: both arms of an if/else diamond store the same constant to the same
 * array element (base + (idx << 2)); the post-merge LOAD_INDEXED of that element
 * is folded into an ASSIGN of the constant. */
UT_TEST(test_diamond_store_fwd_both_arms_same_const)
{
  TCCIRState *ir = utb_new();
  utb_pools_init(ir);
  utb_alloc_tmp_intervals(ir, 8);

  int Lelse = 9;
  int Lmerge = 14;

  /* 0: cond = #1 */
  utb_emit(ir, TCCIR_OP_ASSIGN, utb_temp(0, I32), utb_imm(1, I32), UTB_NONE);
  /* 1: base = LEA &StackLoc[200] */
  utb_emit(ir, TCCIR_OP_LEA, utb_temp(1, I32), slot_addr(200), UTB_NONE);
  /* 2: idx = #0 */
  utb_emit(ir, TCCIR_OP_ASSIGN, utb_temp(2, I32), utb_imm(0, I32), UTB_NONE);
  /* 3: shifted = idx << 2 */
  utb_emit(ir, TCCIR_OP_SHL, utb_temp(3, I32), utb_temp(2, I32), utb_imm(2, I32));
  /* 4: JUMPIF Lelse */
  utb_emit(ir, TCCIR_OP_JUMPIF, utb_imm(Lelse, I32), utb_temp(0, I32), UTB_NONE);
  /* 5: addr_then = base + shifted */
  utb_emit(ir, TCCIR_OP_ADD, utb_temp(4, I32), utb_temp(1, I32), utb_temp(3, I32));
  /* 6: STORE addr_then***DEREF*** <- #42 */
  utb_emit(ir, TCCIR_OP_STORE, utb_lval(utb_temp(4, I32)), utb_imm(42, I32), UTB_NONE);
  /* 7: JUMP Lmerge */
  utb_emit(ir, TCCIR_OP_JUMP, utb_imm(Lmerge, I32), UTB_NONE, UTB_NONE);
  /* 8: padding NOP */
  utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  /* 9: Lelse */
  int else_label = utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  ir->compact_instructions[else_label].is_jump_target = 1;
  /* 10: addr_else = base + shifted */
  utb_emit(ir, TCCIR_OP_ADD, utb_temp(5, I32), utb_temp(1, I32), utb_temp(3, I32));
  /* 11: STORE addr_else***DEREF*** <- #42 */
  utb_emit(ir, TCCIR_OP_STORE, utb_lval(utb_temp(5, I32)), utb_imm(42, I32), UTB_NONE);
  /* 12: JUMP Lmerge */
  utb_emit(ir, TCCIR_OP_JUMP, utb_imm(Lmerge, I32), UTB_NONE, UTB_NONE);
  /* 13: padding NOP */
  utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  /* 14: Lmerge */
  int merge_label = utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  ir->compact_instructions[merge_label].is_jump_target = 1;
  /* 15: load = LOAD_INDEXED(base, idx, #2) */
  int load = utb_emit4(ir, TCCIR_OP_LOAD_INDEXED, utb_temp(6, I32), utb_temp(1, I32), utb_temp(2, I32), utb_imm(2, I32));
  utb_emit(ir, TCCIR_OP_RETURNVALUE, UTB_NONE, utb_temp(6, I32), UTB_NONE);

  int changes = ssa_opt_diamond_store_fwd_core(ir);

  UT_ASSERT(changes > 0);
  UT_ASSERT_EQ(utb_op(ir, load), TCCIR_OP_ASSIGN);
  IROperand s1 = utb_src1(ir, load);
  UT_ASSERT(irop_is_immediate(s1));
  UT_ASSERT_EQ((int)irop_get_imm64_ex(ir, s1), 42);

  utb_free(ir);
  return 0;
}

/* NEGATIVE (guard): different constants per arm would need a TEMP with two
 * defs and no phi, which SSA consumers fold to one arm's value (docs/bugs
 * ssa-diamond-store-fwd-two-def-temp-and-volatile): nothing is inserted and
 * the merge load stays. */
UT_TEST(test_diamond_store_fwd_different_const_keeps_load)
{
  TCCIRState *ir = utb_new();
  utb_pools_init(ir);
  utb_alloc_tmp_intervals(ir, 8);

  int Lelse = 9;
  int Lmerge = 14;

  utb_emit(ir, TCCIR_OP_ASSIGN, utb_temp(0, I32), utb_imm(1, I32), UTB_NONE);
  utb_emit(ir, TCCIR_OP_LEA, utb_temp(1, I32), slot_addr(200), UTB_NONE);
  utb_emit(ir, TCCIR_OP_ASSIGN, utb_temp(2, I32), utb_imm(0, I32), UTB_NONE);
  utb_emit(ir, TCCIR_OP_SHL, utb_temp(3, I32), utb_temp(2, I32), utb_imm(2, I32));
  utb_emit(ir, TCCIR_OP_JUMPIF, utb_imm(Lelse, I32), utb_temp(0, I32), UTB_NONE);
  utb_emit(ir, TCCIR_OP_ADD, utb_temp(4, I32), utb_temp(1, I32), utb_temp(3, I32));
  utb_emit(ir, TCCIR_OP_STORE, utb_lval(utb_temp(4, I32)), utb_imm(42, I32), UTB_NONE);
  utb_emit(ir, TCCIR_OP_JUMP, utb_imm(Lmerge, I32), UTB_NONE, UTB_NONE);
  utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  int else_label = utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  ir->compact_instructions[else_label].is_jump_target = 1;
  utb_emit(ir, TCCIR_OP_ADD, utb_temp(5, I32), utb_temp(1, I32), utb_temp(3, I32));
  utb_emit(ir, TCCIR_OP_STORE, utb_lval(utb_temp(5, I32)), utb_imm(43, I32), UTB_NONE);
  utb_emit(ir, TCCIR_OP_JUMP, utb_imm(Lmerge, I32), UTB_NONE, UTB_NONE);
  utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  int merge_label = utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  ir->compact_instructions[merge_label].is_jump_target = 1;
  utb_emit4(ir, TCCIR_OP_LOAD_INDEXED, utb_temp(6, I32), utb_temp(1, I32), utb_temp(2, I32), utb_imm(2, I32));
  utb_emit(ir, TCCIR_OP_RETURNVALUE, UTB_NONE, utb_temp(6, I32), UTB_NONE);
  ir->next_temporary_variable = 8;

  int changes = ssa_opt_diamond_store_fwd_core(ir);

  UT_ASSERT_EQ(changes, 0);
  UT_ASSERT_EQ(ir->next_instruction_index, 17);
  UT_ASSERT_EQ(utb_op(ir, 15), TCCIR_OP_LOAD_INDEXED);

  utb_free(ir);
  return 0;
}

/* NEGATIVE (guard): no post-merge LOAD_INDEXED reads the stored slot, so the
 * pass has no use to forward to and makes no change. */
UT_TEST(test_diamond_store_fwd_no_load_kept)
{
  TCCIRState *ir = utb_new();
  utb_pools_init(ir);
  utb_alloc_tmp_intervals(ir, 8);

  int Lelse = 9;
  int Lmerge = 14;

  utb_emit(ir, TCCIR_OP_ASSIGN, utb_temp(0, I32), utb_imm(1, I32), UTB_NONE);
  utb_emit(ir, TCCIR_OP_LEA, utb_temp(1, I32), slot_addr(200), UTB_NONE);
  utb_emit(ir, TCCIR_OP_ASSIGN, utb_temp(2, I32), utb_imm(0, I32), UTB_NONE);
  utb_emit(ir, TCCIR_OP_SHL, utb_temp(3, I32), utb_temp(2, I32), utb_imm(2, I32));
  utb_emit(ir, TCCIR_OP_JUMPIF, utb_imm(Lelse, I32), utb_temp(0, I32), UTB_NONE);
  utb_emit(ir, TCCIR_OP_ADD, utb_temp(4, I32), utb_temp(1, I32), utb_temp(3, I32));
  utb_emit(ir, TCCIR_OP_STORE, utb_lval(utb_temp(4, I32)), utb_imm(42, I32), UTB_NONE);
  utb_emit(ir, TCCIR_OP_JUMP, utb_imm(Lmerge, I32), UTB_NONE, UTB_NONE);
  utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  int else_label = utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  ir->compact_instructions[else_label].is_jump_target = 1;
  utb_emit(ir, TCCIR_OP_ADD, utb_temp(5, I32), utb_temp(1, I32), utb_temp(3, I32));
  utb_emit(ir, TCCIR_OP_STORE, utb_lval(utb_temp(5, I32)), utb_imm(42, I32), UTB_NONE);
  utb_emit(ir, TCCIR_OP_JUMP, utb_imm(Lmerge, I32), UTB_NONE, UTB_NONE);
  utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  int merge_label = utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  ir->compact_instructions[merge_label].is_jump_target = 1;
  /* No LOAD_INDEXED after the merge. */
  utb_emit(ir, TCCIR_OP_RETURNVALUE, UTB_NONE, utb_imm(0, I32), UTB_NONE);

  int changes = ssa_opt_diamond_store_fwd_core(ir);

  UT_ASSERT_EQ(changes, 0);

  utb_free(ir);
  return 0;
}

/* POSITIVE: fused STORE_INDEXED arms (the canonical -O2 shape after indexed
 * fusion) with a shared vreg index fold the post-merge LOAD_INDEXED. */
UT_TEST(test_diamond_store_fwd_store_indexed_arms)
{
  TCCIRState *ir = utb_new();
  utb_pools_init(ir);
  utb_alloc_tmp_intervals(ir, 8);

  int Lelse = 7;
  int Lmerge = 10;

  utb_emit(ir, TCCIR_OP_ASSIGN, utb_temp(0, I32), utb_imm(1, I32), UTB_NONE);
  utb_emit(ir, TCCIR_OP_LEA, utb_temp(1, I32), slot_addr(200), UTB_NONE);
  utb_emit(ir, TCCIR_OP_ASSIGN, utb_temp(2, I32), utb_imm(0, I32), UTB_NONE);
  utb_emit(ir, TCCIR_OP_JUMPIF, utb_imm(Lelse, I32), utb_temp(0, I32), UTB_NONE);
  utb_emit4(ir, TCCIR_OP_STORE_INDEXED, utb_temp(1, I32), utb_imm(42, I32), utb_temp(2, I32), utb_imm(2, I32));
  utb_emit(ir, TCCIR_OP_JUMP, utb_imm(Lmerge, I32), UTB_NONE, UTB_NONE);
  utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  int else_label = utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  ir->compact_instructions[else_label].is_jump_target = 1;
  utb_emit4(ir, TCCIR_OP_STORE_INDEXED, utb_temp(1, I32), utb_imm(42, I32), utb_temp(2, I32), utb_imm(2, I32));
  utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  int merge_label = utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  ir->compact_instructions[merge_label].is_jump_target = 1;
  int load = utb_emit4(ir, TCCIR_OP_LOAD_INDEXED, utb_temp(3, I32), utb_temp(1, I32), utb_temp(2, I32), utb_imm(2, I32));
  utb_emit(ir, TCCIR_OP_RETURNVALUE, UTB_NONE, utb_temp(3, I32), UTB_NONE);

  int changes = ssa_opt_diamond_store_fwd_core(ir);

  UT_ASSERT(changes > 0);
  UT_ASSERT_EQ(utb_op(ir, load), TCCIR_OP_ASSIGN);
  IROperand s1 = utb_src1(ir, load);
  UT_ASSERT(irop_is_immediate(s1));
  UT_ASSERT_EQ((int)irop_get_imm64_ex(ir, s1), 42);

  utb_free(ir);
  return 0;
}

/* POSITIVE: STORE_INDEXED arms with a matching immediate index also fold. */
UT_TEST(test_diamond_store_fwd_imm_index)
{
  TCCIRState *ir = utb_new();
  utb_pools_init(ir);
  utb_alloc_tmp_intervals(ir, 8);

  int Lelse = 7;
  int Lmerge = 10;

  utb_emit(ir, TCCIR_OP_ASSIGN, utb_temp(0, I32), utb_imm(1, I32), UTB_NONE);
  utb_emit(ir, TCCIR_OP_LEA, utb_temp(1, I32), slot_addr(200), UTB_NONE);
  utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  utb_emit(ir, TCCIR_OP_JUMPIF, utb_imm(Lelse, I32), utb_temp(0, I32), UTB_NONE);
  utb_emit4(ir, TCCIR_OP_STORE_INDEXED, utb_temp(1, I32), utb_imm(42, I32), utb_imm(3, I32), utb_imm(2, I32));
  utb_emit(ir, TCCIR_OP_JUMP, utb_imm(Lmerge, I32), UTB_NONE, UTB_NONE);
  utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  int else_label = utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  ir->compact_instructions[else_label].is_jump_target = 1;
  utb_emit4(ir, TCCIR_OP_STORE_INDEXED, utb_temp(1, I32), utb_imm(42, I32), utb_imm(3, I32), utb_imm(2, I32));
  utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  int merge_label = utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  ir->compact_instructions[merge_label].is_jump_target = 1;
  int load = utb_emit4(ir, TCCIR_OP_LOAD_INDEXED, utb_temp(3, I32), utb_temp(1, I32), utb_imm(3, I32), utb_imm(2, I32));
  utb_emit(ir, TCCIR_OP_RETURNVALUE, UTB_NONE, utb_temp(3, I32), UTB_NONE);

  int changes = ssa_opt_diamond_store_fwd_core(ir);

  UT_ASSERT(changes > 0);
  UT_ASSERT_EQ(utb_op(ir, load), TCCIR_OP_ASSIGN);

  utb_free(ir);
  return 0;
}

/* NEGATIVE (guard): a jump from outside the diamond into the merge point can
 * reach the load without executing either store, so the fold is unsafe. */
UT_TEST(test_diamond_store_fwd_foreign_edge_kept)
{
  TCCIRState *ir = utb_new();
  utb_pools_init(ir);
  utb_alloc_tmp_intervals(ir, 8);

  int Lelse = 8;
  int Lmerge = 11;

  utb_emit(ir, TCCIR_OP_JUMP, utb_imm(Lmerge, I32), UTB_NONE, UTB_NONE);
  utb_emit(ir, TCCIR_OP_ASSIGN, utb_temp(0, I32), utb_imm(1, I32), UTB_NONE);
  utb_emit(ir, TCCIR_OP_LEA, utb_temp(1, I32), slot_addr(200), UTB_NONE);
  utb_emit(ir, TCCIR_OP_ASSIGN, utb_temp(2, I32), utb_imm(0, I32), UTB_NONE);
  utb_emit(ir, TCCIR_OP_JUMPIF, utb_imm(Lelse, I32), utb_temp(0, I32), UTB_NONE);
  utb_emit4(ir, TCCIR_OP_STORE_INDEXED, utb_temp(1, I32), utb_imm(42, I32), utb_temp(2, I32), utb_imm(2, I32));
  utb_emit(ir, TCCIR_OP_JUMP, utb_imm(Lmerge, I32), UTB_NONE, UTB_NONE);
  utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  int else_label = utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  ir->compact_instructions[else_label].is_jump_target = 1;
  utb_emit4(ir, TCCIR_OP_STORE_INDEXED, utb_temp(1, I32), utb_imm(42, I32), utb_temp(2, I32), utb_imm(2, I32));
  utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  int merge_label = utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  ir->compact_instructions[merge_label].is_jump_target = 1;
  int load = utb_emit4(ir, TCCIR_OP_LOAD_INDEXED, utb_temp(3, I32), utb_temp(1, I32), utb_temp(2, I32), utb_imm(2, I32));
  utb_emit(ir, TCCIR_OP_RETURNVALUE, UTB_NONE, utb_temp(3, I32), UTB_NONE);

  int changes = ssa_opt_diamond_store_fwd_core(ir);

  UT_ASSERT_EQ(changes, 0);
  UT_ASSERT_EQ(utb_op(ir, load), TCCIR_OP_LOAD_INDEXED);

  utb_free(ir);
  return 0;
}

/* NEGATIVE (guard): a STORE_POSTINC after the candidate store may alias the
 * stored slot, so the arm is rejected. */
UT_TEST(test_diamond_store_fwd_postinc_arm_kept)
{
  TCCIRState *ir = utb_new();
  utb_pools_init(ir);
  utb_alloc_tmp_intervals(ir, 8);

  int Lelse = 9;
  int Lmerge = 12;

  utb_emit(ir, TCCIR_OP_ASSIGN, utb_temp(0, I32), utb_imm(1, I32), UTB_NONE);
  utb_emit(ir, TCCIR_OP_LEA, utb_temp(1, I32), slot_addr(200), UTB_NONE);
  utb_emit(ir, TCCIR_OP_ASSIGN, utb_temp(2, I32), utb_imm(0, I32), UTB_NONE);
  utb_emit(ir, TCCIR_OP_LEA, utb_temp(4, I32), slot_addr(300), UTB_NONE);
  utb_emit(ir, TCCIR_OP_JUMPIF, utb_imm(Lelse, I32), utb_temp(0, I32), UTB_NONE);
  utb_emit4(ir, TCCIR_OP_STORE_INDEXED, utb_temp(1, I32), utb_imm(42, I32), utb_temp(2, I32), utb_imm(2, I32));
  utb_emit(ir, TCCIR_OP_STORE_POSTINC, utb_lval(utb_temp(4, I32)), utb_imm(1, I32), UTB_NONE);
  utb_emit(ir, TCCIR_OP_JUMP, utb_imm(Lmerge, I32), UTB_NONE, UTB_NONE);
  utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  int else_label = utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  ir->compact_instructions[else_label].is_jump_target = 1;
  utb_emit4(ir, TCCIR_OP_STORE_INDEXED, utb_temp(1, I32), utb_imm(42, I32), utb_temp(2, I32), utb_imm(2, I32));
  utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  int merge_label = utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  ir->compact_instructions[merge_label].is_jump_target = 1;
  int load = utb_emit4(ir, TCCIR_OP_LOAD_INDEXED, utb_temp(3, I32), utb_temp(1, I32), utb_temp(2, I32), utb_imm(2, I32));
  utb_emit(ir, TCCIR_OP_RETURNVALUE, UTB_NONE, utb_temp(3, I32), UTB_NONE);

  int changes = ssa_opt_diamond_store_fwd_core(ir);

  UT_ASSERT_EQ(changes, 0);
  UT_ASSERT_EQ(utb_op(ir, load), TCCIR_OP_LOAD_INDEXED);

  utb_free(ir);
  return 0;
}

/* NEGATIVE (guard): byte store read back by a word load must not fold; the
 * stored bytes only cover part of the loaded value. */
UT_TEST(test_diamond_store_fwd_width_mismatch_kept)
{
  TCCIRState *ir = utb_new();
  utb_pools_init(ir);
  utb_alloc_tmp_intervals(ir, 8);

  int Lelse = 7;
  int Lmerge = 10;

  utb_emit(ir, TCCIR_OP_ASSIGN, utb_temp(0, I32), utb_imm(1, I32), UTB_NONE);
  utb_emit(ir, TCCIR_OP_LEA, utb_temp(1, I32), slot_addr(200), UTB_NONE);
  utb_emit(ir, TCCIR_OP_ASSIGN, utb_temp(2, I32), utb_imm(0, I32), UTB_NONE);
  utb_emit(ir, TCCIR_OP_JUMPIF, utb_imm(Lelse, I32), utb_temp(0, I32), UTB_NONE);
  utb_emit4(ir, TCCIR_OP_STORE_INDEXED, utb_temp(1, IROP_BTYPE_INT8), utb_imm(42, I32), utb_temp(2, I32), utb_imm(0, I32));
  utb_emit(ir, TCCIR_OP_JUMP, utb_imm(Lmerge, I32), UTB_NONE, UTB_NONE);
  utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  int else_label = utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  ir->compact_instructions[else_label].is_jump_target = 1;
  utb_emit4(ir, TCCIR_OP_STORE_INDEXED, utb_temp(1, IROP_BTYPE_INT8), utb_imm(42, I32), utb_temp(2, I32), utb_imm(0, I32));
  utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  int merge_label = utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  ir->compact_instructions[merge_label].is_jump_target = 1;
  int load = utb_emit4(ir, TCCIR_OP_LOAD_INDEXED, utb_temp(3, I32), utb_temp(1, I32), utb_temp(2, I32), utb_imm(0, I32));
  utb_emit(ir, TCCIR_OP_RETURNVALUE, UTB_NONE, utb_temp(3, I32), UTB_NONE);

  int changes = ssa_opt_diamond_store_fwd_core(ir);

  UT_ASSERT_EQ(changes, 0);
  UT_ASSERT_EQ(utb_op(ir, load), TCCIR_OP_LOAD_INDEXED);

  utb_free(ir);
  return 0;
}

/* POSITIVE: byte store of an over-wide constant folds to the sign-extended
 * truncation the byte load would produce (511 -> (int8_t)0xFF -> -1). */
UT_TEST(test_diamond_store_fwd_byte_sign_extend)
{
  TCCIRState *ir = utb_new();
  utb_pools_init(ir);
  utb_alloc_tmp_intervals(ir, 8);

  int Lelse = 7;
  int Lmerge = 10;

  utb_emit(ir, TCCIR_OP_ASSIGN, utb_temp(0, I32), utb_imm(1, I32), UTB_NONE);
  utb_emit(ir, TCCIR_OP_LEA, utb_temp(1, I32), slot_addr(200), UTB_NONE);
  utb_emit(ir, TCCIR_OP_ASSIGN, utb_temp(2, I32), utb_imm(0, I32), UTB_NONE);
  utb_emit(ir, TCCIR_OP_JUMPIF, utb_imm(Lelse, I32), utb_temp(0, I32), UTB_NONE);
  utb_emit4(ir, TCCIR_OP_STORE_INDEXED, utb_temp(1, IROP_BTYPE_INT8), utb_imm(511, I32), utb_temp(2, I32), utb_imm(0, I32));
  utb_emit(ir, TCCIR_OP_JUMP, utb_imm(Lmerge, I32), UTB_NONE, UTB_NONE);
  utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  int else_label = utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  ir->compact_instructions[else_label].is_jump_target = 1;
  utb_emit4(ir, TCCIR_OP_STORE_INDEXED, utb_temp(1, IROP_BTYPE_INT8), utb_imm(511, I32), utb_temp(2, I32), utb_imm(0, I32));
  utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  int merge_label = utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  ir->compact_instructions[merge_label].is_jump_target = 1;
  int load = utb_emit4(ir, TCCIR_OP_LOAD_INDEXED, utb_temp(3, IROP_BTYPE_INT8), utb_temp(1, I32), utb_temp(2, I32), utb_imm(0, I32));
  utb_emit(ir, TCCIR_OP_RETURNVALUE, UTB_NONE, utb_temp(3, IROP_BTYPE_INT8), UTB_NONE);

  int changes = ssa_opt_diamond_store_fwd_core(ir);

  UT_ASSERT(changes > 0);
  UT_ASSERT_EQ(utb_op(ir, load), TCCIR_OP_ASSIGN);
  IROperand s1 = utb_src1(ir, load);
  UT_ASSERT(irop_is_immediate(s1));
  UT_ASSERT_EQ((int)irop_get_imm64_ex(ir, s1), -1);

  utb_free(ir);
  return 0;
}

/* NEGATIVE (guard): fused arms with different constants and a fallthrough else
 * arm: no two-def TEMP is inserted, the merge load stays. */
UT_TEST(test_diamond_store_fwd_diff_const_fused_fallthrough_keeps_load)
{
  TCCIRState *ir = utb_new();
  utb_pools_init(ir);
  utb_alloc_tmp_intervals(ir, 8);

  int Lelse = 7;
  int Lmerge = 10;

  utb_emit(ir, TCCIR_OP_ASSIGN, utb_temp(0, I32), utb_imm(1, I32), UTB_NONE);
  utb_emit(ir, TCCIR_OP_LEA, utb_temp(1, I32), slot_addr(200), UTB_NONE);
  utb_emit(ir, TCCIR_OP_ASSIGN, utb_temp(2, I32), utb_imm(0, I32), UTB_NONE);
  utb_emit(ir, TCCIR_OP_JUMPIF, utb_imm(Lelse, I32), utb_temp(0, I32), UTB_NONE);
  utb_emit4(ir, TCCIR_OP_STORE_INDEXED, utb_temp(1, I32), utb_imm(7, I32), utb_temp(2, I32), utb_imm(2, I32));
  utb_emit(ir, TCCIR_OP_JUMP, utb_imm(Lmerge, I32), UTB_NONE, UTB_NONE);
  utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  int else_label = utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  ir->compact_instructions[else_label].is_jump_target = 1;
  utb_emit4(ir, TCCIR_OP_STORE_INDEXED, utb_temp(1, I32), utb_imm(5, I32), utb_temp(2, I32), utb_imm(2, I32));
  utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  int merge_label = utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  ir->compact_instructions[merge_label].is_jump_target = 1;
  utb_emit4(ir, TCCIR_OP_LOAD_INDEXED, utb_temp(3, I32), utb_temp(1, I32), utb_temp(2, I32), utb_imm(2, I32));
  utb_emit(ir, TCCIR_OP_RETURNVALUE, UTB_NONE, utb_temp(3, I32), UTB_NONE);
  ir->next_temporary_variable = 8;

  int changes = ssa_opt_diamond_store_fwd_core(ir);

  UT_ASSERT_EQ(changes, 0);
  UT_ASSERT_EQ(ir->next_instruction_index, 13);
  UT_ASSERT_EQ(utb_op(ir, 11), TCCIR_OP_LOAD_INDEXED);

  utb_free(ir);
  return 0;
}

/* POSITIVE: constants that differ raw but agree after byte truncation
 * (511/767 -> 0xFF) take the cheap same-value path: no inserts, load folds. */
UT_TEST(test_diamond_store_fwd_diff_const_norm_equal)
{
  TCCIRState *ir = utb_new();
  utb_pools_init(ir);
  utb_alloc_tmp_intervals(ir, 8);

  int Lelse = 7;
  int Lmerge = 10;

  utb_emit(ir, TCCIR_OP_ASSIGN, utb_temp(0, I32), utb_imm(1, I32), UTB_NONE);
  utb_emit(ir, TCCIR_OP_LEA, utb_temp(1, I32), slot_addr(200), UTB_NONE);
  utb_emit(ir, TCCIR_OP_ASSIGN, utb_temp(2, I32), utb_imm(0, I32), UTB_NONE);
  utb_emit(ir, TCCIR_OP_JUMPIF, utb_imm(Lelse, I32), utb_temp(0, I32), UTB_NONE);
  utb_emit4(ir, TCCIR_OP_STORE_INDEXED, utb_temp(1, IROP_BTYPE_INT8), utb_imm(511, I32), utb_temp(2, I32), utb_imm(0, I32));
  utb_emit(ir, TCCIR_OP_JUMP, utb_imm(Lmerge, I32), UTB_NONE, UTB_NONE);
  utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  int else_label = utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  ir->compact_instructions[else_label].is_jump_target = 1;
  utb_emit4(ir, TCCIR_OP_STORE_INDEXED, utb_temp(1, IROP_BTYPE_INT8), utb_imm(767, I32), utb_temp(2, I32), utb_imm(0, I32));
  utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  int merge_label = utb_emit(ir, TCCIR_OP_NOP, UTB_NONE, UTB_NONE, UTB_NONE);
  ir->compact_instructions[merge_label].is_jump_target = 1;
  int load = utb_emit4(ir, TCCIR_OP_LOAD_INDEXED, utb_temp(3, IROP_BTYPE_INT8), utb_temp(1, I32), utb_temp(2, I32), utb_imm(0, I32));
  utb_emit(ir, TCCIR_OP_RETURNVALUE, UTB_NONE, utb_temp(3, IROP_BTYPE_INT8), UTB_NONE);
  ir->next_temporary_variable = 8;

  int n_before = ir->next_instruction_index;
  int changes = ssa_opt_diamond_store_fwd_core(ir);

  UT_ASSERT_EQ(changes, 1);
  UT_ASSERT_EQ(ir->next_instruction_index, n_before);
  UT_ASSERT_EQ(utb_op(ir, load), TCCIR_OP_ASSIGN);
  IROperand s1 = utb_src1(ir, load);
  UT_ASSERT(irop_is_immediate(s1));
  UT_ASSERT_EQ((int)irop_get_imm64_ex(ir, s1), -1);

  utb_free(ir);
  return 0;
}
