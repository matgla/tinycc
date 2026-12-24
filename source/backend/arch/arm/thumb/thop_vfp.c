/*
 *  TCC - Tiny C Compiler
 *
 *  Copyright (c) 2026 Mateusz Stadnik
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

#include "thop_vfp.h"
#include "thumb.h"

/* ═══════════════════════════════════════════════════════════════════
 *  VFP custom emit helpers — handle D:Vd / N:Vn / M:Vm split encoding
 * ═══════════════════════════════════════════════════════════════════ */

static void vfp_pack_sp(uint32_t reg, uint32_t *D, uint32_t *V)
{
  *D = reg & 1;
  *V = (reg >> 1) & 0xf;
}

static void vfp_pack_dp(uint32_t reg, uint32_t *D, uint32_t *V)
{
  *D = (reg >> 4) & 1;
  *V = reg & 0xf;
}

/* 3-register arithmetic (vadd, vsub, vmul, vdiv) */
thumb_opcode vfp_arith3_emit(uint32_t base, const thop_args *a)
{
  uint32_t D, Vd, N, Vn, M, Vm;
  if (base & (1u << 8))
  {
    vfp_pack_dp(a->rd, &D, &Vd);
    vfp_pack_dp(a->rn, &N, &Vn);
    vfp_pack_dp(a->rm, &M, &Vm);
  }
  else
  {
    vfp_pack_sp(a->rd, &D, &Vd);
    vfp_pack_sp(a->rn, &N, &Vn);
    vfp_pack_sp(a->rm, &M, &Vm);
  }
  uint32_t op = base | (D << 22) | (Vn << 16) | (Vd << 12) | (N << 7) | (M << 5) | Vm;
  return (thumb_opcode){.size = 4, .opcode = op};
}

/* 2-register arithmetic / compare (vneg, vcmp, vcmpe) */
thumb_opcode vfp_arith2_emit(uint32_t base, const thop_args *a)
{
  uint32_t D, Vd, M, Vm;
  if (base & (1u << 8))
  {
    vfp_pack_dp(a->rd, &D, &Vd);
    vfp_pack_dp(a->rm, &M, &Vm);
  }
  else
  {
    vfp_pack_sp(a->rd, &D, &Vd);
    vfp_pack_sp(a->rm, &M, &Vm);
  }
  uint32_t op = base | (D << 22) | (Vd << 12) | (M << 5) | Vm;
  return (thumb_opcode){.size = 4, .opcode = op};
}

/* Register move (vmov_register) */
thumb_opcode vmov_reg_emit(uint32_t base, const thop_args *a)
{
  uint32_t D, Vd, M, Vm;
  if (base & (1u << 8))
  {
    vfp_pack_dp(a->rd, &D, &Vd);
    vfp_pack_dp(a->rm, &M, &Vm);
  }
  else
  {
    vfp_pack_sp(a->rd, &D, &Vd);
    vfp_pack_sp(a->rm, &M, &Vm);
  }
  uint32_t op = base | (D << 22) | (Vd << 12) | (M << 5) | Vm;
  return (thumb_opcode){.size = 4, .opcode = op};
}

/* Push / pop (vpush, vpop) */
thumb_opcode vfp_pushpop_emit(uint32_t base, const thop_args *a)
{
  uint32_t regs = a->imm;
  uint32_t is_doubleword = (base >> 8) & 1;

  int first_register = 0;
  int register_count = 0;
  for (int i = 0; i < 32; i++)
  {
    if (regs & (1u << i))
    {
      first_register = i;
      break;
    }
  }
  for (int i = 0; i < 32; i++)
  {
    if (regs & (1u << i))
      register_count++;
  }

  uint32_t D, Vd;
  if (is_doubleword)
  {
    D = (first_register >> 4) & 1;
    Vd = first_register & 0xf;
    register_count <<= 1;
  }
  else
  {
    D = first_register & 1;
    Vd = (first_register >> 1) & 0xf;
  }

  uint32_t op = base | (D << 22) | (Vd << 12) | (register_count & 0xff);
  return (thumb_opcode){.size = 4, .opcode = op};
}

/* VLDR / VSTR single-register load/store (SP coproc 1010 / DP coproc 1011).
 *   base carries the U=add bit set; a->imm2==0 selects a subtracted offset.
 *   a->imm is the pre-scaled imm8 (byte offset / 4), a->rn the GPR base. */
thumb_opcode vfp_ldst_emit(uint32_t base, const thop_args *a)
{
  uint32_t D, Vd;
  if (base & (1u << 8))
    vfp_pack_dp(a->rd, &D, &Vd);
  else
    vfp_pack_sp(a->rd, &D, &Vd);
  uint32_t op = base | (D << 22) | (a->rn << 16) | (Vd << 12) | (a->imm & 0xff);
  if (a->imm2 == 0)
    op &= ~(1u << 23);
  return (thumb_opcode){.size = 4, .opcode = op};
}

/* VMOV between GPR and single-precision VFP register */
thumb_opcode vmov_gp_sp_emit(uint32_t base, const thop_args *a)
{
  uint32_t Vn = (a->rn >> 1) & 0xf;
  uint32_t N = a->rn & 1;
  uint32_t op = base | (a->imm2 << 20) | (a->rd << 12) | (Vn << 16) | (N << 7);
  return (thumb_opcode){.size = 4, .opcode = op};
}

/* VMOV between two GPRs and double-precision VFP register */
thumb_opcode vmov_2gp_dp_emit(uint32_t base, const thop_args *a)
{
  uint32_t M = (a->rm >> 4) & 1;
  uint32_t Vm = a->rm & 0xf;
  uint32_t op = base | (a->imm2 << 20) | (a->rn << 16) | (a->rd << 12) | (M << 5) | Vm;
  return (thumb_opcode){.size = 4, .opcode = op};
}

/* VCVT float-to-double and double-to-float */
thumb_opcode vcvt_fd_emit(uint32_t base, const thop_args *a)
{
  uint32_t D = (a->rd >> 4) & 1;
  uint32_t Vd = a->rd & 0xf;
  uint32_t M = a->rm & 1;
  uint32_t Vm = (a->rm >> 1) & 0xf;
  uint32_t op = base | (D << 22) | (Vd << 12) | (M << 5) | Vm;
  return (thumb_opcode){.size = 4, .opcode = op};
}

thumb_opcode vcvt_df_emit(uint32_t base, const thop_args *a)
{
  uint32_t D = a->rd & 1;
  uint32_t Vd = (a->rd >> 1) & 0xf;
  uint32_t M = (a->rm >> 4) & 1;
  uint32_t Vm = a->rm & 0xf;
  uint32_t op = base | (D << 22) | (Vd << 12) | (M << 5) | Vm;
  return (thumb_opcode){.size = 4, .opcode = op};
}

/* VCVT between floating-point and integer */
thumb_opcode vcvt_fp_int_emit(uint32_t base, const thop_args *a)
{
  uint32_t sz = (base >> 8) & 1;
  uint32_t is_fp_to_int = (a->imm != 0);
  uint32_t op_bit = is_fp_to_int | a->imm2;
  uint32_t D, Vd, M, Vm;

  if (is_fp_to_int)
  { /* fp -> int: destination is always Sd */
    vfp_pack_sp(a->rd, &D, &Vd);
  }
  else
  { /* int -> fp: destination is Sd (sz=0) or Dd (sz=1) */
    if (sz == 0)
      vfp_pack_sp(a->rd, &D, &Vd);
    else
      vfp_pack_dp(a->rd, &D, &Vd);
  }

  if (is_fp_to_int && sz == 1)
  { /* fp -> int with double source */
    vfp_pack_dp(a->rm, &M, &Vm);
  }
  else
  { /* source is Sm in all other cases */
    vfp_pack_sp(a->rm, &M, &Vm);
  }

  uint32_t op = base | (D << 22) | (Vd << 12) | (a->imm << 16) | (op_bit << 7) | 0x40 | (M << 5) | Vm;
  return (thumb_opcode){.size = 4, .opcode = op};
}

/* VCVT half-precision <-> single (VCVTB/VCVTT): a binary16 value lives in the
 * low (puw=0) or top (puw=1, bit 7 = T) half of an S register. */
thumb_opcode vcvt_half_emit(uint32_t base, const thop_args *a)
{
  uint32_t D, Vd, M, Vm;
  vfp_pack_sp(a->rd, &D, &Vd);
  vfp_pack_sp(a->rm, &M, &Vm);
  uint32_t op = base | (D << 22) | (Vd << 12) | (a->puw ? (1u << 7) : 0u) | (M << 5) | Vm;
  return (thumb_opcode){.size = 4, .opcode = op};
}

/* VCVT fixed-point (F32 <-> S32/U32 with a binary-point shift): the encoding
 * has no room for a second register -- the one S register is both the source
 * and the destination -- and the 5-bit binary point is the split field
 * imm4:M (imm4 in bits 3-0, M in bit 5) with shift = 32 - UInt(imm4:M).
 * a->imm is the direction opcode (1010 f32.s32, 1011 f32.u32, 1110 s32.f32,
 * 1111 u32.f32), a->imm2 the shift, 1..32. */
thumb_opcode vcvt_fixed_emit(uint32_t base, const thop_args *a)
{
  uint32_t D, Vd;
  vfp_pack_sp(a->rd, &D, &Vd);
  uint32_t field = 32 - a->imm2;
  uint32_t op = base | (a->imm << 16) | (D << 22) | (Vd << 12) | ((field >> 1) & 0xf) | ((field & 1) << 5);
  return (thumb_opcode){.size = 4, .opcode = op};
}

/* ═══════════════════════════════════════════════════════════════════
 *  Shared shapes
 * ═══════════════════════════════════════════════════════════════════ */

/* ═══════════════════════════════════════════════════════════════════
 *  THOP tables
 * ═══════════════════════════════════════════════════════════════════ */

/* VADD.F32 / VADD.F64 */
TH_TABLE(TH_VADD_F_SP, "vadd.f32", {THOP_SHAPE_VFP_SP, 0xee300a00, THOP_CUSTOM_vfp_arith3_emit});
TH_TABLE(TH_VADD_F_DP, "vadd.f64", {THOP_SHAPE_VFP_DP, 0xee300b00, THOP_CUSTOM_vfp_arith3_emit});

/* VSUB.F32 / VSUB.F64 */
TH_TABLE(TH_VSUB_F_SP, "vsub.f32", {THOP_SHAPE_VFP_SP, 0xee300a40, THOP_CUSTOM_vfp_arith3_emit});
TH_TABLE(TH_VSUB_F_DP, "vsub.f64", {THOP_SHAPE_VFP_DP, 0xee300b40, THOP_CUSTOM_vfp_arith3_emit});

/* VMUL.F32 / VMUL.F64 */
TH_TABLE(TH_VMUL_F_SP, "vmul.f32", {THOP_SHAPE_VFP_SP, 0xee200a00, THOP_CUSTOM_vfp_arith3_emit});
TH_TABLE(TH_VMUL_F_DP, "vmul.f64", {THOP_SHAPE_VFP_DP, 0xee200b00, THOP_CUSTOM_vfp_arith3_emit});

/* VDIV.F32 / VDIV.F64 */
TH_TABLE(TH_VDIV_F_SP, "vdiv.f32", {THOP_SHAPE_VFP_SP, 0xee800a00, THOP_CUSTOM_vfp_arith3_emit});
TH_TABLE(TH_VDIV_F_DP, "vdiv.f64", {THOP_SHAPE_VFP_DP, 0xee800b00, THOP_CUSTOM_vfp_arith3_emit});

/* VMINNM.F32 / VMAXNM.F32 (FPv5, ARMv8-M FP): IEEE minNum/maxNum, a quiet NaN
 * operand loses to a number; unconditional (no IT) */
TH_TABLE(TH_VMINNM_F_SP, "vminnm.f32", {THOP_SHAPE_VFP_SP, 0xfe800a40, THOP_CUSTOM_vfp_arith3_emit});
TH_TABLE(TH_VMAXNM_F_SP, "vmaxnm.f32", {THOP_SHAPE_VFP_SP, 0xfe800a00, THOP_CUSTOM_vfp_arith3_emit});

/* VFMA / VFMS / VFNMS.F32 (VFPv4 and later): fused multiply-add, one
 * rounding, the destination is also the addend:
 *   vfma  sd += sn*sm ; vfms sd -= sn*sm ; vfnms sd = sn*sm - sd */
TH_TABLE(TH_VFMA_F_SP, "vfma.f32", {THOP_SHAPE_VFP_SP, 0xeea00a00, THOP_CUSTOM_vfp_arith3_emit});
TH_TABLE(TH_VFMS_F_SP, "vfms.f32", {THOP_SHAPE_VFP_SP, 0xeea00a40, THOP_CUSTOM_vfp_arith3_emit});
TH_TABLE(TH_VFNMS_F_SP, "vfnms.f32", {THOP_SHAPE_VFP_SP, 0xee900a00, THOP_CUSTOM_vfp_arith3_emit});

/* VNEG.F32 / VNEG.F64 */
TH_TABLE(TH_VNEG_F_SP, "vneg.f32", {THOP_SHAPE_VFP_SP, 0xeeb10a40, THOP_CUSTOM_vfp_arith2_emit});
TH_TABLE(TH_VNEG_F_DP, "vneg.f64", {THOP_SHAPE_VFP_DP, 0xeeb10b40, THOP_CUSTOM_vfp_arith2_emit});

/* VABS.F32 / VABS.F64 (VFPv5): the VMOV (register) / VNEG encoding with the
 * abs bit (bit 7) set -- vabs s14, s15 is eeb0 7ae7, vsqrt the same in the
 * vneg group (verified against arm-none-eabi-as -mcpu=cortex-m33). */
TH_TABLE(TH_VABS_F_SP, "vabs.f32", {THOP_SHAPE_VFP_SP, 0xeeb00ac0, THOP_CUSTOM_vfp_arith2_emit});
TH_TABLE(TH_VABS_F_DP, "vabs.f64", {THOP_SHAPE_VFP_DP, 0xeeb00bc0, THOP_CUSTOM_vfp_arith2_emit});

/* VSQRT.F32 / VSQRT.F64 (VFPv5): the VNEG encoding with the sqrt bit set. */
TH_TABLE(TH_VSQRT_F_SP, "vsqrt.f32", {THOP_SHAPE_VFP_SP, 0xeeb10ac0, THOP_CUSTOM_vfp_arith2_emit});
TH_TABLE(TH_VSQRT_F_DP, "vsqrt.f64", {THOP_SHAPE_VFP_DP, 0xeeb10bc0, THOP_CUSTOM_vfp_arith2_emit});

/* VCMP.F32 / VCMP.F64 */
TH_TABLE(TH_VCMP_F_SP, "vcmp.f32", {THOP_SHAPE_VFP_SP, 0xeeb40a40, THOP_CUSTOM_vfp_arith2_emit});
TH_TABLE(TH_VCMP_F_DP, "vcmp.f64", {THOP_SHAPE_VFP_DP, 0xeeb40b40, THOP_CUSTOM_vfp_arith2_emit});

/* VCMPE.F32 / VCMPE.F64: the signalling compare, VCMP with the E bit (bit 7
 * of the low halfword) set: a quiet NaN operand raises Invalid Operation. */
TH_TABLE(TH_VCMPE_F_SP, "vcmpe.f32", {THOP_SHAPE_VFP_SP, 0xeeb40ac0, THOP_CUSTOM_vfp_arith2_emit});
TH_TABLE(TH_VCMPE_F_DP, "vcmpe.f64", {THOP_SHAPE_VFP_DP, 0xeeb40bc0, THOP_CUSTOM_vfp_arith2_emit});

/* VCMP.F32 / VCMP.F64 with immediate zero ("vcmp.f32 s0, #0.0" / "#0"):
 * the same instruction with opcode2 = 0101 instead of 0100 (GNU as assembles
 * both spellings to eeb5 0a40). */
TH_TABLE(TH_VCMP_ZERO_F_SP, "vcmp.f32.#0", {THOP_SHAPE_VFP_SP, 0xeeb50a40, THOP_CUSTOM_vfp_arith2_emit});
TH_TABLE(TH_VCMP_ZERO_F_DP, "vcmp.f64.#0", {THOP_SHAPE_VFP_DP, 0xeeb50b40, THOP_CUSTOM_vfp_arith2_emit});

/* VPUSH SP / DP */
TH_TABLE(TH_VPUSH_SP, "vpush.f32", {THOP_SHAPE_VFP_SP, 0xed2d0a00, THOP_CUSTOM_vfp_pushpop_emit});
TH_TABLE(TH_VPUSH_DP, "vpush.f64", {THOP_SHAPE_VFP_SP, 0xed2d0b00, THOP_CUSTOM_vfp_pushpop_emit});

/* VPOP SP / DP */
TH_TABLE(TH_VPOP_SP, "vpop.f32", {THOP_SHAPE_VFP_SP, 0xecbd0a00, THOP_CUSTOM_vfp_pushpop_emit});
TH_TABLE(TH_VPOP_DP, "vpop.f64", {THOP_SHAPE_VFP_SP, 0xecbd0b00, THOP_CUSTOM_vfp_pushpop_emit});

/* VLDR SP / DP */
TH_TABLE(TH_VLDR_SP, "vldr.f32", {THOP_SHAPE_VFP_SP, 0xed900a00, THOP_CUSTOM_vfp_ldst_emit});
TH_TABLE(TH_VLDR_DP, "vldr.f64", {THOP_SHAPE_VFP_DP_MOVE, 0xed900b00, THOP_CUSTOM_vfp_ldst_emit});

/* VSTR SP / DP */
TH_TABLE(TH_VSTR_SP, "vstr.f32", {THOP_SHAPE_VFP_SP, 0xed800a00, THOP_CUSTOM_vfp_ldst_emit});
TH_TABLE(TH_VSTR_DP, "vstr.f64", {THOP_SHAPE_VFP_DP_MOVE, 0xed800b00, THOP_CUSTOM_vfp_ldst_emit});

/* VMOV register SP / DP */
TH_TABLE(TH_VMOV_REG_SP, "vmov.f32", {THOP_SHAPE_VFP_SP, 0xeeb00a40, THOP_CUSTOM_vmov_reg_emit});
TH_TABLE(TH_VMOV_REG_DP, "vmov.f64", {THOP_SHAPE_VFP_DP, 0xeeb00b40, THOP_CUSTOM_vmov_reg_emit});

/* VMOV between GPR and SP VFP register */
TH_TABLE(TH_VMOV_GP_SP, "vmov.gp_sp", {THOP_SHAPE_VMOVGPSP, 0xee000a10, THOP_CUSTOM_vmov_gp_sp_emit});

/* VMOV between two GPRs and DP VFP register */
TH_TABLE(TH_VMOV_2GP_DP, "vmov.2gp_dp", {THOP_SHAPE_VMOV2GPDP, 0xec400b10, THOP_CUSTOM_vmov_2gp_dp_emit});

/* VMRS */
TH_TABLE(TH_VMRS, "vmrs", {THOP_SHAPE_VMRS, 0xeef10a10, 0});

/* VMSR (FPSCR <- Rt): the same shape, Rt in bits 12-15 */
TH_TABLE(TH_VMSR, "vmsr", {THOP_SHAPE_VMRS, 0xeee10a10, 0});

/* VCVT.F64.F32 (SP -> DP) */
TH_TABLE(TH_VCVT_FD, "vcvt.f64.f32", {THOP_SHAPE_VCVT_FD, 0xeeb70ac0, THOP_CUSTOM_vcvt_fd_emit});

/* VCVT.F32.F64 (DP -> SP) */
TH_TABLE(TH_VCVT_DF, "vcvt.f32.f64", {THOP_SHAPE_VCVT_DF, 0xeeb70bc0, THOP_CUSTOM_vcvt_df_emit});

/* VCVT fp/int SP / DP */
TH_TABLE(TH_VCVT_FP_INT_SP, "vcvt.fp_int.f32", {THOP_SHAPE_VCVT_FP_INT_SP, 0xeeb80a40, THOP_CUSTOM_vcvt_fp_int_emit});
TH_TABLE(TH_VCVT_FP_INT_DP, "vcvt.fp_int.f64", {THOP_SHAPE_VCVT_FP_INT_DP, 0xeeb80b40, THOP_CUSTOM_vcvt_fp_int_emit});

/* VCVT half-precision <-> single (FPv5-SP).  VCVTB rounds to nearest using the
 * FPSCR mode, VCVTT truncates; both are one 32-bit encoding differing only in
 * the direction opcode. */
TH_TABLE(TH_VCVT_H_S_SP, "vcvtb.f32.f16", {THOP_SHAPE_VCVT_HALF_SP, 0xeeb20a40, THOP_CUSTOM_vcvt_half_emit});
TH_TABLE(TH_VCVT_S_H_SP, "vcvtb.f16.f32", {THOP_SHAPE_VCVT_HALF_SP, 0xeeb30a40, THOP_CUSTOM_vcvt_half_emit});

/* VCVT fixed-point F32 <-> S32/U32: one table, the direction opcode is passed
 * as .imm (the shape range-checks it) and placed by vcvt_fixed_emit. */
TH_TABLE(TH_VCVT_FIXED_SP, "vcvt.fixed.f32", {THOP_SHAPE_VCVT_FIXED_SP, 0xeeb00ac0, THOP_CUSTOM_vcvt_fixed_emit});

/* ═══════════════════════════════════════════════════════════════════
 *  Public wrappers
 * ═══════════════════════════════════════════════════════════════════ */

thumb_opcode th_vadd_f(uint32_t vd, uint32_t vn, uint32_t vm, uint32_t sz)
{
  if (sz == 0)
    return thop_emit_table(&TH_VADD_F_SP, (thop_args){.rd = vd, .rn = vn, .rm = vm});
  return thop_emit_table(&TH_VADD_F_DP, (thop_args){.rd = vd, .rn = vn, .rm = vm});
}

thumb_opcode th_vsub_f(uint32_t vd, uint32_t vn, uint32_t vm, uint32_t sz)
{
  if (sz == 0)
    return thop_emit_table(&TH_VSUB_F_SP, (thop_args){.rd = vd, .rn = vn, .rm = vm});
  return thop_emit_table(&TH_VSUB_F_DP, (thop_args){.rd = vd, .rn = vn, .rm = vm});
}

thumb_opcode th_vmul_f(uint32_t vd, uint32_t vn, uint32_t vm, uint32_t sz)
{
  if (sz == 0)
    return thop_emit_table(&TH_VMUL_F_SP, (thop_args){.rd = vd, .rn = vn, .rm = vm});
  return thop_emit_table(&TH_VMUL_F_DP, (thop_args){.rd = vd, .rn = vn, .rm = vm});
}

thumb_opcode th_vdiv_f(uint32_t vd, uint32_t vn, uint32_t vm, uint32_t sz)
{
  if (sz == 0)
    return thop_emit_table(&TH_VDIV_F_SP, (thop_args){.rd = vd, .rn = vn, .rm = vm});
  return thop_emit_table(&TH_VDIV_F_DP, (thop_args){.rd = vd, .rn = vn, .rm = vm});
}

thumb_opcode th_vminmaxnm_f32(uint32_t vd, uint32_t vn, uint32_t vm, int is_max)
{
  return thop_emit_table(is_max ? &TH_VMAXNM_F_SP : &TH_VMINNM_F_SP, (thop_args){.rd = vd, .rn = vn, .rm = vm});
}

/* kind 0: vfma, 1: vfms, 2: vfnms */
thumb_opcode th_vfma_f32(uint32_t vd, uint32_t vn, uint32_t vm, int kind)
{
  const thop_table *t = kind == 2 ? &TH_VFNMS_F_SP : kind == 1 ? &TH_VFMS_F_SP : &TH_VFMA_F_SP;
  return thop_emit_table(t, (thop_args){.rd = vd, .rn = vn, .rm = vm});
}

thumb_opcode th_vneg_f(uint32_t vd, uint32_t vm, uint32_t sz)
{
  if (sz == 0)
    return thop_emit_table(&TH_VNEG_F_SP, (thop_args){.rd = vd, .rm = vm});
  return thop_emit_table(&TH_VNEG_F_DP, (thop_args){.rd = vd, .rm = vm});
}

thumb_opcode th_vabs_f(uint32_t vd, uint32_t vm, uint32_t sz)
{
  if (sz == 0)
    return thop_emit_table(&TH_VABS_F_SP, (thop_args){.rd = vd, .rm = vm});
  return thop_emit_table(&TH_VABS_F_DP, (thop_args){.rd = vd, .rm = vm});
}

thumb_opcode th_vsqrt_f(uint32_t vd, uint32_t vm, uint32_t sz)
{
  if (sz == 0)
    return thop_emit_table(&TH_VSQRT_F_SP, (thop_args){.rd = vd, .rm = vm});
  return thop_emit_table(&TH_VSQRT_F_DP, (thop_args){.rd = vd, .rm = vm});
}

thumb_opcode th_vcmp_f(uint32_t vd, uint32_t vm, uint32_t sz, int is_signalling)
{
  const thop_table *t;
  if (sz == 0)
    t = is_signalling ? &TH_VCMPE_F_SP : &TH_VCMP_F_SP;
  else
    t = is_signalling ? &TH_VCMPE_F_DP : &TH_VCMP_F_DP;
  return thop_emit_table(t, (thop_args){.rd = vd, .rm = vm});
}

thumb_opcode th_vcmp_zero_f(uint32_t vd, uint32_t sz)
{
  if (sz == 0)
    return thop_emit_table(&TH_VCMP_ZERO_F_SP, (thop_args){.rd = vd});
  return thop_emit_table(&TH_VCMP_ZERO_F_DP, (thop_args){.rd = vd});
}

thumb_opcode th_vpush(uint32_t regs, uint32_t is_doubleword)
{
  if (is_doubleword == 0)
    return thop_emit_table(&TH_VPUSH_SP, (thop_args){.imm = regs});
  return thop_emit_table(&TH_VPUSH_DP, (thop_args){.imm = regs});
}

thumb_opcode th_vpop(uint32_t regs, uint32_t is_doubleword)
{
  if (is_doubleword == 0)
    return thop_emit_table(&TH_VPOP_SP, (thop_args){.imm = regs});
  return thop_emit_table(&TH_VPOP_DP, (thop_args){.imm = regs});
}

/* VLDM / VSTM, increment-after or decrement-before, any base register.
 * vpush is VSTMDB SP! and vpop VLDMIA SP!: the same encoding with Rn = 13,
 * so the register list packs the same way.  DB requires writeback. */
thumb_opcode th_vldmstm(int load, int decrement_before, uint32_t rn, int writeback, uint32_t regs,
                        uint32_t is_doubleword)
{
  uint32_t base = 0xec000a00u | (is_doubleword ? 0x100u : 0u) | ((uint32_t)!!load << 20) |
                  ((uint32_t)!!writeback << 21) | ((rn & 0xfu) << 16) |
                  (decrement_before ? (1u << 24) : (1u << 23));
  return vfp_pushpop_emit(base, &(thop_args){.imm = regs});
}

thumb_opcode th_vldr(uint32_t vd, uint32_t rn, int32_t offset, uint32_t is_double)
{
  uint32_t u = (offset >= 0) ? 1u : 0u;
  uint32_t imm8 = ((uint32_t)(offset < 0 ? -offset : offset) >> 2) & 0xff;
  if (is_double == 0)
    return thop_emit_table(&TH_VLDR_SP, (thop_args){.rd = vd, .rn = rn, .imm = imm8, .imm2 = u});
  return thop_emit_table(&TH_VLDR_DP, (thop_args){.rd = vd, .rn = rn, .imm = imm8, .imm2 = u});
}

thumb_opcode th_vstr(uint32_t vd, uint32_t rn, int32_t offset, uint32_t is_double)
{
  uint32_t u = (offset >= 0) ? 1u : 0u;
  uint32_t imm8 = ((uint32_t)(offset < 0 ? -offset : offset) >> 2) & 0xff;
  if (is_double == 0)
    return thop_emit_table(&TH_VSTR_SP, (thop_args){.rd = vd, .rn = rn, .imm = imm8, .imm2 = u});
  return thop_emit_table(&TH_VSTR_DP, (thop_args){.rd = vd, .rn = rn, .imm = imm8, .imm2 = u});
}

thumb_opcode th_vmov_register(uint16_t vd, uint16_t vm, uint32_t sz)
{
  if (sz == 0)
    return thop_emit_table(&TH_VMOV_REG_SP, (thop_args){.rd = vd, .rm = vm});
  return thop_emit_table(&TH_VMOV_REG_DP, (thop_args){.rd = vd, .rm = vm});
}

thumb_opcode th_vmov_gp_sp(uint16_t rt, uint16_t sn, uint16_t to_arm_register)
{
  return thop_emit_table(&TH_VMOV_GP_SP, (thop_args){.rd = rt, .rn = sn, .imm2 = to_arm_register});
}

thumb_opcode th_vmov_2gp_dp(uint16_t rt, uint16_t rt2, uint16_t dm, uint16_t to_arm_register)
{
  return thop_emit_table(&TH_VMOV_2GP_DP, (thop_args){.rd = rt, .rn = rt2, .rm = dm, .imm2 = to_arm_register});
}

thumb_opcode th_vmov_2gp_2sp(uint16_t rt, uint16_t rt2, uint16_t sm, uint16_t to_arm_register)
{
  uint32_t m = sm & 1u;
  uint32_t vm = (sm >> 1) & 0xfu;
  uint32_t op = 0xec400a10u | ((uint32_t)(to_arm_register ? 1u : 0u) << 20) |
                ((uint32_t)(rt2 & 0xfu) << 16) | ((uint32_t)(rt & 0xfu) << 12) | (m << 5) | vm;
  return (thumb_opcode){.size = 4, .opcode = op};
}

thumb_opcode th_vmov_imm(uint16_t vd, uint8_t imm8, uint32_t sz)
{
  uint32_t d = sz ? ((vd >> 4) & 1u) : (vd & 1u);
  uint32_t vd4 = sz ? (vd & 0xfu) : ((vd >> 1) & 0xfu);
  uint32_t base = sz ? 0xeeb00b00u : 0xeeb00a00u;
  uint32_t imm4h = ((uint32_t)imm8 >> 4) & 0xfu;
  uint32_t imm4l = (uint32_t)imm8 & 0xfu;
  uint32_t op = base | (d << 22) | (imm4h << 16) | (vd4 << 12) | imm4l;
  return (thumb_opcode){.size = 4, .opcode = op};
}

thumb_opcode th_vmrs(uint16_t rt)
{
  return thop_emit_table(&TH_VMRS, (thop_args){.rd = rt});
}

thumb_opcode th_vmsr(uint16_t rt)
{
  return thop_emit_table(&TH_VMSR, (thop_args){.rd = rt});
}

thumb_opcode th_vcvt_float_to_double(uint32_t vd, uint32_t vm)
{
  return thop_emit_table(&TH_VCVT_FD, (thop_args){.rd = vd, .rm = vm});
}

thumb_opcode th_vcvt_double_to_float(uint32_t vd, uint32_t vm)
{
  return thop_emit_table(&TH_VCVT_DF, (thop_args){.rd = vd, .rm = vm});
}

thumb_opcode th_vcvt_fp_int(uint32_t vd, uint32_t vm, uint32_t opc, uint32_t is_double, uint32_t op)
{
  if (is_double == 0)
    return thop_emit_table(&TH_VCVT_FP_INT_SP, (thop_args){.rd = vd, .rm = vm, .imm = opc, .imm2 = op, .puw = 0});
  return thop_emit_table(&TH_VCVT_FP_INT_DP, (thop_args){.rd = vd, .rm = vm, .imm = opc, .imm2 = op, .puw = 1});
}

/* VCVTB/VCVTT.F32.F16: binary16 value in bottom (top=0) or top (top=1) half of Sm -> Sd */
thumb_opcode th_vcvt_half_to_single(uint32_t vd, uint32_t vm, uint32_t top)
{
  return thop_emit_table(&TH_VCVT_H_S_SP, (thop_args){.rd = vd, .rm = vm, .puw = top});
}

/* VCVTB/VCVTT.F16.F32: single precision value in Sm -> bottom (top=0) or top (top=1) half of Sd */
thumb_opcode th_vcvt_single_to_half(uint32_t vd, uint32_t vm, uint32_t top)
{
  return thop_emit_table(&TH_VCVT_S_H_SP, (thop_args){.rd = vd, .rm = vm, .puw = top});
}

/* VCVT fixed-point F32 <-> S32/U32: rd is both the source and the destination
 * (the encoding carries one register).  opc selects the direction the way the
 * encoding's own opcode field does -- 0xa f32.s32, 0xb f32.u32, 0xe s32.f32,
 * 0xf u32.f32 -- and shift is the binary point, 1..32. */
thumb_opcode th_vcvt_fixed(uint32_t rd, uint32_t opc, uint32_t shift)
{
  return thop_emit_table(&TH_VCVT_FIXED_SP, (thop_args){.rd = rd, .imm = opc, .imm2 = shift});
}

thumb_opcode th_vcvt_convert(uint32_t vd, uint32_t vm, const char *dest_type, const char *src_type)
{
  if ((strcmp(dest_type, "s32") == 0 || strcmp(dest_type, "u32") == 0) && strcmp(src_type, "f32") == 0)
  {
    int is_unsigned = strcmp(dest_type, "u32") == 0;
    return th_vcvt_fp_int(vd, vm, is_unsigned ? 0x4 : 0x5, 0, 1);
  }
  else if ((strcmp(dest_type, "s32") == 0 || strcmp(dest_type, "u32") == 0) && strcmp(src_type, "f64") == 0)
  {
    int is_unsigned = strcmp(dest_type, "u32") == 0;
    return th_vcvt_fp_int(vd, vm, is_unsigned ? 0x4 : 0x5, 1, 1);
  }
  else if ((strcmp(dest_type, "f32") == 0 || strcmp(dest_type, "f64") == 0) &&
           (strcmp(src_type, "s32") == 0 || strcmp(src_type, "u32") == 0))
  {
    int dst_is_double = strcmp(dest_type, "f64") == 0;
    int is_unsigned = strcmp(src_type, "u32") == 0;
    return th_vcvt_fp_int(vd, vm, 0, dst_is_double, is_unsigned ? 0 : 1);
  }
  else if (strcmp(dest_type, "f64") == 0 && strcmp(src_type, "f32") == 0)
  {
    return th_vcvt_float_to_double(vd, vm);
  }
  else if (strcmp(dest_type, "f32") == 0 && strcmp(src_type, "f64") == 0)
  {
    return th_vcvt_double_to_float(vd, vm);
  }
  return (thumb_opcode){.size = 0, .opcode = 0};
}
