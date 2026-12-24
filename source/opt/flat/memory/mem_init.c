/*
 *  TCC IR - memory-initializer pass group driver (flat, pre-SSA)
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



int ssa_opt_mem_init(TCCIRState *ir)
{
  int changes = 0;
  changes += tcc_ir_opt_block_copy_init(ir);
  tcc_ir_dump_after_pass(ir, "block_copy_init");
  changes += tcc_ir_opt_small_memset_to_store(ir);
  tcc_ir_dump_after_pass(ir, "small_memset_to_store");
  changes += tcc_ir_opt_small_global_memset_to_store(ir);
  tcc_ir_dump_after_pass(ir, "small_global_memset_to_store");
  return changes;
}
