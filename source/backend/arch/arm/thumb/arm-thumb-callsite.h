/*
 *  ARM Thumb Call Site Management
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

#pragma once

#include "memory/small_sequence.h"

enum
{
  THUMB_CALL_INLINE_ARGS = 16
};

TCC_SMALL_SEQUENCE_DEFINE(ThumbIROperandSequence, IROperand, THUMB_CALL_INLINE_ARGS)
TCC_SMALL_SEQUENCE_DEFINE(ThumbMachineOperandSequence, MachineOperand, THUMB_CALL_INLINE_ARGS)

int thumb_callee_sym_is_aeabi(struct Sym *sym);
void thumb_call_layout_abi_flags(TCCAbiCallLayout *layout, struct Sym *sym);
ST_FUNC int thumb_build_call_layout_from_ir(TCCIRState *ir, int call_idx, int call_id, int argc_hint,
                                            TCCAbiCallLayout *layout, ThumbIROperandSequence *out_args,
                                            ThumbMachineOperandSequence *out_mops);

