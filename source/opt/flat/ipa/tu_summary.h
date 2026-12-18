/*
 *  TCC IR - TU-wide function summary: shared types + summary list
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

#ifndef TCC_OPT_FLAT_IPA_TU_SUMMARY_H
#define TCC_OPT_FLAT_IPA_TU_SUMMARY_H

/* The capacity is not kept: it doubles from 4, so it is the count's power of
 * two (tu_symset_add).  Five sets in each of a Zig kernel compile's 1.4K
 * summaries. */
typedef struct TuSymSet
{
  Sym **items;
  int count;
} TuSymSet;

typedef struct TuFuncSummary
{
  Sym *func_sym;
  TuSymSet calls;          /* static (intra-TU) functions called */
  TuSymSet noreturn_known; /* those already noreturn when this body was compiled */
  TuSymSet static_reads;   /* static globals read or address-taken */
  TuSymSet static_writes;  /* static globals written */
  int body_elide_blocker;  /* obvious non-call side effect in the body */

  /* --- mod-ref (may-write) summary, for tcc_ir_call_may_write ---------------
   * Unlike static_writes above (which is VT_STATIC-only and exists for dead-
   * static elimination), these describe EVERY write the body can perform, so a
   * caller can ask "can this call write location L?".  They must stay a sound
   * over-approximation: anything not attributable to a named global or to this
   * function's own frame sets writes_unknown. */
  TuSymSet global_writes;  /* named globals written (static or not) */
  int writes_unknown;      /* a write that could not be attributed to a symbol */

  struct TuFuncSummary *next;
} TuFuncSummary;

extern TuFuncSummary *tu_summary_head;

/* Statics read anywhere in the PRE-optimization IR. */
extern TuSymSet tu_source_reads;

void tu_symset_add(TuSymSet *s, Sym *sym);
int tu_symset_contains(const TuSymSet *s, const Sym *sym);
void tu_symset_free(TuSymSet *s);

/* memcpy/memmove/memset and their __aeabi_ forms: write only through
 * argument 0. */
int tu_is_block_copy_helper(const char *nm);

#endif
