/*
 *  TCC IR - Branch-folding generator table (pre-SSA engine)
 *
 *  Generators:
 *    branch_fold_test_zero — fold TEST_ZERO #const + JUMPIF to unconditional/NOP
 *    branch_fold_cmp       — fold CMP #const,#const + JUMPIF to unconditional/NOP
 *    setif_branch_fuse     — fuse CMP+SETIF+TEST_ZERO+JUMPIF → CMP+JUMPIF
 *    setif_branch_remat    — redo the comparison at a DISTANT branch on its
 *                            SETIF result, so the 0/1 never gets materialized
 *
 *  Copyright (c) 2025 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 */

#define USING_GLOBALS

#include "ir.h"
#include "opt.h"
#include "opt_engine.h"
#include "opt_utils.h"
#include "opt_dsl.h"
#include "opt/flat/branch.h"

static int ir_branch_cmp_width(IROperand src1, IROperand src2)
{
  return (irop_get_btype(src1) == IROP_BTYPE_INT64 ||
          irop_get_btype(src2) == IROP_BTYPE_INT64)
             ? 64
             : 32;
}

static int ir_branch_eval_const_cmp(int64_t val1, int64_t val2, int cond,
                                    IROperand src1, IROperand src2)
{
  if (ir_branch_cmp_width(src1, src2) != 64)
  {
    uint32_t u1 = (uint32_t)val1;
    uint32_t u2 = (uint32_t)val2;
    int32_t s1 = (int32_t)u1;
    int32_t s2 = (int32_t)u2;
    switch (cond)
    {
    case TOK_EQ:
      return u1 == u2;
    case TOK_NE:
      return u1 != u2;
    case TOK_LT:
      return s1 < s2;
    case TOK_GE:
      return s1 >= s2;
    case TOK_LE:
      return s1 <= s2;
    case TOK_GT:
      return s1 > s2;
    case TOK_ULT:
      return u1 < u2;
    case TOK_UGE:
      return u1 >= u2;
    case TOK_ULE:
      return u1 <= u2;
    case TOK_UGT:
      return u1 > u2;
    default:
      break;
    }
  }
  return evaluate_compare_condition(val1, val2, cond);
}

OPT_GEN_FLAT(branch_fold_test_zero, TCCIR_OP_TEST_ZERO)
{
  MATCH();
  BIND(src1);

  if (!irop_is_immediate(src1))
    return 0;

  int j = ir_skip_nops_forward(ir, i + 1, ir->next_instruction_index);
  if (j >= ir->next_instruction_index)
    return 0;
  IRQuadCompact *jump_q = &ir->compact_instructions[j];
  if (jump_q->op != TCCIR_OP_JUMPIF)
    return 0;

  int64_t val = irop_get_imm64_ex(ir, src1);
  IROperand cond = tcc_ir_op_get_src1(ir, jump_q);
  int tok = (int)irop_get_imm64_ex(ir, cond);

  int branch_taken;
  if (tok == 0x94)
    branch_taken = (val == 0);
  else if (tok == 0x95)
    branch_taken = (val != 0);
  else
    return 0;

  if (branch_taken) {
    IROperand jump_dest = tcc_ir_op_get_dest(ir, jump_q);
    q->op = TCCIR_OP_NOP;
    jump_q->op = TCCIR_OP_JUMP;
    tcc_ir_set_dest(ir, j, jump_dest);
  } else {
    q->op = TCCIR_OP_NOP;
    jump_q->op = TCCIR_OP_NOP;
    /* not-taken JUMPIF leaves stale flags: fold a dependent SETIF to its known constant */
    int k = ir_skip_nops_forward(ir, j + 1, ir->next_instruction_index);
    if (k < ir->next_instruction_index)
    {
      IRQuadCompact *setif_q = &ir->compact_instructions[k];
      if (setif_q->op == TCCIR_OP_SETIF && !setif_q->is_jump_target)
      {
        IROperand setif_cond = tcc_ir_op_get_src1(ir, setif_q);
        int setif_tok = (int)irop_get_imm64_ex(ir, setif_cond);
        int setif_result = -1;
        if (setif_tok == 0x95)
          setif_result = (val != 0) ? 1 : 0;
        else if (setif_tok == 0x94)
          setif_result = (val == 0) ? 1 : 0;
        if (setif_result >= 0)
        {
          IROperand setif_dest = tcc_ir_op_get_dest(ir, setif_q);
          IROperand imm = irop_make_imm32(-1, setif_result, irop_get_btype(setif_dest));
          setif_q->op = TCCIR_OP_ASSIGN;
          tcc_ir_set_src1(ir, k, imm);
          tcc_ir_set_src2(ir, k, IROP_NONE);
        }
      }
    }
  }

  return 1;
}

OPT_GEN_FLAT(branch_fold_cmp, TCCIR_OP_CMP)
{
  MATCH();
  BIND(src1);
  BIND(src2);

  if (!irop_is_immediate(src1) || !irop_is_immediate(src2))
    return 0;

  int j = ir_skip_nops_forward(ir, i + 1, ir->next_instruction_index);
  if (j >= ir->next_instruction_index)
    return 0;
  IRQuadCompact *jump_q = &ir->compact_instructions[j];
  if (jump_q->op != TCCIR_OP_JUMPIF)
    return 0;

  int64_t val1 = irop_get_imm64_ex(ir, src1);
  int64_t val2 = irop_get_imm64_ex(ir, src2);
  IROperand cond = tcc_ir_op_get_src1(ir, jump_q);
  int tok = (int)irop_get_imm64_ex(ir, cond);

  int result = ir_branch_eval_const_cmp(val1, val2, tok, src1, src2);
  if (result < 0)
    return 0;

  if (result) {
    IROperand jump_dest = tcc_ir_op_get_dest(ir, jump_q);
    q->op = TCCIR_OP_NOP;
    jump_q->op = TCCIR_OP_JUMP;
    tcc_ir_set_dest(ir, j, jump_dest);
  } else {
    q->op = TCCIR_OP_NOP;
    jump_q->op = TCCIR_OP_NOP;
  }

  return 1;
}

OPT_GEN_FLAT(setif_branch_fuse, TCCIR_OP_CMP)
{
  MATCH();

  int n = ir->next_instruction_index;
  /* NOP-tolerant: passes leave NOP holes between the four ops (the inlined
   * bool-check chains of 20141107-1 carry one after the SETIF). */
  int si = ir_skip_nops_forward(ir, i + 1, n);
  if (si >= n)
    return 0;
  int ti = ir_skip_nops_forward(ir, si + 1, n);
  if (ti >= n)
    return 0;

  IRQuadCompact *setif_q = &ir->compact_instructions[si];
  if (setif_q->op != TCCIR_OP_SETIF)
    return 0;

  /* Look through one `U <- T` temp alias between SETIF and TEST_ZERO — the
   * residue of a const-folded `T XOR #0` that later cleanups would remove
   * anyway (20141107-1 site 1). */
  int ai = -1;
  int32_t alias_vr = -1;
  {
    IRQuadCompact *maybe_assign = &ir->compact_instructions[ti];
    if (maybe_assign->op == TCCIR_OP_ASSIGN && !maybe_assign->is_jump_target)
    {
      IROperand ad = tcc_ir_op_get_dest(ir, maybe_assign);
      IROperand as = tcc_ir_op_get_src1(ir, maybe_assign);
      IROperand sd = tcc_ir_op_get_dest(ir, setif_q);
      if (!ad.is_lval && !as.is_lval &&
          irop_get_vreg(as) >= 0 && irop_get_vreg(as) == irop_get_vreg(sd) &&
          irop_get_vreg(ad) >= 0 &&
          TCCIR_DECODE_VREG_TYPE(irop_get_vreg(ad)) == TCCIR_VREG_TYPE_TEMP &&
          irop_get_btype(ad) != IROP_BTYPE_INT64)
      {
        ai = ti;
        alias_vr = irop_get_vreg(ad);
        ti = ir_skip_nops_forward(ir, ti + 1, n);
        if (ti >= n)
          return 0;
      }
    }
  }
  int ji = ir_skip_nops_forward(ir, ti + 1, n);
  if (ji >= n)
    return 0;

  IRQuadCompact *test_q = &ir->compact_instructions[ti];
  IRQuadCompact *jump_q = &ir->compact_instructions[ji];
  /* 64-bit EQ/NE emit CMP T,#0 instead of TEST_ZERO T; both set Z from T==0 */
  if (test_q->op == TCCIR_OP_TEST_ZERO)
  {
  }
  else if (test_q->op == TCCIR_OP_CMP)
  {
    IROperand test_src2 = tcc_ir_op_get_src2(ir, test_q);
    if (!irop_is_immediate(test_src2) || irop_get_imm64_ex(ir, test_src2) != 0)
      return 0;
  }
  else
  {
    return 0;
  }
  if (jump_q->op != TCCIR_OP_JUMPIF)
    return 0;

  if (setif_q->is_jump_target || test_q->is_jump_target || jump_q->is_jump_target)
    return 0;

  IROperand setif_dest = tcc_ir_op_get_dest(ir, setif_q);
  IROperand test_src1 = tcc_ir_op_get_src1(ir, test_q);
  int32_t setif_vr = irop_get_vreg(setif_dest);
  int32_t test_vr = irop_get_vreg(test_src1);

  if (setif_vr < 0)
    return 0;
  if (ai >= 0)
  {
    if (test_vr == alias_vr)
    {
      /* live alias: SETIF -> assign -> TEST reads the alias */
      if (!tcc_ir_vreg_has_single_use(ir, setif_vr, -1) ||
          !tcc_ir_vreg_has_single_use(ir, alias_vr, -1))
        return 0;
    }
    else if (test_vr == setif_vr)
    {
      /* dead alias corpse: const-prop rewired TEST back to the SETIF result
       * (the folded `T XOR #0`), leaving the copy unread.  Require the alias
       * genuinely dead and the SETIF's only OTHER reader to be the TEST. */
      if (!tcc_ir_vreg_has_single_use(ir, setif_vr, ai))
        return 0;
      for (int u = 0; u < n; u++)
      {
        IRQuadCompact *uq = &ir->compact_instructions[u];
        if (u == ai || uq->op == TCCIR_OP_NOP)
          continue;
        for (int k = 1; k <= 3; k++)
        {
          IROperand op = (k == 1)   ? tcc_ir_op_get_src1(ir, uq)
                         : (k == 2) ? tcc_ir_op_get_src2(ir, uq)
                                    : tcc_ir_op_get_accum(ir, uq);
          if (irop_get_vreg(op) == alias_vr)
            return 0;
        }
        if (irop_config[uq->op].has_dest)
        {
          IROperand d = tcc_ir_op_get_dest(ir, uq);
          if (d.is_lval && irop_get_vreg(d) == alias_vr)
            return 0;
        }
      }
    }
    else
      return 0;
  }
  else
  {
    if (test_vr != setif_vr)
      return 0;
    if (!tcc_ir_vreg_has_single_use(ir, setif_vr, -1))
      return 0;
  }

  IROperand setif_src1 = tcc_ir_op_get_src1(ir, setif_q);
  IROperand jump_src1 = tcc_ir_op_get_src1(ir, jump_q);
  int setif_tok = (int)irop_get_imm64_ex(ir, setif_src1);
  int jump_tok = (int)irop_get_imm64_ex(ir, jump_src1);

  int new_tok;
  if (jump_tok == 0x94)
    new_tok = invert_cond_token(setif_tok);
  else if (jump_tok == 0x95)
    new_tok = setif_tok;
  else
    return 0;

  if (new_tok < 0)
    return 0;

  int btype = irop_get_btype(jump_src1);
  IROperand new_cond = irop_make_imm32(-1, new_tok, btype);
  tcc_ir_set_src1(ir, ji, new_cond);

  setif_q->op = TCCIR_OP_NOP;
  test_q->op = TCCIR_OP_NOP;
  if (ai >= 0)
    ir->compact_instructions[ai].op = TCCIR_OP_NOP;

  return 1;
}

/* Side-table annotations keyed by orig_index change what a CMP compares: a
 * barrel shift folded into src2 (`cmp.w r4, ip, lsr #24`), a 64-bit zero-half
 * or dead-half verdict.  They stay with the instruction, not the operands, so
 * the comparison re-emitted at a distant branch under that branch's orig_index
 * compared the unshifted register.  An annotated compare is not rematerialized,
 * and neither is one written over an annotated test (its annotation would
 * describe the old test).  TCC_DISABLE_PASS=setif_remat_annot_guard drops
 * this check (A/B only: unsound). */
static int remat_annotated(const TCCIRState *ir, const IRQuadCompact *q)
{
  if (tcc_ir_opt_pass_disabled("setif_remat_annot_guard"))
    return 0;
  return tcc_ir_barrel_shift_at(ir, q) != 0 || tcc_ir_shift64_dead_half_at(ir, q) != 0 ||
         tcc_ir_zero_half64_at(ir, q) != 0 || tcc_ir_bfi_params_at(ir, q) != 0;
}

/* CMP a,b; SETIF cond -> T, where every use of T is a branch test
 *      ->  the comparison redone at each branch, and the quartet deleted.
 *
 * setif_branch_fuse above needs the TEST_ZERO to be the very next instruction.
 * The predicates soft float is built from are not: `const int a_max_exp =
 * (a_exp == 0x7FF);` is computed at the top of __aeabi_dadd and branched on
 * forty instructions later -- sometimes twice -- so the boolean is materialized
 * with a `cmp`/`ite`/`moveq`/`movne` quartet and then tested against zero again
 * at every use.  Redoing the comparison at the branch costs the same two
 * instructions the TEST_ZERO pair already cost, and makes the quartet dead.
 *
 * Legality needs no dataflow walk.  The SETIF is T's only definition, so a path
 * reaching a use without executing it would be reading an uninitialised value;
 * and only NOPs separate the CMP from the SETIF, so whenever T is defined the
 * comparison ran.  What is left to establish is that the operands still HOLD
 * what was compared, which is why each non-immediate one must have exactly one
 * definition in the function -- and must be a value, not a memory read, whose
 * repetition could observe a different word.
 *
 * At most one non-immediate operand.  The transform trades the boolean's live
 * range for its operands', over the same span; with one register operand that
 * is a wash, with two it hands the allocator an extra simultaneous value -- the
 * trade that reverted five earlier attempts on this same library.
 *
 * The now-orphaned CMP is left for orphan_cmp_elim: whether its flags still
 * have a consumer is that pass's question, not this one's.
 */
OPT_GEN_FLAT(setif_branch_remat, TCCIR_OP_CMP)
{
  MATCH();
  BIND(src1);
  BIND(src2);

  const int n = ir->next_instruction_index;
  int si = ir_skip_nops_forward(ir, i + 1, n);
  if (si >= n)
    return 0;

  IRQuadCompact *setif_q = &ir->compact_instructions[si];
  if (setif_q->op != TCCIR_OP_SETIF)
    return 0;
  if (remat_annotated(ir, q))
    return 0;
  /* A label anywhere between means the SETIF is reachable without the CMP. */
  for (int j = i + 1; j <= si; j++)
    if (ir->compact_instructions[j].is_jump_target)
      return 0;

  IROperand setif_dest = tcc_ir_op_get_dest(ir, setif_q);
  int32_t sv = irop_get_vreg(setif_dest);
  if (sv < 0 || setif_dest.is_lval)
    return 0;
  /* A named local counts as well as a temp -- `const int a_max_exp = ...` is
   * exactly the shape this is here for.  Its address escaping is caught by the
   * use scan below, which admits nothing but a branch test. */
  if (TCCIR_DECODE_VREG_TYPE(sv) != TCCIR_VREG_TYPE_TEMP &&
      TCCIR_DECODE_VREG_TYPE(sv) != TCCIR_VREG_TYPE_VAR)
    return 0;
  if (irop_get_btype(setif_dest) == IROP_BTYPE_INT64)
    return 0;
  if (tcc_ir_access_is_volatile(ir, setif_dest))
    return 0;
  /* That the SETIF is sv's only definition is settled by the use scan below,
   * which turns down any other instruction writing sv. */

  int nregs = 0;
  int32_t reg_vr[2] = {-1, -1};
  for (int k = 0; k < 2; k++)
  {
    IROperand o = k ? src2 : src1;
    if (irop_is_plain_imm(o))
      continue;
    int32_t vr = irop_get_vreg(o);
    if (vr < 0 || o.is_lval || irop_is_local(o) || irop_is_sym(o))
      return 0;
    /* A TEMP and nothing else.  Its address is never taken, so no callee and
     * no store through a pointer can change it behind this scan -- and unlike
     * a parameter it carries no implicit definition at function entry, which
     * tcc_ir_vreg_has_single_def does not count.  (A parameter with one
     * explicit def therefore has TWO, and comparing it again at the branch
     * would compare the NEW value: the f2 case in tests2 pins that.) */
    if (TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP)
      return 0;
    reg_vr[nregs++] = vr; /* single definitions counted in the use scan below */
  }
  if (nregs == 0)
    return 0; /* constant folding owns this shape */

  const int setif_tok = (int)irop_get_imm64_ex(ir, tcc_ir_op_get_src1(ir, setif_q));
  const int inv_tok = invert_cond_token(setif_tok);

#define REMAT_MAX_USES 8
  int use_idx[REMAT_MAX_USES];
  int jmp_idx[REMAT_MAX_USES];
  int new_tok[REMAT_MAX_USES];
  int nuses = 0;

  /* One walk for three facts: the uses of sv, that nothing but the SETIF
   * writes sv, and that each compared register has exactly one definition --
   * each was a walk of the whole function per CMP, and Zig's C backend emits
   * a CMP + SETIF for nearly every condition. */
  int reg_defs[2] = {0, 0};
  for (int u = 0; u < n; u++)
  {
    IRQuadCompact *uq = &ir->compact_instructions[u];
    if (uq->op == TCCIR_OP_NOP)
      continue;
    {
      /* Most instructions mention none of the three. */
      const IROperand *words = ir->iroperand_pool + uq->operand_base;
      const int nw = tcc_ir_quad_operand_words(ir, uq);
      int mentioned = 0;
      for (int w = 0; w < nw; w++)
      {
        const uint32_t bits = IROP_VREG_BITS(words[w]);
        mentioned |= bits == (uint32_t)sv || bits == (uint32_t)reg_vr[0] || bits == (uint32_t)reg_vr[1];
      }
      if (!mentioned)
        continue;
    }
    if (irop_config[uq->op].has_dest && irop_get_vreg(tcc_ir_op_get_dest(ir, uq)) == reg_vr[0])
      reg_defs[0]++;
    if (nregs == 2 && irop_config[uq->op].has_dest &&
        irop_get_vreg(tcc_ir_op_get_dest(ir, uq)) == reg_vr[1])
      reg_defs[1]++;
    if (u == si)
      continue;
    if (irop_config[uq->op].has_dest && irop_get_vreg(tcc_ir_op_get_dest(ir, uq)) == sv)
      return 0; /* redefined, or written through as an address */

    int reads = 0;
    for (int k = 1; k <= 3; k++)
    {
      IROperand o = (k == 1)   ? (irop_config[uq->op].has_src1 ? tcc_ir_op_get_src1(ir, uq) : IROP_NONE)
                    : (k == 2) ? (irop_config[uq->op].has_src2 ? tcc_ir_op_get_src2(ir, uq) : IROP_NONE)
                               : (uq->op == TCCIR_OP_MLA ? tcc_ir_op_get_accum(ir, uq) : IROP_NONE);
      if (irop_get_vreg(o) == sv)
        reads = 1;
    }
    if (!reads)
      continue;
    if (u < si || nuses >= REMAT_MAX_USES)
      return 0;
    if (remat_annotated(ir, uq))
      return 0;

    /* 64-bit EQ/NE emits `CMP T,#0` where the 32-bit form emits TEST_ZERO;
     * both set Z from T == 0 and both occupy one slot, which is what lets the
     * comparison be written back over them without moving anything. */
    if (uq->op == TCCIR_OP_TEST_ZERO)
    {
      if (irop_get_vreg(tcc_ir_op_get_src1(ir, uq)) != sv)
        return 0;
    }
    else if (uq->op == TCCIR_OP_CMP)
    {
      IROperand a = tcc_ir_op_get_src1(ir, uq);
      IROperand b = tcc_ir_op_get_src2(ir, uq);
      if (irop_get_vreg(a) != sv || !irop_is_plain_imm(b) || irop_get_imm64_ex(ir, b) != 0)
        return 0;
    }
    else
      return 0;

    int ji = ir_skip_nops_forward(ir, u + 1, n);
    if (ji >= n)
      return 0;
    IRQuadCompact *jq = &ir->compact_instructions[ji];
    if (jq->op != TCCIR_OP_JUMPIF)
      return 0;
    for (int j = u + 1; j <= ji; j++)
      if (ir->compact_instructions[j].is_jump_target)
        return 0;

    int jt = (int)irop_get_imm64_ex(ir, tcc_ir_op_get_src1(ir, jq));
    int nt;
    if (jt == 0x94)
      nt = inv_tok;
    else if (jt == 0x95)
      nt = setif_tok;
    else
      return 0;
    if (nt < 0)
      return 0;

    use_idx[nuses] = u;
    jmp_idx[nuses] = ji;
    new_tok[nuses] = nt;
    nuses++;
  }
  if (nuses == 0 || reg_defs[0] != 1 || (nregs == 2 && reg_defs[1] != 1))
    return 0;

  /* TEST_ZERO owns ONE operand slot and CMP needs two, so the comparison
   * cannot be written over it in place -- the src2 write would land in the
   * next instruction's operands.  Take fresh slots at the pool tail and
   * re-point operand_base, and take them all BEFORE mutating anything so a
   * pool that will not grow leaves the IR untouched. */
  int new_base[REMAT_MAX_USES];
  for (int u = 0; u < nuses; u++)
  {
    tcc_ir_pool_ensure(ir, 2);
    if (ir->iroperand_pool_count + 2 > ir->iroperand_pool_capacity)
      return 0;
    new_base[u] = ir->iroperand_pool_count;
    tcc_ir_pool_add(ir, src1);
    tcc_ir_pool_add(ir, src2);
  }

  for (int u = 0; u < nuses; u++)
  {
    IRQuadCompact *uq = &ir->compact_instructions[use_idx[u]];
    IROperand jcond = tcc_ir_op_get_src1(ir, &ir->compact_instructions[jmp_idx[u]]);
    uq->op = TCCIR_OP_CMP;
    uq->operand_base = new_base[u];
    tcc_ir_set_src1(ir, jmp_idx[u], irop_make_imm32(-1, new_tok[u], irop_get_btype(jcond)));
  }
  setif_q->op = TCCIR_OP_NOP;
#undef REMAT_MAX_USES
  return 1;
}

/* (SETIF cond -> T); U <- T XOR #1  ->  U <- SETIF !cond, when T is single-use
 * and only NOPs separate the two (the CMP's flags are still current at the XOR
 * position).  A SETIF result is 0/1, so XOR #1 is boolean NOT.  Feeds the
 * `((x != k) ^ const_b)` chains of inlined bool checks into setif_branch_fuse. */
OPT_GEN_FLAT(setif_xor_invert, TCCIR_OP_XOR)
{
  MATCH();
  BIND(dest);
  BIND(src1);
  BIND(src2);

  int64_t mask;
  if (!irop_is_plain_imm(src2))
    return 0;
  mask = irop_get_imm64_ex(ir, src2);
  if (mask != 1 && mask != 0) /* 1 = boolean NOT of a 0/1 SETIF; 0 = identity */
    return 0;
  if (irop_get_btype(dest) == IROP_BTYPE_INT64)
    return 0;

  int32_t xvr = irop_get_vreg(src1);
  if (xvr < 0 || src1.is_lval)
    return 0;

  /* previous non-NOP must be the SETIF defining src1 */
  int si = i - 1;
  while (si >= 0 && ir->compact_instructions[si].op == TCCIR_OP_NOP)
    si--;
  if (si < 0)
    return 0;
  IRQuadCompact *setif_q = &ir->compact_instructions[si];
  if (setif_q->op != TCCIR_OP_SETIF || q->is_jump_target)
    return 0;
  IROperand setif_dest = tcc_ir_op_get_dest(ir, setif_q);
  if (irop_get_vreg(setif_dest) != xvr)
    return 0;
  if (!tcc_ir_vreg_has_single_use(ir, xvr, -1))
    return 0;

  /* The XOR must be reached ONLY by falling through from the SETIF.  The
   * instructions between them are NOPs, but a NOP can still carry a jump label
   * after its instruction was folded away (e.g. a diamond merge whose UDIV/AND
   * collapsed to constants).  Such a label means another path — the else arm of
   * a `cond ? setif_expr : other` — reaches the XOR without executing the
   * CMP/SETIF: its flags are stale AND src1 (the SETIF dest) is a phi temp
   * holding the else value there.  Rewriting the XOR to an unconditional SETIF
   * would drop that arm (fuzz seed struct_byval:6988).  Bail on any join. */
  for (int j = si + 1; j <= i; j++)
    if (ir->compact_instructions[j].is_jump_target)
      return 0;

  IROperand setif_cond = tcc_ir_op_get_src1(ir, setif_q);
  int tok = (int)irop_get_imm64_ex(ir, setif_cond);
  if (mask == 1)
  {
    tok = invert_cond_token(tok);
    if (tok < 0)
      return 0;
  }

  {
    IROperand new_cond = irop_make_imm32(-1, tok, irop_get_btype(setif_cond));
    IROperand new_dest = dest;
    q->op = TCCIR_OP_SETIF;
    tcc_ir_set_dest(ir, i, new_dest);
    tcc_ir_set_src1(ir, i, new_cond);
    tcc_ir_set_src2(ir, i, IROP_NONE);
    setif_q->op = TCCIR_OP_NOP;
  }
  return 1;
}

/* CALL f -> T (f returns _Bool per its declared type); CMP T,#0;
 * X <- SETIF(!=)  ->  X <- T.  The AAPCS bool return is already 0/1 (gcc
 * makes the same assumption), so the defensive re-normalization the frontend
 * emits on `bool c = f(...)` is an identity.  The CMP stays; orphan-cmp
 * elimination removes it once no flag consumer is left. */
OPT_GEN_FLAT(bool_call_norm, TCCIR_OP_CMP)
{
  MATCH();
  BIND(src1);
  BIND(src2);

  if (!irop_is_plain_imm(src2) || irop_get_imm64_ex(ir, src2) != 0)
    return 0;
  int32_t tvr = irop_get_vreg(src1);
  if (tvr < 0 || src1.is_lval || irop_get_btype(src1) == IROP_BTYPE_INT64)
    return 0;

  /* previous non-NOP defines src1 via a FUNCCALLVAL of a _Bool function */
  int ci = i - 1;
  while (ci >= 0 && ir->compact_instructions[ci].op == TCCIR_OP_NOP)
    ci--;
  if (ci < 0)
    return 0;
  {
    IRQuadCompact *call_q = &ir->compact_instructions[ci];
    Sym *callee;
    IROperand call_dest;
    if (call_q->op != TCCIR_OP_FUNCCALLVAL)
      return 0;
    call_dest = tcc_ir_op_get_dest(ir, call_q);
    if (irop_get_vreg(call_dest) != tvr)
      return 0;
    callee = irop_get_sym_ex(ir, tcc_ir_op_get_src1(ir, call_q));
    if (!callee || (callee->type.t & VT_BTYPE) != VT_FUNC || !callee->type.ref)
      return 0;
    if ((callee->type.ref->type.t & VT_BTYPE) != VT_BOOL)
      return 0;
  }

  /* next non-NOP must be the normalizing SETIF(!=) */
  {
    int si = ir_skip_nops_forward(ir, i + 1, ir->next_instruction_index);
    IRQuadCompact *setif_q;
    if (si >= ir->next_instruction_index)
      return 0;
    setif_q = &ir->compact_instructions[si];
    if (setif_q->op != TCCIR_OP_SETIF || setif_q->is_jump_target)
      return 0;
    if ((int)irop_get_imm64_ex(ir, tcc_ir_op_get_src1(ir, setif_q)) != TOK_NE)
      return 0;
    setif_q->op = TCCIR_OP_ASSIGN;
    tcc_ir_set_src1(ir, si, src1);
    tcc_ir_set_src2(ir, si, IROP_NONE);
  }
  return 1;
}

const IROptGen branch_gens[] = {
    {TCCIR_OP_CMP, opt_dsl_dispatch_bool_call_norm_flat, "bool_call_norm", 0},
    {TCCIR_OP_XOR, opt_dsl_dispatch_setif_xor_invert_flat, "setif_xor_invert", 0},
    {TCCIR_OP_CMP, opt_dsl_dispatch_setif_branch_fuse_flat, "setif_branch_fuse", 0},
    {TCCIR_OP_CMP, opt_dsl_dispatch_setif_branch_remat_flat, "setif_branch_remat", 0},
    {TCCIR_OP_CMP, opt_dsl_dispatch_branch_fold_cmp_flat, "branch_fold_cmp", 0},
    {TCCIR_OP_TEST_ZERO, opt_dsl_dispatch_branch_fold_test_zero_flat, "branch_fold_test_zero", 0},
};

const int branch_gens_count = sizeof(branch_gens) / sizeof(branch_gens[0]);

/* is_jump_target is not re-derived yet: a switch table's and a label's targets
 * are unmarked, and a NOP-ed join may have lost its mark. */
static void setif_mark_targets(TCCIRState *ir)
{
  const int n = ir->next_instruction_index;
  /* only a computed goto or an asm goto enters at a label no jump names */
  int by_label = ir->func_has_asm_goto;
  for (int i = 0; i < n; i++)
  {
    const IRQuadCompact *q = &ir->compact_instructions[i];
    by_label |= q->op == TCCIR_OP_IJUMP;
    if (q->op != TCCIR_OP_JUMP && q->op != TCCIR_OP_JUMPIF)
      continue;
    const int t = (int)tcc_ir_op_dest_imm(ir, q);
    if (t >= 0 && t < n)
      ir->compact_instructions[t].is_jump_target = 1;
  }
  for (int i = 0; i < ir->num_switch_tables; i++)
  {
    const TCCIRSwitchTable *t = &ir->switch_tables[i];
    if (t->default_target >= 0 && t->default_target < n)
      ir->compact_instructions[t->default_target].is_jump_target = 1;
    for (int k = 0; t->targets && k < t->num_entries; k++)
      if (t->targets[k] >= 0 && t->targets[k] < n)
        ir->compact_instructions[t->targets[k]].is_jump_target = 1;
  }
  if (!by_label)
    return;
  tcc_ir_label_sync(ir);
  for (int k = 0; k < ir->label_count; k++)
  {
    const int at = ir->label_pos[IR_LABEL_WORDS * k + 1];
    if (at >= 0 && at < n)
      ir->compact_instructions[at].is_jump_target = 1;
  }
}

/* Index of a VAR or TEMP in one array covering both, or -1. */
static int paired_index(const TCCIRState *ir, int32_t vr)
{
  if (vr < 0)
    return -1;
  const int pos = TCCIR_DECODE_VREG_POSITION(vr);
  if (TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_VAR)
    return pos < ir->next_local_variable ? pos : -1;
  if (TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_TEMP)
    return pos < ir->next_temporary_variable ? ir->next_local_variable + pos : -1;
  return -1;
}

/* Previous non-NOP instruction, or -1 when there is none or a jump lands
 * on or between them. */
static int paired_prev(const TCCIRState *ir, int i)
{
  if (ir->compact_instructions[i].is_jump_target)
    return -1;
  for (int p = i - 1; p >= 0; p--)
  {
    const IRQuadCompact *q = &ir->compact_instructions[p];
    if (q->op != TCCIR_OP_NOP)
      return p;
    if (q->is_jump_target)
      return -1;
  }
  return -1;
}

/* Whether operand `k` of instruction `u` is a zero test of `vr` (TEST_ZERO,
 * or CMP against #0) right after an instruction defining `vr`. */
static int paired_zero_test(const TCCIRState *ir, int u, int k, IROperand op, int32_t vr)
{
  const IRQuadCompact *q = &ir->compact_instructions[u];
  if (k != 1 || irop_get_vreg(op) != vr || !irop_dest_defines_vreg(op) || irop_get_btype(op) == IROP_BTYPE_INT64)
    return 0;
  if (q->op == TCCIR_OP_CMP)
  {
    IROperand s2 = tcc_ir_op_get_src2(ir, q);
    if (!irop_is_plain_imm(s2) || irop_get_imm64_ex(ir, s2) != 0)
      return 0;
  }
  else if (q->op != TCCIR_OP_TEST_ZERO)
    return 0;
  const int p = paired_prev(ir, u);
  if (p < 0 || !irop_config[ir->compact_instructions[p].op].has_dest)
    return 0;
  IROperand d = tcc_ir_op_get_dest(ir, &ir->compact_instructions[p]);
  return irop_get_vreg(d) == vr && irop_dest_defines_vreg(d);
}

/* One `bool t;` for every check of a function, as the Zig C backend writes
 * them, is read by each check's own zero test right after the SETIF that sets
 * it: `CMP a,b; t <- SETIF; TEST_ZERO t; JUMPIF`.  setif_branch_fuse wants the
 * SETIF result read once in the whole function.  Enough is that every read of
 * t is a zero test right after an instruction defining t (no jump landing in
 * between): each definition then reaches its own test alone.  Fusing a
 * quartet removes one definition with its read, so what the table records
 * holds to the end of the pass. */
static int setif_paired_fuse(TCCIRState *ir)
{
  const int n = ir->next_instruction_index;
  const int nv = ir->next_local_variable, nt = ir->next_temporary_variable;
  uint8_t *unpaired = tcc_mallocz((size_t)(nv + nt + 1));
  setif_mark_targets(ir);
  for (int u = 0; u < n; u++)
  {
    const IRQuadCompact *q = &ir->compact_instructions[u];
    if (q->op == TCCIR_OP_NOP)
      continue;
    if (irop_config[q->op].has_dest)
    {
      IROperand d = tcc_ir_op_get_dest(ir, q);
      const int di = paired_index(ir, irop_get_vreg(d));
      if (di >= 0 && !irop_dest_defines_vreg(d))
        unpaired[di] = 1; /* written through: its value is an address */
    }
    for (int k = 1; k <= 3; k++)
    {
      if ((k == 1 && !irop_config[q->op].has_src1) || (k == 2 && !irop_config[q->op].has_src2) ||
          (k == 3 && q->op != TCCIR_OP_MLA))
        continue;
      IROperand op = k == 1 ? tcc_ir_op_get_src1(ir, q) : k == 2 ? tcc_ir_op_get_src2(ir, q)
                                                                 : tcc_ir_op_get_accum(ir, q);
      const int32_t vr = irop_get_vreg(op);
      const int idx = paired_index(ir, vr);
      if (idx >= 0 && !paired_zero_test(ir, u, k, op, vr))
        unpaired[idx] = 1;
    }
  }

  int changes = 0;
  for (int i = 0; i < n; i++)
  {
    if (ir->compact_instructions[i].op != TCCIR_OP_CMP)
      continue;
    const int si = ir_skip_nops_forward(ir, i + 1, n);
    const int ti = si < n ? ir_skip_nops_forward(ir, si + 1, n) : n;
    const int ji = ti < n ? ir_skip_nops_forward(ir, ti + 1, n) : n;
    if (ji >= n)
      continue;
    IRQuadCompact *setif_q = &ir->compact_instructions[si];
    IRQuadCompact *test_q = &ir->compact_instructions[ti];
    IRQuadCompact *jump_q = &ir->compact_instructions[ji];
    if (setif_q->op != TCCIR_OP_SETIF || jump_q->op != TCCIR_OP_JUMPIF || setif_q->is_jump_target ||
        jump_q->is_jump_target || paired_prev(ir, ji) != ti)
      continue;
    IROperand sd = tcc_ir_op_get_dest(ir, setif_q);
    const int32_t vr = irop_get_vreg(sd);
    const int idx = paired_index(ir, vr);
    if (idx < 0 || unpaired[idx] || !irop_dest_defines_vreg(sd))
      continue;
    /* The test must be this SETIF's own. */
    if (!paired_zero_test(ir, ti, 1, tcc_ir_op_get_src1(ir, test_q), vr) || paired_prev(ir, ti) != si)
      continue;
    IRLiveInterval *li = tcc_ir_get_live_interval(ir, vr);
    if (!li || li->addrtaken || li->is_volatile)
      continue;

    IROperand jump_src1 = tcc_ir_op_get_src1(ir, jump_q);
    const int setif_tok = (int)irop_get_imm64_ex(ir, tcc_ir_op_get_src1(ir, setif_q));
    const int jump_tok = (int)irop_get_imm64_ex(ir, jump_src1);
    int new_tok;
    if (jump_tok == 0x94)
      new_tok = invert_cond_token(setif_tok);
    else if (jump_tok == 0x95)
      new_tok = setif_tok;
    else
      continue;
    if (new_tok < 0)
      continue;
    tcc_ir_set_src1(ir, ji, irop_make_imm32(-1, new_tok, irop_get_btype(jump_src1)));
    setif_q->op = TCCIR_OP_NOP;
    test_q->op = TCCIR_OP_NOP;
    changes++;
  }
  tcc_free(unpaired);
  return changes;
}

/* An instruction that may sit between the SETIF and its zero test without
 * disturbing the quartet: no flags of its own, no control flow, no calls,
 * no asm.  The backend keeps such a window flag-free on its own — after a
 * CMP it marks the flags live until the next branch and picks encodings
 * that leave them alone (codegen_flags_live / flags_safe()) — so a STORE
 * of an unrelated value or a plain copy between the SETIF and its test
 * costs the branch nothing.  This is the shape the Zig C backend's struct
 * copies leave everywhere: `t14 = (*t1)` bounds-check quartets carry the
 * copy's STOREs between the SETIF and the TEST_ZERO. */
static int setif_window_op_ok(TCCIRState *ir, const IRQuadCompact *q)
{
  if (q->is_jump_target)
    return 0;
  TccIrOp op = q->op;
  /* BLOCK_COPY lowers to a helper call that clobbers the flags; SWITCH_LOAD
   * only ever feeds a SWITCH_TABLE dispatch. */
  if (op == TCCIR_OP_BLOCK_COPY || op == TCCIR_OP_SWITCH_LOAD)
    return 0;
  /* A 64-bit ADD/SUB cannot be emitted without the flags: thumb_emit_data_processing_mop64
   * lowers it to ADDS/ADC or SUBS/SBC so the carry reaches the high word.  The
   * opcode carries no IR_HZ_FLAGS_SET (a 32-bit ADD is flag-safe through
   * flags_safe()), so the hazard bits do not see it and the window gate must. */
  if (op == TCCIR_OP_ADD || op == TCCIR_OP_SUB)
  {
    if (irop_get_btype(tcc_ir_op_get_dest(ir, q)) == IROP_BTYPE_INT64 ||
        irop_get_btype(tcc_ir_op_get_src1(ir, q)) == IROP_BTYPE_INT64 ||
        irop_get_btype(tcc_ir_op_get_src2(ir, q)) == IROP_BTYPE_INT64)
      return 0;
  }
  if (ir_op_has(op, IR_HZ_FLAGS_SET) || ir_op_has(op, IR_HZ_FLAGS_READ) ||
      ir_op_has(op, IR_HZ_BRANCH) || ir_op_has(op, IR_HZ_RETURN) ||
      ir_op_has(op, IR_HZ_CALL) || ir_op_has(op, IR_HZ_CALL_PARAM) ||
      ir_op_has(op, IR_HZ_CALL_SEQ) || ir_op_has(op, IR_HZ_ASM) ||
      ir_op_has(op, IR_HZ_VLA) || ir_op_has(op, IR_HZ_NONLOCAL) ||
      ir_op_has(op, IR_HZ_CHAIN) || ir_op_has(op, IR_HZ_TRAP) ||
      ir_op_has(op, IR_HZ_UPDATES_SRC) || ir_op_has(op, IR_HZ_HINT))
    return 0;
  return 1;
}

/* `CMP; SETIF; <window + single-use bool copies>; TEST_ZERO; JUMPIF` ->
 * `CMP; <window>; JUMPIF` — setif_paired_fuse with the adjacency relaxed.
 * Two residues of the Zig C backend's output need that: phi resolution
 * leaves copy chains behind the SETIF (`T1710 <- SETIF; T1711 <- T1710;
 * T1245 <- T1711; TEST_ZERO T1245`), and the struct copies interleaved
 * with bounds checks put STOREs between the SETIF and its test.  Every
 * carrier (the SETIF result and each copy) must be touched as a value
 * exactly once — by the next link or the test — and nothing may branch
 * into the window, or the branch would read flags somebody else left.
 * Per-vreg mention counts are taken once up front: fusing only NOPs
 * instructions, so the counts stay at or above the truth and later
 * candidates err on the side of declining. */
typedef struct {
  /* uint32_t, not narrower: the fuse below accepts a carrier only when it is
   * read exactly once, and a counter that wraps would read back as one — a
   * uint8_t counts 257 reads of a carrier as 1 and lets the SETIF that is
   * its only definition be NOPed while 256 reads remain. */
  uint32_t *touches; /* src-slot mentions (any operand form) */
  uint16_t *plain_defs; /* dests that define the vreg as a value */
  uint16_t *bad_defs; /* dests naming the vreg in any other form (write-through, ...) */
} SetifWindowCounts;

static void setif_window_count(TCCIRState *ir, SetifWindowCounts *c)
{
  const int n = ir->next_instruction_index;
  const int nv = ir->next_local_variable + ir->next_temporary_variable + 1;
  c->touches = tcc_mallocz(nv * sizeof(uint32_t));
  c->plain_defs = tcc_mallocz(nv * sizeof(uint16_t));
  c->bad_defs = tcc_mallocz(nv * sizeof(uint16_t));
  for (int u = 0; u < n; u++)
  {
    IRQuadCompact *q = &ir->compact_instructions[u];
    if (q->op == TCCIR_OP_NOP)
      continue;
    if (irop_config[q->op].has_dest)
    {
      IROperand d = tcc_ir_op_get_dest(ir, q);
      int di = paired_index(ir, irop_get_vreg(d));
      if (di >= 0)
      {
        if (irop_dest_defines_vreg(d))
          c->plain_defs[di]++;
        else
          c->bad_defs[di]++;
      }
    }
    for (int s = 1; s <= 2; s++)
    {
      if ((s == 1 && !irop_config[q->op].has_src1) || (s == 2 && !irop_config[q->op].has_src2))
        continue;
      IROperand o = s == 1 ? tcc_ir_op_get_src1(ir, q) : tcc_ir_op_get_src2(ir, q);
      int oi = paired_index(ir, irop_get_vreg(o));
      if (oi >= 0)
        c->touches[oi]++;
    }
    if (ir_op_has(q->op, IROP_A_SLOT3) && q->operand_base + 3 < (uint32_t)ir->iroperand_pool_count)
    {
      int oi = paired_index(ir, irop_get_vreg(ir->iroperand_pool[q->operand_base + 3]));
      if (oi >= 0)
        c->touches[oi]++;
    }
  }
}

static void setif_window_count_free(SetifWindowCounts *c)
{
  tcc_free(c->touches);
  tcc_free(c->plain_defs);
  tcc_free(c->bad_defs);
}

static int setif_window_condition(TCCIRState *ir, const IRQuadCompact *q)
{
  if (q->op == TCCIR_OP_SETIF)
    return (int)tcc_ir_op_src1_imm(ir, q);
  if (q->op != TCCIR_OP_SELECT)
    return -1;
  IROperand yes = tcc_ir_op_get_src1(ir, q), no = tcc_ir_op_get_src2(ir, q);
  if (!irop_is_plain_imm(yes) || !irop_is_plain_imm(no))
    return -1;
  int64_t y = irop_get_imm64_ex(ir, yes), n = irop_get_imm64_ex(ir, no);
  int cond = (int)tcc_ir_op_cond_imm(ir, q);
  if (y == 1 && n == 0)
    return cond;
  if (y == 0 && n == 1)
    return invert_cond_token(cond);
  return -1;
}

static int setif_window_fuse(TCCIRState *ir)
{
  const int n = ir->next_instruction_index;
  int changes = 0;
  SetifWindowCounts cnt = {NULL, NULL, NULL};
  int counts_ready = 0;
  setif_mark_targets(ir);
  for (int i = 0; i + 1 < n; i++)
  {
    if (ir->compact_instructions[i].op != TCCIR_OP_CMP)
      continue;
    int si = ir_skip_nops_forward(ir, i + 1, n);
    if (si >= n)
      continue;
    /* A jump may land on the CMP itself (it re-runs), never inside. */
    for (int k = i + 1; k <= si; k++)
      if (ir->compact_instructions[k].is_jump_target)
        si = n;
    if (si >= n)
      continue;
    IRQuadCompact *setif_q = &ir->compact_instructions[si];
    int setif_tok = setif_window_condition(ir, setif_q);
    if (setif_tok < 0)
      continue;
    IROperand sd = tcc_ir_op_get_dest(ir, setif_q);
    if (!irop_dest_defines_vreg(sd) || irop_get_vreg(sd) < 0 ||
        irop_get_btype(sd) == IROP_BTYPE_INT64)
      continue;
    int32_t vrs[9];
    int links[8], nlinks = 0, ti = -1, seen = 0;
    vrs[0] = irop_get_vreg(sd);
    int ok = 1;
    for (int k = si + 1; k < n; k++)
    {
      IRQuadCompact *q = &ir->compact_instructions[k];
      if (q->is_jump_target)
        break;
      if (q->op == TCCIR_OP_NOP)
        continue;
      /* The windows that occur are a handful of instructions; a cap keeps a
       * SETIF whose test never comes from walking the whole function. */
      if (++seen > 32)
        break;
      if (q->op == TCCIR_OP_TEST_ZERO || q->op == TCCIR_OP_CMP)
      {
        IROperand s1 = tcc_ir_op_get_src1(ir, q);
        if (q->op == TCCIR_OP_CMP)
        {
          IROperand s2 = tcc_ir_op_get_src2(ir, q);
          if (!irop_is_plain_imm(s2) || irop_get_imm64_ex(ir, s2) != 0)
            break;
        }
        if (irop_get_vreg(s1) != vrs[nlinks] || s1.is_lval || irop_is_llocal(s1) ||
            irop_get_btype(s1) == IROP_BTYPE_INT64)
          break;
        ti = k;
        break;
      }
      if (q->op == TCCIR_OP_ASSIGN && nlinks < 8)
      {
        IROperand s1 = tcc_ir_op_get_src1(ir, q);
        IROperand d = tcc_ir_op_get_dest(ir, q);
        if (irop_get_vreg(s1) == vrs[nlinks] && !s1.is_lval && !irop_is_llocal(s1) &&
            irop_get_btype(s1) != IROP_BTYPE_INT64 && irop_dest_defines_vreg(d) &&
            irop_get_vreg(d) >= 0 && irop_get_vreg(d) != vrs[nlinks] &&
            irop_get_btype(d) != IROP_BTYPE_INT64)
        {
          links[nlinks] = k;
          vrs[++nlinks] = irop_get_vreg(d);
          continue;
        }
      }
      /* A window instruction that defines a carrier (a dead store into the
       * link's vreg between the link and the test) would change what the
       * test reads; the mention counts cannot see where a definition sits. */
      if (irop_config[q->op].has_dest)
      {
        int32_t d = irop_get_vreg(tcc_ir_op_get_dest(ir, q));
        for (int v = 0; v <= nlinks; v++)
          if (d == vrs[v])
            ok = 0;
      }
      if (!ok || !setif_window_op_ok(ir, q))
        break;
    }
    if (!ok || ti < 0)
      continue;
    int ji = ir_skip_nops_forward(ir, ti + 1, n);
    if (ji >= n)
      continue;
    for (int k = ti + 1; k <= ji; k++)
      if (ir->compact_instructions[k].is_jump_target)
        ji = n;
    if (ji >= n)
      continue;
    IRQuadCompact *jump_q = &ir->compact_instructions[ji];
    if (jump_q->op != TCCIR_OP_JUMPIF)
      continue;

    /* Only now, with a walked candidate in hand, pay for the mention counts:
     * most pipeline rounds find no candidate and cost nothing. */
    if (!counts_ready)
    {
      setif_window_count(ir, &cnt);
      counts_ready = 1;
    }

    for (int v = 0; v <= nlinks && ok; v++)
    {
      /* Soft probe: hand-built unit-test IR has no interval arrays, and the
       * candidate must simply decline there (like a write-through carrier). */
      IRLiveInterval *li = tcc_ir_try_get_live_interval(ir, vrs[v]);
      int ci = paired_index(ir, vrs[v]);
      if (!li || li->addrtaken || li->is_volatile || ci < 0)
        ok = 0;
      /* Exactly the one witnessed value read; no write through its address.
       * The SETIF result is defined exactly once; a link may carry other
       * plain definitions (a phi merge wrote a constant into the same vreg)
       * that no path can carry into this test: those sit outside the
       * window — before the SETIF (overridden on the way) or after the
       * test — because nothing defining a carrier may sit inside. */
      else if (cnt.touches[ci] != 1 || cnt.bad_defs[ci] != 0 ||
               (v == 0 ? cnt.plain_defs[ci] != 1 : cnt.plain_defs[ci] < 1))
        ok = 0;
    }
    if (!ok)
      continue;

    IROperand jump_src1 = tcc_ir_op_get_src1(ir, jump_q);
    if (!irop_is_immediate(jump_src1))
      continue;
    const int jump_tok = (int)irop_get_imm64_ex(ir, jump_src1);
    int new_tok;
    if (jump_tok == 0x94)
      new_tok = invert_cond_token(setif_tok);
    else if (jump_tok == 0x95)
      new_tok = setif_tok;
    else
      continue;
    if (new_tok < 0)
      continue;
    /* The backend's 64-bit EQ/NE compare looks for its consumer right behind
     * it, past copies only. */
    if ((new_tok == TOK_EQ || new_tok == TOK_NE) &&
        irop_get_btype(tcc_ir_op_get_src1(ir, &ir->compact_instructions[i])) == IROP_BTYPE_INT64)
    {
      int other = 0;
      for (int k = si + 1; k < ti; k++)
      {
        const int op = ir->compact_instructions[k].op;
        other |= op != TCCIR_OP_NOP && op != TCCIR_OP_ASSIGN;
      }
      if (other)
        continue;
    }

    tcc_ir_set_src1(ir, ji, irop_make_imm32(-1, new_tok, irop_get_btype(jump_src1)));
    setif_q->op = TCCIR_OP_NOP;
    ir->compact_instructions[ti].op = TCCIR_OP_NOP;
    for (int c = 0; c < nlinks; c++)
      ir->compact_instructions[links[c]].op = TCCIR_OP_NOP;
    changes++;
  }
  if (counts_ready)
    setif_window_count_free(&cnt);
  return changes;
}

static int ir_branch_zero_return(TCCIRState *ir)
{
  const int n = ir->next_instruction_index;
  int changes = 0;
  if (ir_opt_fn_features(ir) & (IR_FN_IJUMP | IR_FN_SWITCH_TABLE | IR_FN_MAY_BRANCH))
    return 0;
  for (int i = 0; i < n; i++) {
    IRQuadCompact *test = &ir->compact_instructions[i];
    if (test->op != TCCIR_OP_CMP && test->op != TCCIR_OP_TEST_ZERO)
      continue;
    IROperand value = tcc_ir_op_get_src1(ir, test);
    int bt = irop_get_btype(value);
    if (!irop_is_vreg_value(value) || (bt != IROP_BTYPE_INT32 && bt != IROP_BTYPE_INT8 && bt != IROP_BTYPE_INT16))
      continue;
    int si = paired_prev(ir, i);
    if (si < 0 || setif_window_condition(ir, &ir->compact_instructions[si]) < 0 ||
        irop_get_vreg(tcc_ir_op_get_dest(ir, &ir->compact_instructions[si])) != irop_get_vreg(value))
      continue;
    IRLiveInterval *li = tcc_ir_try_get_live_interval(ir, irop_get_vreg(value));
    if (!li || li->addrtaken || li->is_volatile)
      continue;
    if (test->op == TCCIR_OP_CMP) {
      IROperand zero = tcc_ir_op_get_src2(ir, test);
      if (!irop_is_plain_imm(zero) || irop_get_imm64_ex(ir, zero) != 0)
        continue;
    }
    int ji = ir_skip_nops_forward(ir, i + 1, n);
    if (ji >= n || paired_prev(ir, ji) != i || ir->compact_instructions[ji].op != TCCIR_OP_JUMPIF)
      continue;
    int cond = tcc_ir_op_src1_imm(ir, &ir->compact_instructions[ji]);
    if (cond != TOK_EQ && cond != TOK_NE)
      continue;
    int entry = cond == TOK_EQ ? tcc_ir_op_dest_imm32(ir, &ir->compact_instructions[ji]) : ji + 1;
    if (entry < 0 || entry >= n)
      continue;
    int ri = ir_skip_nops_forward(ir, entry, n);
    if (ri >= n || ir->compact_instructions[ri].op != TCCIR_OP_RETURNVALUE)
      continue;
    IROperand ret = tcc_ir_op_get_src1(ir, &ir->compact_instructions[ri]);
    if (!irop_is_vreg_value(ret) || irop_get_vreg(ret) != irop_get_vreg(value) ||
        irop_get_btype(ret) != irop_get_btype(value))
      continue;
    int prev = ri - 1;
    while (prev >= 0 && ir->compact_instructions[prev].op == TCCIR_OP_NOP)
      prev--;
    if (cond == TOK_EQ && (prev < 0 ||
        (ir->compact_instructions[prev].op != TCCIR_OP_JUMP &&
         ir->compact_instructions[prev].op != TCCIR_OP_RETURNVALUE &&
         ir->compact_instructions[prev].op != TCCIR_OP_RETURNVOID)))
      continue;
    int exclusive = 1;
    for (int k = 0; k < n && exclusive; k++) {
      IRQuadCompact *q = &ir->compact_instructions[k];
      if (q->op != TCCIR_OP_JUMP && q->op != TCCIR_OP_JUMPIF)
        continue;
      int target = tcc_ir_op_dest_imm32(ir, q);
      if (target >= 0 && target < n && ir_skip_nops_forward(ir, target, n) == ri &&
          (cond != TOK_EQ || k != ji))
        exclusive = 0;
    }
    if (!exclusive)
      continue;
    tcc_ir_set_src1(ir, ri, irop_make_imm32(-1, 0, irop_get_btype(ret)));
    changes++;
  }
  return changes;
}

int tcc_ir_opt_setif_branch_fuse(TCCIRState *ir)
{
  if (ir->next_instruction_index < 4)
    return 0;
  IROptCtx ctx;
  tcc_ir_opt_ctx_init(&ctx, ir);
  int changes = ir_branch_zero_return(ir);
  changes += tcc_ir_opt_run_gens(&ctx, branch_gens, branch_gens_count);
  tcc_ir_opt_ctx_free(&ctx);
  changes += setif_paired_fuse(ir);
  changes += setif_window_fuse(ir);
  return changes;
}
