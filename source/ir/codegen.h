/*
 *  TCC IR - Code Generation Helpers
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

#pragma once

struct TCCIRState;
struct IROperand;
struct IRQuadCompact;

/* ============================================================================
 * Operand Access
 * ============================================================================ */

/* Get destination operand from instruction */
struct IROperand tcc_ir_codegen_dest_get(struct TCCIRState *ir, const struct IRQuadCompact *q);

/* Get source 1 operand from instruction */
struct IROperand tcc_ir_codegen_src1_get(struct TCCIRState *ir, const struct IRQuadCompact *q);

/* Get source 2 operand from instruction */
struct IROperand tcc_ir_codegen_src2_get(struct TCCIRState *ir, const struct IRQuadCompact *q);

/* Set destination operand in instruction */
void tcc_ir_codegen_dest_set(struct TCCIRState *ir, const struct IRQuadCompact *q, struct IROperand irop);

/* ============================================================================
 * Register Filling
 * ============================================================================ */

/* Get physical register for vreg (or PREG_REG_NONE) */
int tcc_ir_codegen_reg_get(struct TCCIRState *ir, int vreg);

/* Set physical register for vreg */
void tcc_ir_codegen_reg_set(struct TCCIRState *ir, int vreg, int preg);

/* ============================================================================
 * Parameter Handling
 * ============================================================================ */

/* Setup register allocation for function parameters */
void tcc_ir_codegen_params_setup(struct TCCIRState *ir);

/* ============================================================================
 * Code Generation Entry Point
 * ============================================================================ */

/* Generate machine code from IR */
void tcc_ir_codegen_generate(struct TCCIRState *ir);

/* Main code generation entry point (legacy wrapper) */
void tcc_ir_generate_code(struct TCCIRState *ir);

/* Generate code for comparison and jump/set */
void tcc_ir_codegen_cmp_jmp_set(struct TCCIRState *ir);

/* ============================================================================
 * Jump Handling
 * ============================================================================ */

/* 1 when the real pass drops the JUMP (or a return's jump to the epilogue) at
 * index i: every op it jumps over was laid out as zero bytes by the rehearsal
 * (coalesced phi copies), so the branch would only land on the next
 * instruction.  0 when no rehearsal ran. */
int tcc_ir_codegen_jump_elidable(struct TCCIRState *ir, int i);

/* Backpatch jump target */
void tcc_ir_codegen_backpatch(struct TCCIRState *ir, int jump_idx, int target_address);

/* Backpatch jump to current position */
void tcc_ir_codegen_backpatch_here(struct TCCIRState *ir, int jump_idx);

/* Backpatch first jump in chain */
void tcc_ir_codegen_backpatch_first(struct TCCIRState *ir, int jump_idx, int target_address);

/* Append jump to chain, return new chain head */
int tcc_ir_codegen_jump_append(struct TCCIRState *ir, int chain, int jump);

/* Generate test and jump */
int tcc_ir_codegen_test_gen(struct TCCIRState *ir, int invert, int test);
/* vtop is an integer known only by optimization (VT_NONCONST): a condition
 * on it is tested at run time */
int tcc_ir_codegen_cond_nonconst(void);

/* Drop unused return value from function call */
void tcc_ir_codegen_drop_return(struct TCCIRState *ir);
void tcc_ir_codegen_drop_return_of(struct TCCIRState *ir, int vr);

/* ============================================================================
 * Basic Blocks
 * ============================================================================ */

/* Mark start of basic block */
void tcc_ir_codegen_bb_start(struct TCCIRState *ir);

