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

thumb_opcode th_nop(thumb_enforce_encoding encoding);
thumb_opcode th_sev(thumb_enforce_encoding encoding);
thumb_opcode th_wfe(thumb_enforce_encoding encoding);
thumb_opcode th_wfi(thumb_enforce_encoding encoding);
thumb_opcode th_yield(thumb_enforce_encoding encoding);
thumb_opcode th_svc(uint32_t imm);
thumb_opcode th_bkpt(uint32_t imm);
thumb_opcode th_udf(uint32_t imm, thumb_enforce_encoding encoding);
thumb_opcode th_cps(uint32_t enable, uint32_t i, uint32_t f);
thumb_opcode th_clrex();
thumb_opcode th_csdb();
thumb_opcode th_dmb(uint32_t option);
thumb_opcode th_dsb(uint32_t option);
thumb_opcode th_isb(uint32_t option);
thumb_opcode th_ssbb();
thumb_opcode th_it(uint16_t cond, uint16_t mask);
thumb_opcode th_clz(uint32_t rd, uint32_t rm);
