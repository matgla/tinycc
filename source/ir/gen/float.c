/*
 *  TCC IR - Floating Point Generation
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

/* Is SV an expression temporary that an FMUL just computed?  A temporary
 * lives only inside the expression that made it -- a value given a name, or
 * cast, or passed through an assignment, is another vreg -- so an add reading
 * one adds a product of its own expression: C 6.5p8 lets the two contract
 * into one fused multiply-add.  The FMUL is near: look back a few quads. */
static int ir_gen_is_product_temp(TCCIRState *ir, const SValue *sv)
{
  if ((sv->r & (VT_LVAL | VT_VALMASK)) != 0 || sv->vr < 0 || (sv->type.t & VT_COMPLEX) ||
      TCCIR_DECODE_VREG_TYPE(sv->vr) != TCCIR_VREG_TYPE_TEMP)
    return 0;
  int lo = ir->next_instruction_index - 32;
  for (int i = ir->next_instruction_index - 1; i >= 0 && i >= lo; i--)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (!irop_config[q->op].has_dest || !tcc_ir_op_dest_has_vreg(ir, q) || tcc_ir_op_dest_vreg(ir, q) != sv->vr)
      continue;
    return q->op == TCCIR_OP_FMUL;
  }
  return 0;
}

/* FP operations */
void tcc_ir_gen_fadd(TCCIRState *ir)
{
  tcc_ir_gen_f(ir, '+');
}
void tcc_ir_gen_fsub(TCCIRState *ir)
{
  tcc_ir_gen_f(ir, '-');
}
void tcc_ir_gen_fmul(TCCIRState *ir)
{
  tcc_ir_gen_f(ir, '*');
}

void tcc_ir_gen_f(TCCIRState *ir, int op)
{
  TccIrOp ir_op;
  SValue dest;
  int is_double;

  /* Determine the IR operation based on token */
  switch (op)
  {
  case '+':
    ir_op = TCCIR_OP_FADD;
    break;
  case '-':
    ir_op = TCCIR_OP_FSUB;
    break;
  case '*':
    ir_op = TCCIR_OP_FMUL;
    break;
  case '/':
    ir_op = TCCIR_OP_FDIV;
    break;
  case 'n': /* negation */
    ir_op = TCCIR_OP_FNEG;
    break;
  case 'c': /* compare */
    ir_op = TCCIR_OP_FCMP;
    tcc_ir_put(ir, ir_op, &vtop[-1], &vtop[0], NULL);
    --vtop;
    vtop->r = VT_CMP;
    vtop->cmp_op = TOK_LT; /* default, will be fixed up later */
    vtop->jfalse = -1;     /* -1 = no chain */
    vtop->jtrue = -1;      /* -1 = no chain */
    vtop->vr = -1;         /* clear stale vreg so gv() materializes the CMP result */
    return;
  default:
    /* Conversions ('t'/'i'/'f') are NOT dispatched here: they are unary ops
     * whose destination type cannot be derived from the operand stack, so
     * tcc_ir_gen_cvt_ftof/itof/ftoi take it as an argument instead. */
    /* Comparison operations */
    if (op >= TOK_ULT && op <= TOK_GT)
    {
      ir_op = TCCIR_OP_FCMP;

      int cmp_op = op;

      /* An inline DCP compare uses a different flag convention entirely.
       * RCMP writes the relation straight into NZCV in the AEABI's own
       * encoding -- C set means "ordered and >=", Z set means equal, V set
       * means unordered -- which is read with *unsigned* conditions.  That is
       * not the signed three-way encoding __aeabi_cdcmple produces (flags as
       * if `cmp r,#0` on -1/0/1/2; see lib/fp/arm/rp2350/dcp_aeabi.S), so the
       * fix-up below has to be a different one:
       *
       *   a >  b  ->  RCMP(a, b), HI      (no swap: HI *is* ">")
       *   a >= b  ->  RCMP(a, b), HS
       *   a <  b  ->  RCMP(b, a), HI      (RCMP has no "<"; mirror instead)
       *   a <= b  ->  RCMP(b, a), HS
       *   a == b  ->  RCMP(a, b), EQ      (Z alone)
       *   a != b  ->  RCMP(a, b), NE
       *
       * Unordered falls out correctly everywhere: RCMP leaves C clear on
       * unordered, so all four relational tests are false and only NE is true.
       */
      /* Which operands count as "double" here has to be decided exactly the way
       * ir_put_soft_call_fpu_if_needed() decides it, or the two disagree and the
       * condition fix-up below is applied to the wrong flag convention.  That
       * gate is `tcc_is_64bit_operand(src1) || tcc_is_64bit_operand(src2)`, and
       * tcc_is_64bit_operand() accepts VT_LDOUBLE as well as VT_DOUBLE --
       * LDOUBLE_SIZE is 8 on ARM, so `long double` *is* a double here and the
       * backend emits an inline RCMP for it.  Testing VT_DOUBLE alone left
       * `long double` comparisons reading DCP flags with the signed soft-float
       * conditions; since RCMP's bit 31 is the DCP "engaged" flag rather than a
       * sign, `gt`/`ge`/`lt`/`le` there test nothing meaningful (gcc-torture
       * ieee/inf-2, ieee/inf-3: testl() aborted, test() and testf() passed). */
      const FloatingPointConfig *dcp_fpu = architecture_config.fpu;
      const int dcp_cmp = dcp_fpu && dcp_fpu->has_dcmp && dcp_fpu->double_impl == FP_DOUBLE_IMPL_DCP &&
                          (tcc_is_64bit_operand(&vtop[0]) || tcc_is_64bit_operand(&vtop[-1]));
      if (dcp_cmp)
      {
        switch (op)
        {
        case TOK_LT:
        case TOK_ULT:
          vswap();
          cmp_op = TOK_UGT;
          break;
        case TOK_LE:
        case TOK_ULE:
          vswap();
          cmp_op = TOK_UGE;
          break;
        case TOK_GT:
        case TOK_UGT:
          cmp_op = TOK_UGT;
          break;
        case TOK_GE:
        case TOK_UGE:
          cmp_op = TOK_UGE;
          break;
        default: /* EQ / NE read Z directly and need no fix-up */
          break;
        }
      }
      /* Soft-float path: __aeabi_cdcmple(a,b) / __aeabi_cfcmple(a,b) only set
       * correct CPSR flags for LE/LT/EQ/NE.  For GT/GE the NaN "unordered"
       * mapping makes the condition evaluate TRUE instead of FALSE, so swap
       * the operands and test the mirrored condition:
       *   a >  b  ->  cdcmple(b, a), test LT
       *   a >= b  ->  cdcmple(b, a), test LE
       */
      else if (op == TOK_GT || op == TOK_UGT)
      {
        vswap();
        cmp_op = (op == TOK_GT) ? TOK_LT : TOK_ULT;
      }
      else if (op == TOK_GE || op == TOK_UGE)
      {
        vswap();
        cmp_op = (op == TOK_GE) ? TOK_LE : TOK_ULE;
      }

      tcc_ir_put(ir, ir_op, &vtop[-1], &vtop[0], NULL);
      --vtop;
      vtop->r = VT_CMP;
      vtop->cmp_op = cmp_op;
      vtop->jfalse = -1; /* -1 = no chain */
      vtop->jtrue = -1;  /* -1 = no chain */
      vtop->vr = -1;     /* clear stale vreg so gv() materializes the CMP result */
      return;
    }
    tcc_error("tcc_ir_gen_f: unknown floating point operation: 0x%x", op);
    return;
  }

  /* Handle negation (unary) */
  if (ir_op == TCCIR_OP_FNEG)
  {
    svalue_init(&dest);
    dest.vr = tcc_ir_get_vreg_temp(ir);
    dest.r = 0;
    dest.type = vtop->type;
    /* Mark temp as float/double */
    is_double = (vtop->type.t & VT_BTYPE) == VT_DOUBLE || (vtop->type.t & VT_BTYPE) == VT_LDOUBLE;
    tcc_ir_set_float_type(ir, dest.vr, 1, is_double);
    tcc_ir_put(ir, ir_op, &vtop[0], NULL, &dest);
    vtop->vr = dest.vr;
    vtop->r = 0;
    return;
  }

  /* Check if this is a complex addition/subtraction operation */
  int is_complex_op = ((vtop[-1].type.t & VT_COMPLEX) || (vtop[0].type.t & VT_COMPLEX));

  if (is_complex_op &&
      (ir_op == TCCIR_OP_FADD || ir_op == TCCIR_OP_FSUB || ir_op == TCCIR_OP_FMUL || ir_op == TCCIR_OP_FDIV))
  {
    /* Phase 3: Complex addition/subtraction
     * For complex: (a+bi) + (c+di) = (a+c) + (b+d)i
     * We generate two FP operations and use a single vr to track the result.
     * The code generator (arm-thumb-gen.c) will recognize complex operands
     * and emit two soft-float library calls.
     */
    int base_type = vtop[-1].type.t & VT_BTYPE;

    /* Create destination SValue with complex type */
    svalue_init(&dest);
    dest.vr = tcc_ir_get_vreg_temp(ir);
    dest.r = 0;
    dest.type.t = (base_type | VT_COMPLEX);

    /* Mark as float type (not double) for register allocation */
    is_double = (base_type == VT_DOUBLE || base_type == VT_LDOUBLE);
    tcc_ir_set_float_type(ir, dest.vr, 1, is_double);
    /* Phase 3: Mark as complex type so register allocator allocates pairs */
    tcc_ir_vreg_type_set_complex(ir, dest.vr);

    /* Generate a single complex operation - the code generator will
     * recognize the complex type and emit two soft-float calls */
    tcc_ir_put(ir, ir_op, &vtop[-1], &vtop[0], &dest);

    vtop[-1].vr = dest.vr;
    vtop[-1].r = 0;
    vtop[-1].type.t = dest.type.t;
    --vtop;
    return;
  }

  /* Binary FP operations */
  const int contract = (ir_op == TCCIR_OP_FADD || ir_op == TCCIR_OP_FSUB) && tcc_state->fp_contract_on &&
                       (ir_gen_is_product_temp(ir, &vtop[-1]) || ir_gen_is_product_temp(ir, &vtop[0]));
  svalue_init(&dest);
  dest.vr = tcc_ir_get_vreg_temp(ir);
  dest.r = 0;
  dest.type = vtop[-1].type;
  /* Mark temp as float/double */
  is_double = (vtop[-1].type.t & VT_BTYPE) == VT_DOUBLE || (vtop[-1].type.t & VT_BTYPE) == VT_LDOUBLE;
  tcc_ir_set_float_type(ir, dest.vr, 1, is_double);
  tcc_ir_put(ir, ir_op, &vtop[-1], &vtop[0], &dest);
  if (contract && ir->next_instruction_index > 0 &&
      ir->compact_instructions[ir->next_instruction_index - 1].op == ir_op)
    tcc_ir_set_fp_contract(ir, ir->compact_instructions[ir->next_instruction_index - 1].orig_index);
  vtop[-1].vr = dest.vr;
  vtop[-1].r = 0;
  --vtop;
}

void tcc_ir_gen_fdiv(TCCIRState *ir)
{
  tcc_ir_gen_f(ir, '/');
}
void tcc_ir_gen_fneg(TCCIRState *ir)
{
  tcc_ir_gen_f(ir, 'n');
}
void tcc_ir_gen_fcmp(TCCIRState *ir)
{
  tcc_ir_gen_f(ir, 'c');
}

/* Conversions. The value to convert sits at vtop[0] with its SOURCE type
 * intact -- the one-value cast convention gen_cast()'s inline expansion uses
 * when it passes `vtop` as src1, and the one the backend's CVT lowering
 * relies on (src1.is_64bit/is_unsigned pick the helper, e.g. __aeabi_l2f vs
 * __aeabi_i2f). The destination type is the dst_type_t argument (VT_BTYPE
 * bits, plus VT_UNSIGNED for an unsigned ftoi dest), mirroring the non-IR
 * gen_cvt_itof(int t) & co signatures in tcc.h -- it cannot be derived from
 * the operand stack. The result replaces the value in place (unary contract,
 * like FNEG); the caller owns the vtop->type update, exactly as gen_cast
 * does after its own conversion puts. */
static void tcc_ir_gen_cvt(TCCIRState *ir, TccIrOp ir_op, int dst_type_t)
{
  SValue dest;

  svalue_init(&dest);
  dest.type.t = dst_type_t;
  dest.vr = tcc_ir_get_vreg_temp(ir);
  dest.r = 0;
  if (ir_op != TCCIR_OP_CVT_FTOI)
  {
    /* itof/ftof produce an FP dest; ftoi's int dest stays unmarked */
    int is_double = (dst_type_t & VT_BTYPE) == VT_DOUBLE || (dst_type_t & VT_BTYPE) == VT_LDOUBLE;
    tcc_ir_set_float_type(ir, dest.vr, 1, is_double);
  }
  tcc_ir_put(ir, ir_op, &vtop[0], NULL, &dest);
  vtop->vr = dest.vr;
  vtop->r = 0;
}

void tcc_ir_gen_cvt_ftof(TCCIRState *ir, int dst_type_t)
{
  tcc_ir_gen_cvt(ir, TCCIR_OP_CVT_FTOF, dst_type_t);
}
void tcc_ir_gen_cvt_itof(TCCIRState *ir, int dst_type_t)
{
  tcc_ir_gen_cvt(ir, TCCIR_OP_CVT_ITOF, dst_type_t);
}
void tcc_ir_gen_cvt_ftoi(TCCIRState *ir, int dst_type_t)
{
  tcc_ir_gen_cvt(ir, TCCIR_OP_CVT_FTOI, dst_type_t);
}
