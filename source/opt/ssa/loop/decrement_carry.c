/*
 *  TCC IR - SSA loop: counted-down loop to decrement-to-carry rewrite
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

#include "ir.h"
#include "ssa_opt.h"
#include "opt_loop_utils.h"
#include "loop_cand.h"

#define SSA_DTC_MAX_PASSES 4

static int dtc_try_candidate_cfg(TCCIRState *ir, IRCFG *cfg, int header_b,
                                 uint8_t *member, uint8_t *scratch)
{
  LcsSpan sp;
  if (!lcs_cand_span(ir, cfg, header_b, member, scratch, 0, &sp))
    return 0;
  return dtc_try_region_cfg(ir, cfg, member, sp.start, sp.end, sp.header, 1);
}

int ssa_opt_decrement_to_carry_cfg(TCCIRState *ir, IRCFG *cfg)
{
  return lcs_run_outermost_cfg(ir, cfg, SSA_DTC_MAX_PASSES, 0,
                               dtc_try_candidate_cfg);
}
