/*
 *  TCC IR — Optimization DSL: Generator Table Entry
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

/* TCC_DISABLE_PASS=gen:NAME turns one generator off, for bisecting a pass made of several.  Looked up once per process. */
#if CONFIG_TCC_DEBUG_ENV
#define OPT_DSL_GEN_OFF(name)                                                                                          \
  static signed char off = -1;                                                                                         \
  if (off < 0)                                                                                                         \
    off = (signed char)(tcc_ir_opt_pass_disabled("gen:" #name) != 0);                                                  \
  if (off)                                                                                                             \
    return 0
#else
#define OPT_DSL_GEN_OFF(name) (void)0
#endif

/* Generator-table entry macros. See docs/optimizations/opt_dsl_framework.md. */

/* SSA engine entry: OPT_GEN_ENTRY(name, OP) -> { OP, opt_dsl_dispatch_name, "name" } */
#define OPT_GEN_ENTRY(name, op) \
  { op, opt_dsl_dispatch_##name, #name }

/* Flat (pre-SSA) engine entry: OPT_GEN_ENTRY_FLAT(name, OP) -> { OP, fn, "name", 0 } */
#define OPT_GEN_ENTRY_FLAT(name, op) \
  { op, opt_dsl_dispatch_##name##_flat, #name, 0 }

/* Count entries in a DSL table. */
#define OPT_DSL_TABLE_COUNT(tbl) \
  (sizeof(tbl) / sizeof((tbl)[0]))

