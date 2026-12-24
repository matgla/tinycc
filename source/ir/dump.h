/*
 *  TCC IR - Debug Dumping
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
struct SValue;
struct IROperand;
struct IRQuadCompact;

void tcc_ir_dump(struct TCCIRState *ir, FILE *out);
void tcc_ir_dump_stdout(struct TCCIRState *ir);
void tcc_ir_dump_instr(struct TCCIRState *ir, int idx, FILE *out);
void tcc_ir_dump_range(struct TCCIRState *ir, int start, int end, FILE *out);
void tcc_ir_dump_compact(struct TCCIRState *ir, struct IRQuadCompact *q, int pc, FILE *out);
void tcc_ir_dump_op(struct TCCIRState *ir, struct IROperand op, FILE *out);
void tcc_ir_dump_svalue_short(struct SValue *sv, FILE *out);
void tcc_ir_dump_vreg(int vreg, FILE *out);
const char *tcc_ir_dump_op_name(int op);
void tcc_ir_print_vreg(int vreg);

