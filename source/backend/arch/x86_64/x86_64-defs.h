/*
 *  x86_64 Linux target definitions (SysV ABI, ELF64).
 *  docs/plans/x86_64_target.md
 *
 *  Copyright (c) 2008 Shinichiro Hamaji
 *  Based on i386-gen.c by Fabrice Bellard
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

#include <stddef.h>
#include <stdint.h>

/* x86_64 Linux target definitions (SysV ABI, ELF64).
 * docs/plans/x86_64_target.md */

typedef struct Sym Sym;
typedef struct MachineOperand MachineOperand;

#ifndef ST_FUNC
#define ST_FUNC
#endif

#define EM_TCC_TARGET EM_X86_64

/* relocation types */
#define R_DATA_32 R_X86_64_32S
#define R_DATA_PTR R_X86_64_64
#define R_JMP_SLOT R_X86_64_JUMP_SLOT
#define R_GLOB_DAT R_X86_64_GLOB_DAT
#define R_COPY R_X86_64_COPY
#define R_RELATIVE R_X86_64_RELATIVE

#define R_NUM R_X86_64_NUM

#define ELF_START_ADDR 0x400000
#define ELF_PAGE_SIZE 0x1000

#define PCRELATIVE_DLLPLT 1
#define RELOCATE_DLLPLT 1

/* Assembly interface: AT&T syntax, upstream tinycc's x86 assembler
 * (x86_64-asm.c) with the IR operand lowering of this fork */
#define CONFIG_TCC_ASM
#define NB_ASM_REGS 40 /* the 16 GPRs, st(0)..st(7), xmm0..xmm15 as clobbers */
#define ASM_REG_ST0 16
#define ASM_REG_XMM0 24

/* Register file: the hardware encoding numbers of the GPRs.  SValue.r keeps a
 * register below VT_CONST (0x10), so the xmm registers have no TREG_ number:
 * the code generator (x86_64-gen.c) numbers them 0-15 itself. */
enum
{
  TREG_RAX = 0,
  TREG_RCX,
  TREG_RDX,
  TREG_RBX,
  TREG_RSP,
  TREG_RBP,
  TREG_RSI,
  TREG_RDI,
  TREG_R8,
  TREG_R9,
  TREG_R10,
  TREG_R11,
  TREG_R12,
  TREG_R13,
  TREG_R14,
  TREG_R15,
  TREG_SP = TREG_RSP,
};

#define NB_REGS 16

/* A struct in registers (tcc_abi_classify_argument, x86_64.c): byte e of
 * TCCAbiArgLoc.stack_size is eightbyte e's register, SSE flag + number. */
#define X86_LOC_EB_SSE 0x80
#define X86_LOC_EB_REG 0x7f
#define X86_LOC_EB(loc, e) (((loc).stack_size >> (8 * (e))) & 0xff)

/* A struct returned in two registers (gfunc_sret_vfp_words, x86_64.c): the
 * byte __tcc_vfp_ret_ld/st get -- flag, eightbyte SSE mask, size - 1. */
#define X86_RET2_FLAG 0x80
#define X86_RET2_SSE_SHIFT 5
#define X86_RET2_SIZE(w) (((w) & 15) + 1)
#define X86_RET2_SSE(w) (((w) >> X86_RET2_SSE_SHIFT) & 3)
/* A _Complex long double result (COMPLEX_X87): st(0) real, st(1) imaginary,
 * moved between the x87 stack and the buffer by the same two calls. */
#define X86_RET_X87 0x10

/* Return registers.  REG_FRET only tags a float result in the frontend; rsp
 * never holds a value, so it serves (ARM tags with SP's number the same way). */
#define REG_IRET TREG_RAX
#define REG_IRE2 TREG_RDX
#define REG_FRET TREG_RSP

/* Static chain register for nested functions (SysV: r10) */
#define REG_STATIC_CHAIN TREG_R10

#define PTR_SIZE 8

/* long double: the x87 80-bit extended type in 16 bytes (tcc.h's
 * LDOUBLE_SIZE), as SysV and glibc have it.  Values live in memory; the code
 * generator runs each operation on the x87 stack (fldt ... fstpt).  Constants
 * fold in the host's long double, so the compiler must be built where that is
 * the same type. */
#define LDOUBLE_ALIGN 16
#if defined __LDBL_MANT_DIG__ && (__LDBL_MANT_DIG__ != 64 || __SIZEOF_LONG_DOUBLE__ != 16)
#error "x86_64-tcc folds long double constants in the host's long double: build it where that is x87 80-bit"
#endif

#define MAX_ALIGN 16

/* Register classes */
#define RC_INT 0x0001
#define RC_FLOAT 0x0002
#define RC_RAX 0x0004
#define RC_RDX 0x0008
#define RC_XMM0 0x0010
#define RC_IRET RC_RAX
#define RC_IRE2 RC_RDX
#define RC_FRET RC_XMM0

ST_FUNC void g(int c);
ST_FUNC void gen_le16(int c);
ST_FUNC void gen_le32(int c);

/* YAFF (YasOS images) is built into every tcc; x86_64 never emits it, but
 * tccyaff.c needs its GOT anchor constant to compile. */
#define YAFF_RODATA_ANCHOR_GOT_INDEX 3
