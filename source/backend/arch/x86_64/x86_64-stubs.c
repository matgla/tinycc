/* x86_64 backend: hooks not implemented yet (docs/plans/x86_64_target.md).
 *
 * Every function the generic code calls into a backend, generated from the
 * link's undefined references.  Each aborts with its name, so a run shows the
 * first hook a compile reaches.  Deliberately without tcc.h: the prototypes
 * differ and only the symbol matters here.  Delete a line when x86_64.c (or
 * another backend file) implements the hook.
 *
 * Copyright (c) 2026 Mateusz Stadnik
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
#include <stdio.h>
#include <stdlib.h>

extern const char *funcname; /* the function being compiled (tcc.h) */

__attribute__((noreturn)) static void x86_64_unimplemented(const char *name)
{
  fprintf(stderr, "x86_64-tcc: backend hook not implemented: %s (in %s)\n", name, funcname ? funcname : "?");
  abort();
}

#define STUB(name)                                                                                                     \
  void name(void);                                                                                                     \
  void name(void) { x86_64_unimplemented(#name); }

STUB(gen_increment_tcov)
STUB(gen_vla_alloc)
STUB(gen_vla_sp_restore)
STUB(gen_vla_sp_save)
STUB(gfunc_regpair_emit_adapter)
STUB(gsym_addr)
STUB(tcc_gen_machine_bitop1_mop)
STUB(tcc_gen_machine_callee_in_this_module)
STUB(tcc_gen_machine_load_postinc_mop)
STUB(tcc_gen_machine_predicated_alu_mop)
STUB(tcc_gen_machine_stack_begin)
STUB(tcc_gen_machine_stack_end)
STUB(tcc_gen_machine_store_postinc_mop)
STUB(tcc_gen_machine_umaal_mop)
STUB(tcc_gen_machine_fma_mop)
STUB(tcc_gen_machine_smulxy_mop)
STUB(tcc_gen_machine_or_flag_mop)
STUB(thumb_build_call_layout_from_ir)
STUB(thumb_call_layout_abi_flags)







