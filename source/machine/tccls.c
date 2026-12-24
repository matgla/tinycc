/*
 *  TCC - Tiny C Compiler
 *
 *  Copyright (c) 2025 Mateusz Stadnik
 *
 *  Inspired by: https://bitbucket.org/theStack/tccls_poc.git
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

#include "tccls.h"

#include "tcc.h"

#define LS_DBG(fmt, ...) LOG_LS(fmt, ##__VA_ARGS__)
#define STACK_ALLOC_LOG(reason, vreg, loc, size)                                                                       \
  LOG_STACK_ALLOC("%s vreg=0x%x loc=%d size=%d", (reason), (unsigned)(vreg), (int)(loc), (int)(size))

#define LS_LIVE_INTERVAL_INIT_SIZE 64

void tcc_ls_initialize(LSLiveIntervalState *ls)
{
  LS_DBG("Initializing linear scan allocator");
  ls->caller_save_idx = NULL;
  ls->intervals_size = LS_LIVE_INTERVAL_INIT_SIZE;
  ls->intervals = (LSLiveInterval *)tcc_hot_mallocz(sizeof(LSLiveInterval) * ls->intervals_size);
  ls->next_interval_index = 0;
  ls->dirty_registers = 0;
  ls->spare_scratch_regs = 0;
  ls->dirty_float_registers = 0;
  ls->live_regs_by_instruction = NULL;
  ls->live_regs_by_instruction_size = 0;
  ls->cached_instruction_idx = -1;
  ls->cached_live_regs = 0;
  ls->live_sweep_order = NULL;
  ls->live_sweep_active = NULL;
  ls->live_sweep_valid = 0;
  ls->live_sweep_count = 0;
  ls->live_sweep_pos = 0;
  ls->live_sweep_active_count = 0;
  ls->live_sweep_last_idx = -1;
}

void tcc_ls_deinitialize(LSLiveIntervalState *ls)
{
  tcc_free(ls->caller_save_idx);
  ls->caller_save_idx = NULL;
  tcc_hot_free(ls->intervals);

  if (ls->live_regs_by_instruction)
  {
    tcc_free(ls->live_regs_by_instruction);
    ls->live_regs_by_instruction = NULL;
    ls->live_regs_by_instruction_size = 0;
  }

  tcc_free(ls->live_sweep_order);
  tcc_free(ls->live_sweep_active);
  ls->live_sweep_order = NULL;
  ls->live_sweep_active = NULL;
  ls->live_sweep_valid = 0;
}

void tcc_ls_reset_scratch_cache(LSLiveIntervalState *ls)
{
  ls->cached_instruction_idx = -1;
  ls->cached_live_regs = 0;
}

void tcc_ls_clear_live_intervals(LSLiveIntervalState *ls)
{
  ls->next_interval_index = 0;
  ls->caller_save_count = 0;
  tcc_free(ls->caller_save_idx);
  ls->caller_save_idx = NULL;
  ls->live_sweep_valid = 0;

  if (ls->live_regs_by_instruction)
  {
    tcc_free(ls->live_regs_by_instruction);
    ls->live_regs_by_instruction = NULL;
    ls->live_regs_by_instruction_size = 0;
  }

  tcc_ls_reset_scratch_cache(ls);
}

/* ra_write_results knows how many intervals it will add: sizing the array to
 * exactly that instead of doubling up from LS_LIVE_INTERVAL_INIT_SIZE avoids
 * up to 2x dead capacity in the largest function's table. */
void tcc_ls_reserve(LSLiveIntervalState *ls, int count)
{
  if (count <= ls->intervals_size)
    return;
  ls->intervals_size = count;
  ls->intervals = (LSLiveInterval *)tcc_hot_realloc(ls->intervals, sizeof(LSLiveInterval) * ls->intervals_size);
}

void tcc_ls_add_live_interval(LSLiveIntervalState *ls, int vreg, int start, int end, int crosses_call, int addrtaken,
                              int reg_type, int lvalue, int precolored_reg)
{
  LSLiveInterval *interval;

  if (ls->next_interval_index >= ls->intervals_size)
    tcc_ls_reserve(ls, ls->intervals_size << 1);

  interval = &ls->intervals[ls->next_interval_index];
  interval->vreg = vreg;
  interval->start = start;
  interval->end = end;
  interval->r0 = precolored_reg;
  interval->r1 = -1;
  interval->stack_location = 0;
  interval->crosses_call = crosses_call;
  interval->addrtaken = addrtaken;
  interval->reg_type = reg_type;
  interval->lvalue = lvalue;
  interval->co_member = 0;
  interval->caller_save = 0;
  interval->align = 0;
  ls->next_interval_index++;
  ls->live_sweep_valid = 0;
}

static int tcc_ls_reg_type_stack_size(int reg_type)
{
  switch (reg_type)
  {
  case LS_REG_TYPE_LLONG:
  case LS_REG_TYPE_DOUBLE:
  case LS_REG_TYPE_DOUBLE_SOFT:
  case LS_REG_TYPE_COMPLEX_FLOAT:
    return 8;
  case LS_REG_TYPE_COMPLEX_DOUBLE:
    return 16;
  case LS_REG_TYPE_COMPLEX_LDOUBLE:
    return 32;
  default:
    return RA_GPR_SLOT;
  }
}

void tcc_ls_compact_stack_locations(LSLiveIntervalState *ls, int spill_base)
{
  tcc_ls_compact_stack_locations_weighted(ls, spill_base, NULL);
}

typedef struct
{
  int old_offset;
  int size;
  int new_offset;
  int align; /* strictest home-slot alignment among the intervals sharing this slot */
  uint32_t weight;
} SlotMapEntry;

static const SlotMapEntry *slot_order_map;

/* Coldest per byte first, so the hottest end up lowest: nearest SP.  Ties
 * keep the order the slots were first met in. */
static int slot_cold_first(const void *a, const void *b)
{
  const int i = *(const int *)a, j = *(const int *)b;
  const SlotMapEntry *x = &slot_order_map[i], *y = &slot_order_map[j];
  const uint64_t lx = (uint64_t)x->weight * (uint32_t)y->size, ly = (uint64_t)y->weight * (uint32_t)x->size;
  if (lx != ly)
    return lx < ly ? -1 : 1;
  return i < j ? -1 : i > j;
}

void tcc_ls_compact_stack_locations_weighted(LSLiveIntervalState *ls, int spill_base, const uint32_t *weights)
{
  tcc_ls_compact_stack_locations_weighted_ex(ls, spill_base, weights, NULL);
}

void tcc_ls_compact_stack_locations_weighted_ex(LSLiveIntervalState *ls, int spill_base, const uint32_t *weights,
                                                const int *min_sizes)
{
  if (!ls)
    return;

  if (spill_base > 0)
    spill_base = 0;

  const int n = ls->next_interval_index;
  if (n == 0)
    return;

  /* Build a mapping from old stack_location -> new stack_location so that
   * multiple intervals sharing a slot (from regalloc slot reuse) continue
   * to share after compaction.  Without this mapping, each interval would
   * be assigned a fresh slot here, undoing addrtaken slot coalescing. */
  SlotMapEntry *map = tcc_malloc(sizeof(SlotMapEntry) * n);
  int map_count = 0;

  unsigned ht_size = 16;
  while (ht_size < (unsigned)n * 2)
    ht_size <<= 1;
  int *ht = tcc_malloc(sizeof(int) * ht_size);
  for (unsigned i = 0; i < ht_size; ++i)
    ht[i] = -1;
#define SLOT_HASH(off) (((uint32_t)(off) * 2654435761u) & (ht_size - 1))

  /* Pass 1: collect distinct old offsets in first-encounter order, the max
   * size required at each (so a slot shared by a 4-byte and an 8-byte
   * interval gets 8) and the summed weight. */
  for (int i = 0; i < n; ++i)
  {
    LSLiveInterval *it = &ls->intervals[i];
    if (it->stack_location == 0)
      continue;

    int size = tcc_ls_reg_type_stack_size(it->reg_type);
    if (min_sizes && min_sizes[i] > size)
      size = min_sizes[i];
    unsigned h = SLOT_HASH(it->stack_location);
    while (ht[h] >= 0 && map[ht[h]].old_offset != (int)it->stack_location)
      h = (h + 1) & (ht_size - 1);
    if (ht[h] < 0)
    {
      map[map_count].old_offset = it->stack_location;
      map[map_count].size = size;
      map[map_count].new_offset = 0;
      map[map_count].align = 0;
      map[map_count].weight = 0;
      ht[h] = map_count;
      map_count++;
    }
    SlotMapEntry *e = &map[ht[h]];
    if (size > e->size)
      e->size = size;
    if (it->align > e->align)
      e->align = it->align;
    if (weights)
      e->weight += weights[i];
  }

  /* Pass 2: assign new offsets downwards from spill_base.  Unweighted, in
   * the order the slots were met; weighted, coldest per byte first, so the
   * most-used slots sit nearest SP, where [sp, #imm] has its 16-bit form (up
   * to 1020).  The STRD/LDRD spill-pair peepholes test adjacency themselves. */
  int *order = tcc_malloc(sizeof(int) * (map_count > 0 ? map_count : 1));
  for (int j = 0; j < map_count; ++j)
    order[j] = j;
  if (weights)
  {
    slot_order_map = map;
    tcc_qsort(order, map_count, sizeof(int), slot_cold_first);
    slot_order_map = NULL;
  }
  int loc = spill_base;
  for (int k = 0; k < map_count; ++k)
  {
    SlotMapEntry *e = &map[order[k]];
    const int size = e->size;
    /* An explicitly aligned local keeps its alignment after compaction:
     * the slot's offset from the frame base must be a multiple of it, or
     * `&var` (and a nested function through the static chain) misaligns. */
    const int size_align = (size & (size - 1)) == 0 ? size : (size >= 8 ? 8 : RA_GPR_SLOT);
    const int eff_align = e->align > size_align ? e->align : size_align;
    loc = (loc - size) & -eff_align;
    if (loc == 0)
      loc = -eff_align;
    e->new_offset = loc;
  }
  tcc_free(order);

  /* Pass 3: rewrite each interval's stack_location through the map. */
  for (int i = 0; i < n; ++i)
  {
    LSLiveInterval *it = &ls->intervals[i];
    if (it->stack_location == 0)
      continue;

    unsigned h = SLOT_HASH(it->stack_location);
    while (ht[h] >= 0 && map[ht[h]].old_offset != (int)it->stack_location)
      h = (h + 1) & (ht_size - 1);
    if (ht[h] >= 0)
    {
      int j = ht[h];
      it->stack_location = map[j].new_offset;
      STACK_ALLOC_LOG("compact", it->vreg, map[j].new_offset, map[j].size);
    }
  }

#undef SLOT_HASH
  tcc_free(ht);
  tcc_free(map);
}

void tcc_ls_recompute_dirty_registers(LSLiveIntervalState *ls)
{
  if (!ls->live_regs_by_instruction || ls->live_regs_by_instruction_size <= 0)
    return;

  uint64_t actually_used = 0;
  for (int i = 0; i < ls->live_regs_by_instruction_size; ++i)
    actually_used |= (uint64_t)ls->live_regs_by_instruction[i];

  uint64_t callee_mask = 0;
  for (int r = 4; r <= 11; ++r)
    callee_mask |= (1ULL << r);

  uint64_t old_dirty = ls->dirty_registers;
  uint64_t non_callee = old_dirty & ~callee_mask;
  uint64_t callee_dirty = old_dirty & callee_mask;
  uint64_t callee_used = actually_used & callee_mask;
  ls->dirty_registers = non_callee | (callee_dirty & callee_used) | ls->spare_scratch_regs;
}

static uint32_t ls_interval_live_mask(const LSLiveInterval *interval, uint32_t idx)
{
  uint32_t mask = 0;
  if (interval->reg_type != LS_REG_TYPE_INT && interval->reg_type != LS_REG_TYPE_LLONG)
    return 0;
  if (interval->start <= idx && interval->end >= idx) {
    if (interval->r0 >= 0 && interval->r0 < 16)
      mask |= (1u << interval->r0);
    if (interval->r1 >= 0 && interval->r1 < 16)
      mask |= (1u << interval->r1);
  }
  return mask;
}

static const LSLiveInterval *ls_sweep_cmp_intervals;

static int ls_sweep_cmp_start(const void *a, const void *b)
{
  uint32_t sa = ls_sweep_cmp_intervals[*(const int *)a].start;
  uint32_t sb = ls_sweep_cmp_intervals[*(const int *)b].start;
  return sa < sb ? -1 : sa > sb;
}

/* Only an interval in a core register can contribute to either query.  A
 * register-less one is left out of the active list: 101_cleanup's 65536
 * address-taken locals each live in a stack slot to the end of main, and
 * walking them on every scratch query made -O0 codegen quadratic.  Codegen
 * only ever moves an interval reg->reg or reg->memory; a pass that gives a
 * register-less interval a register must clear live_sweep_valid. */
static int ls_sweep_has_core_reg(const LSLiveInterval *iv)
{
  if (iv->reg_type != LS_REG_TYPE_INT && iv->reg_type != LS_REG_TYPE_LLONG)
    return 0;
  return (iv->r0 >= 0 && iv->r0 < 16) || (iv->r1 >= 0 && iv->r1 < 16);
}

/* Advance the sweep so live_sweep_active holds exactly the register-holding
 * intervals with start <= idx <= end (idx must be >= 0). */
static void ls_sweep_advance(LSLiveIntervalState *ls, uint32_t idx)
{
  if (!ls->live_sweep_valid) {
    int n = ls->next_interval_index;
    ls->live_sweep_order = tcc_realloc(ls->live_sweep_order, sizeof(int) * (n > 0 ? n : 1));
    ls->live_sweep_active = tcc_realloc(ls->live_sweep_active, sizeof(int) * (n > 0 ? n : 1));
    for (int i = 0; i < n; ++i)
      ls->live_sweep_order[i] = i;
    ls_sweep_cmp_intervals = ls->intervals;
    tcc_qsort(ls->live_sweep_order, n, sizeof(int), ls_sweep_cmp_start);
    ls->live_sweep_count = n;
    ls->live_sweep_valid = 1;
    ls->live_sweep_pos = 0;
    ls->live_sweep_active_count = 0;
    ls->live_sweep_last_idx = -1;
  }

  if ((int)idx < ls->live_sweep_last_idx) {
    ls->live_sweep_pos = 0;
    ls->live_sweep_active_count = 0;
  }
  ls->live_sweep_last_idx = (int)idx;

  while (ls->live_sweep_pos < ls->live_sweep_count &&
         ls->intervals[ls->live_sweep_order[ls->live_sweep_pos]].start <= idx) {
    int ii = ls->live_sweep_order[ls->live_sweep_pos++];
    if (ls->intervals[ii].end >= idx && ls_sweep_has_core_reg(&ls->intervals[ii]))
      ls->live_sweep_active[ls->live_sweep_active_count++] = ii;
  }

  int kept = 0;
  for (int k = 0; k < ls->live_sweep_active_count; ++k) {
    int ii = ls->live_sweep_active[k];
    if (ls->intervals[ii].end < idx)
      continue;
    ls->live_sweep_active[kept++] = ii;
  }
  ls->live_sweep_active_count = kept;
}

uint32_t tcc_ls_compute_live_regs(LSLiveIntervalState *ls, int instruction_idx)
{
  if (instruction_idx < 0) {
    uint32_t live_regs = 0;
    for (int i = 0; i < ls->next_interval_index; ++i)
      live_regs |= ls_interval_live_mask(&ls->intervals[i], (uint32_t)instruction_idx);
    return live_regs;
  }

  ls_sweep_advance(ls, (uint32_t)instruction_idx);

  uint32_t live_regs = 0;
  for (int k = 0; k < ls->live_sweep_active_count; ++k)
    live_regs |= ls_interval_live_mask(&ls->intervals[ls->live_sweep_active[k]], (uint32_t)instruction_idx);
  return live_regs;
}

int tcc_ls_find_int_reg_holder(LSLiveIntervalState *ls, int r, int instruction_idx)
{
  int best = -1;
  if (instruction_idx >= 0) {
    ls_sweep_advance(ls, (uint32_t)instruction_idx);
    for (int k = 0; k < ls->live_sweep_active_count; ++k) {
      int ii = ls->live_sweep_active[k];
      const LSLiveInterval *iv = &ls->intervals[ii];
      if (iv->reg_type != LS_REG_TYPE_INT)
        continue;
      if (iv->addrtaken || iv->stack_location != 0)
        continue;
      if (iv->r1 >= 0 && iv->r1 < 16)
        continue;
      if (iv->r0 != r)
        continue;
      if ((int)iv->start > instruction_idx || (int)iv->end < instruction_idx)
        continue;
      if (best < 0 || ii < best)
        best = ii;
    }
  }
  return best;
}

/* True when physical register `reg` is claimed at instruction `pos` by any
 * live interval other than `skip`.  Post-RA register rewriters (move
 * coalescing, the phase-3 scratch-conflict fixup) deliberately make two
 * overlapping intervals share one register (in-place two-address ops), so a
 * single live_regs_by_instruction bit can carry two claims.  When a rewrite
 * moves one claimant away it must leave the bit set wherever another claimant
 * is still live, or the bitmap under-reports and a later rewrite allocates
 * the register on top of a live value. */
int tcc_ls_reg_held_by_other(const LSLiveIntervalState *ls, int reg, int pos, const LSLiveInterval *skip)
{
  for (int i = 0; i < ls->next_interval_index; ++i)
  {
    const LSLiveInterval *iv = &ls->intervals[i];
    if (iv == skip)
      continue;
    if (iv->stack_location != 0)
      continue;
    if (iv->r0 != reg && iv->r1 != reg)
      continue;
    if (iv->start <= (uint32_t)pos && iv->end >= (uint32_t)pos)
      return 1;
  }
  return 0;
}

/* tcc_ls_reg_held_by_other for every position of [start, end] at once:
 * held[k - start] is nonzero when another claimant holds `reg` at k (nothing
 * is held when end < start).  Returns a tcc_malloc'd array for the caller to
 * free.  A rewriter releasing a register over a whole interval asks this
 * instead of scanning every interval per position. */
uint8_t *tcc_ls_reg_held_by_other_range(const LSLiveIntervalState *ls, int reg, int start, int end,
                                        const LSLiveInterval *skip)
{
  int len = start >= 0 && end >= start ? end - start + 1 : 0;
  int *delta = tcc_mallocz(((size_t)len + 1) * sizeof(int));
  uint8_t *held = tcc_malloc((size_t)len + 1);
  for (int i = 0; i < ls->next_interval_index && len > 0; ++i)
  {
    const LSLiveInterval *iv = &ls->intervals[i];
    if (iv == skip || iv->stack_location != 0 || (iv->r0 != reg && iv->r1 != reg))
      continue;
    uint32_t lo = iv->start > (uint32_t)start ? iv->start : (uint32_t)start;
    uint32_t hi = iv->end < (uint32_t)end ? iv->end : (uint32_t)end;
    if (lo > hi)
      continue;
    delta[lo - (uint32_t)start]++;
    delta[hi - (uint32_t)start + 1]--;
  }
  for (int k = 0, c = 0; k < len; k++)
  {
    c += delta[k];
    held[k] = c != 0;
  }
  tcc_free(delta);
  return held;
}

int tcc_ls_find_free_scratch_reg(LSLiveIntervalState *ls, int instruction_idx, uint32_t exclude_regs, int is_leaf)
{
  uint32_t live_regs = exclude_regs;

  LS_DBG("  Finding scratch register at instruction %d (is_leaf=%d)", instruction_idx, is_leaf);
  LS_DBG("    Exclude regs: 0x%x", exclude_regs);

  live_regs |= (1 << 13);

  if (is_leaf)
  {
    live_regs |= (1 << 14);
  }

  live_regs |= (1 << 15);

  /* Union the precomputed per-instruction bitmap with a fresh interval scan.
   * ra_build_live_regs_bitmap deliberately OMITS any interval that carries a
   * stack_location (it assumes a spilled value does not hold a register across
   * its whole range).  That assumption is FALSE for a loop-carried value kept
   * live in a register across the loop body while also owning a spill slot
   * (r0 >= 0 AND stack_location != 0): the bitmap then under-reports that
   * register as free, and the scratch picker can hand it out, clobbering the
   * still-live value (random-C O2 wrong-code, Finding #15).  tcc_ls_compute_live_regs
   * scans the intervals directly (ignoring stack_location) and DOES report it,
   * so unioning the two is correct and strictly conservative: it can only mark
   * MORE registers live, never fewer, so it can never introduce a new clobber. */
  if (ls->live_regs_by_instruction && instruction_idx >= 0 && instruction_idx < ls->live_regs_by_instruction_size)
    live_regs |= ls->live_regs_by_instruction[instruction_idx];

  if (ls->cached_instruction_idx == instruction_idx)
    live_regs |= ls->cached_live_regs;
  else
  {
    uint32_t computed = tcc_ls_compute_live_regs(ls, instruction_idx);
    ls->cached_instruction_idx = instruction_idx;
    ls->cached_live_regs = computed;
    live_regs |= computed;
  }
  LS_DBG("    Liveness (bitmap ∪ interval-scan): 0x%x", live_regs);

  {
    const uint32_t avail_low = (~live_regs) & 0xFu;
    if (avail_low)
    {
      int reg = (int)__builtin_ctz(avail_low);
      LS_DBG("    Found scratch register R%d (from R0-R3)", reg);
      return reg;
    }
  }

  if (!(live_regs & (1u << 12)))
  {
    LS_DBG("    Found scratch register R12 (IP)");
    return 12;
  }

  if (ls->spare_scratch_regs & ~live_regs)
  {
    LS_DBG("    Found spare scratch register");
    return (int)__builtin_ctz(ls->spare_scratch_regs & ~live_regs);
  }

  if (!is_leaf && !(live_regs & (1u << 14)))
  {
    LS_DBG("    Found scratch register R14 (LR)");
    return 14;
  }

  LS_DBG("    No scratch register available");
  return PREG_NONE;
}
