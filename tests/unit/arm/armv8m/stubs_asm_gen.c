/*
 *  stubs_asm_gen.c - code generator and frontend entry points arm-thumb-asm.c,
 *  tccasm.c and ir/codegen.c reference, for the main UT binary only (the
 *  backend binary links the real ones)
 */

#define USING_GLOBALS
#include "tcc.h"
#include "arm-thumb-gen.h"

#include <stdlib.h>

/* From arm-thumb-gen.c, -mem.c and -emit.c -- what arm-thumb-asm.c's
 * asm_gen_code calls for a bit-field or stack operand of an asm statement.
 * test_arm_thumb_asm.c includes that file but compiles no asm statement, so
 * reaching one of these is a broken test. */
int scratch_push_sp_bias(void)
{
  abort();
}

ScratchRegAlloc get_scratch_reg_with_save(uint32_t exclude_regs)
{
  (void)exclude_regs;
  abort();
}

void restore_scratch_reg(ScratchRegAlloc *alloc)
{
  (void)alloc;
  abort();
}

void load_from_base(int r, int r1, int irop_btype, int is_unsigned, int fc, int sign, uint32_t base)
{
  (void)r; (void)r1; (void)irop_btype; (void)is_unsigned; (void)fc; (void)sign; (void)base;
  abort();
}

void th_store32_imm_or_reg_ex(int src_reg, uint32_t base_reg, int abs_off, int sign, uint32_t extra_exclude)
{
  (void)src_reg; (void)base_reg; (void)abs_off; (void)sign; (void)extra_exclude;
  abort();
}

void th_store16_imm_or_reg(int src_reg, uint32_t base_reg, int abs_off, int sign)
{
  (void)src_reg; (void)base_reg; (void)abs_off; (void)sign;
  abort();
}

void th_store8_imm_or_reg(int src_reg, uint32_t base_reg, int abs_off, int sign)
{
  (void)src_reg; (void)base_reg; (void)abs_off; (void)sign;
  abort();
}

bool thumb_is_hw_reg(int reg)
{
  return reg >= 0 && reg <= 15;
}

/* tccgen's vpushi and gen_op: ir/codegen.c's test of a floating condition;
 * tccpp.c's tok_ident and tccelf_output.c's split_align_note: tccasm.c. */
int tok_ident;

void vpushi(int v)
{
  (void)v;
  abort();
}

void gen_op(int op)
{
  (void)op;
  abort();
}

void split_align_note(struct TCCState *s1, unsigned start, unsigned align)
{
  (void)s1; (void)start; (void)align;
}
