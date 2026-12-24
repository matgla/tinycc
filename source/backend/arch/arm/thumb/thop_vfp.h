/*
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

#pragma once

#include <stdint.h>

#include "thumb.h"

thumb_opcode th_vadd_f(uint32_t vd, uint32_t vn, uint32_t vm, uint32_t sz);
thumb_opcode th_vsub_f(uint32_t vd, uint32_t vn, uint32_t vm, uint32_t sz);
thumb_opcode th_vmul_f(uint32_t vd, uint32_t vn, uint32_t vm, uint32_t sz);
thumb_opcode th_vdiv_f(uint32_t vd, uint32_t vn, uint32_t vm, uint32_t sz);
thumb_opcode th_vminmaxnm_f32(uint32_t vd, uint32_t vn, uint32_t vm, int is_max);
thumb_opcode th_vfma_f32(uint32_t vd, uint32_t vn, uint32_t vm, int kind);
thumb_opcode th_vneg_f(uint32_t vd, uint32_t vm, uint32_t sz);
thumb_opcode th_vabs_f(uint32_t vd, uint32_t vm, uint32_t sz);
thumb_opcode th_vsqrt_f(uint32_t vd, uint32_t vm, uint32_t sz);
thumb_opcode th_vcmp_f(uint32_t vd, uint32_t vm, uint32_t sz, int is_signalling);
thumb_opcode th_vcmp_zero_f(uint32_t vd, uint32_t sz);
thumb_opcode th_vpush(uint32_t regs, uint32_t is_doubleword);
thumb_opcode th_vpop(uint32_t regs, uint32_t is_doubleword);
thumb_opcode th_vldmstm(int load, int decrement_before, uint32_t rn, int writeback, uint32_t regs,
                        uint32_t is_doubleword);
thumb_opcode th_vldr(uint32_t vd, uint32_t rn, int32_t offset, uint32_t is_double);
thumb_opcode th_vstr(uint32_t vd, uint32_t rn, int32_t offset, uint32_t is_double);
thumb_opcode th_vmov_register(uint16_t vd, uint16_t vm, uint32_t sz);
thumb_opcode th_vmov_gp_sp(uint16_t rt, uint16_t sn, uint16_t to_arm_register);
thumb_opcode th_vmov_2gp_dp(uint16_t rt, uint16_t rt2, uint16_t dm, uint16_t to_arm_register);
thumb_opcode th_vmov_2gp_2sp(uint16_t rt, uint16_t rt2, uint16_t sm, uint16_t to_arm_register);
thumb_opcode th_vmov_imm(uint16_t vd, uint8_t imm8, uint32_t sz);
thumb_opcode th_vmrs(uint16_t rt);
thumb_opcode th_vmsr(uint16_t rt);
thumb_opcode th_vcvt_float_to_double(uint32_t vd, uint32_t vm);
thumb_opcode th_vcvt_double_to_float(uint32_t vd, uint32_t vm);
thumb_opcode th_vcvt_fp_int(uint32_t vd, uint32_t vm, uint32_t opc, uint32_t is_double, uint32_t op);
thumb_opcode th_vcvt_half_to_single(uint32_t vd, uint32_t vm, uint32_t top);
thumb_opcode th_vcvt_single_to_half(uint32_t vd, uint32_t vm, uint32_t top);
thumb_opcode th_vcvt_fixed(uint32_t rd, uint32_t opc, uint32_t shift);
thumb_opcode th_vcvt_convert(uint32_t vd, uint32_t vm, const char *dest_type, const char *src_type);
