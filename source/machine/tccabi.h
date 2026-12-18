/*
 *  Target-ABI call argument assignment interface.
 *
 *  Copyright (c) 2025-2026 Mateusz Stadnik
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

/*
 * Target-ABI call argument assignment interface.
 *
 * Purpose:
 * - Let target backends describe call argument placement (registers/stack)
 *   without hard-coding ABI rules (e.g. AAPCS) into the IR.
 * - IR can build explicit call sequences (CALLSEQ/CALLARG) by querying this.
 *
 * Notes:
 * - This is intentionally minimal and focused on integer/aggregate calling.
 * - For now it models a single GP register file and stack slots.
 */

typedef enum TCCAbiArgKind
{
  TCC_ABI_ARG_SCALAR32 = 1,
  TCC_ABI_ARG_SCALAR64,
  TCC_ABI_ARG_STRUCT_BYVAL,
} TCCAbiArgKind;

typedef struct TCCAbiArgDesc
{
  TCCAbiArgKind kind;
  uint32_t size;      /* bytes (struct actual size; scalars: 4/8) */
  uint32_t alignment; /* bytes (power of two); use at least 4 */
  uint8_t is_float;   /* scalar floating-point (float/double) — VFP-eligible */
  /* Homogeneous FP aggregate (struct or _Complex of 1-4 floats or doubles):
   * the number of base elements and the base element size (4 or 8), 0 when
   * the argument is not one.  Hard-float passes these in VFP registers. */
  uint8_t hfa_count;
  uint8_t hfa_base;
} TCCAbiArgDesc;

typedef enum TCCAbiLocKind
{
  TCC_ABI_LOC_REG = 1,
  TCC_ABI_LOC_STACK,
  TCC_ABI_LOC_REG_STACK, /* Split: some words in regs, rest on stack */
  TCC_ABI_LOC_VFP_REG,   /* Hard-float: in VFP register(s); reg_base = s-reg # */
} TCCAbiLocKind;

typedef struct TCCAbiArgLoc
{
  TCCAbiLocKind kind;
  uint8_t reg_base;    /* first arg register index (0 == R0 on ARM) */
  uint8_t reg_count;   /* number of consecutive arg registers */
  int32_t stack_off;   /* outgoing stack offset in bytes (from outgoing area base) */
  uint32_t size;       /* bytes copied/passed */
  uint32_t stack_size; /* bytes on stack (for REG_STACK split) */
} TCCAbiArgLoc;

typedef struct TCCAbiCallLayout
{
  /* Number of arguments classified/stored in `locs`/`args` (if present). */
  int argc;

  /* Per-argument locations for the last computed layout. Must have >= argc entries.
   * Backends (e.g. arm-thumb-gen.c) write into this array.
   */
  TCCAbiArgLoc *locs;

  /* Incremental classification state (used by tcc_abi_classify_argument).
   * - args_original: the caller-provided description (pre-ABI-lowering)
   * - args_effective: ABI-lowered description used for register/stack accounting
   * - arg_flags: per-arg flags describing ABI lowering decisions
   */
  int capacity;
  TCCAbiArgDesc *args_original;
  TCCAbiArgDesc *args_effective;
  uint8_t *arg_flags;

  /* Optional per-argument descriptors recorded as classification happens.
   * Useful for debugging and for re-running ABI decisions later. */
  TCCAbiArgDesc *args;

  /* Streaming classification state (target-ABI specific).
   * For ARM AAPCS-like ABIs this tracks the next GP arg register and the
   * next outgoing stack offset.
   */
  uint8_t next_reg;
  int32_t next_stack_off;

  /* Hard-float VFP argument state (ARM AAPCS "VFP" variant).
   * Allocation back-fills: a float takes the lowest free s-register and a
   * double the lowest free even-aligned pair, so a double can sit above a gap
   * that a later float still fits into.  Hence a per-register bitmap rather
   * than a bump counter.  Once one FP argument has to go on the stack, the VFP
   * bank is closed for every later argument too (AAPCS §6.5). */
  uint16_t vfp_used;     /* bitmap of allocated s0..s15 */
  uint8_t vfp_exhausted; /* an FP argument has spilled to the stack */
  uint8_t hard_float;    /* place float args in VFP registers */
  uint8_t is_variadic;   /* variadic callee: FP args use the base (GPR) standard */

  int32_t stack_size;  /* total outgoing argument stack area (bytes), aligned */
  uint8_t stack_align; /* required stack alignment at call boundary */
} TCCAbiCallLayout;

/*
 * The target hook prototype is declared in tcc.h (after ST_FUNC is defined),
 * to avoid mismatched linkage attributes in ONE_SOURCE builds.
 */

TCCAbiArgLoc tcc_abi_classify_argument(TCCAbiCallLayout *layout, int arg_index, const TCCAbiArgDesc *arg_desc);
int tcc_abi_align_up_int(int v, int align);
void tcc_abi_call_layout_ensure_capacity(TCCAbiCallLayout *layout, int needed);
void tcc_abi_call_layout_deinit(TCCAbiCallLayout *layout);
