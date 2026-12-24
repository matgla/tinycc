/*
 *  TCC IR - SSA loop: induction-variable strength reduction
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

#include "ir.h"
#include "ssa_opt.h"
#include "opt_loop_utils.h"
#include "loop_cand.h"

#define SSA_IVSR_MAX_PASSES 8

static int ivsr_try_candidate(TCCIRState *ir, IRCFG *cfg, int header_b,
                              uint8_t *member, uint8_t *scratch)
{
  LcsSpan sp;
  if (!lcs_cand_span(ir, cfg, header_b, member, scratch, 0, &sp))
    return 0;
  int eff_start = sp.start;
  int eff_end = sp.end;

  int nbody = eff_end - eff_start + 1;
  IRLoop loop = {0};
  loop.header_idx = sp.header;
  loop.start_idx = eff_start;
  loop.end_idx = eff_end;
  loop.preheader_idx = sp.preheader;
  loop.depth = 1;
  loop.body_instrs = tcc_malloc(sizeof(int) * (size_t)nbody);
  loop.body_instrs_capacity = nbody;
  loop.num_body_instrs = nbody;
  for (int k = 0; k < nbody; k++)
    loop.body_instrs[k] = eff_start + k;

  IRLoops one = {0};
  one.loops = &loop;
  one.num_loops = 1;
  one.capacity = 1;

  int c = iv_strength_reduction_core(ir, &one);
  tcc_free(loop.body_instrs);
  if (c)
    LOG_IR_GEN("[ssa:iv_strength_reduction] transformed header_b=%d", header_b);
  return c;
}

/* Innermost first, then the rest: round 0 takes headers containing no other
 * loop so the hot inner loop wins; round 1 keeps outer-loop coverage. */
int ssa_opt_iv_strength_reduction(TCCIRState *ir)
{
  return lcs_run_innermost_first(ir, SSA_IVSR_MAX_PASSES, 1,
                                 ivsr_try_candidate);
}
