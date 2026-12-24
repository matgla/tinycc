# Plan: Splitting `tcc_ir_codegen_generate` and the Largest Monolithic Functions

**Goal:** Split the five largest functions in `armv8m-tcc` (totaling **191,884 B** of `.text`, ~**4.4%** of the entire host `.text` and an even larger share of hot code against the 16 KiB XIP instruction cache on RP2350) into small, cohesive phase helpers and extracted heavy-opcode handlers. This directly targets three wins:
1. **Lower register pressure and fewer spills** (especially during self-hosting with `armv8m-tcc`, where 35–53 KiB monolithic bodies produce deep stack frames and repeated callee-saved / spill reloads in loops).
2. **Smaller hot-loop I-cache footprint (XIP)** on the device: moving cold/rare paths (64-bit lowering, inline `ASM`, `-Os` outliner hooks, heavy opcode families) out-of-line lets the core instruction loop fit cleanly in cache and trims `.eh_frame` metadata.
3. **Readability, maintainability, and finer-grained `-fcallgraph-info=su` / `PASS_TIME` attribution.**

---

## 1. Baseline (Measured on `armv8m-tcc` with `ENABLE_GC_SECTIONS=yes`)

From `nm --size-sort --reverse-sort armv8m-tcc` and source inspection:

| Function | `.text` Size | File & Line Range | Lines | Root Cause of Size |
|---|---:|---|---:|---|
| `tcc_ir_codegen_generate` | `53,637 B` (`0xd185`) | `source/ir/codegen.c:4200–7688` | ~3,489 | Entire codegen pipeline (pre-scan, frame layout, dry-run gate, 3-pass loop, ~2,000-line `switch (cq->op)`, backpatch, cleanup) in one body |
| `tcc_ir_opt_sl_forward__timed` | `46,805 B` (`0xb6d5`) | `source/opt/flat/memory/sl_forward.c:995–4129` | ~3,135 | CFG/predecessor scan, `addrtaken` / `LEA` alias analysis, massive forward instruction walk, and forwarded-store DSE sharing dozens of locals |
| `sra_objects` | `35,614 B` (`0x8b1e`) | `source/opt/flat/memory/sra.c:1932–3293` | ~1,362 | Frame-unit discovery, address-TEMP provenance (`round < 8`), alias/struct-param validation, scalar promotion & IR rewrite |
| `lt_instr` | `29,550 B` (`0x736e`) | `source/ir/lifetime.c:4164–5270` | ~1,107 | Single-instruction flow-sensitive lifetime transfer function (read-only, inout, borrows, call/return rules) |
| `ssa_opt_load_cse` | `26,278 B` (`0x66a6`) | `source/opt/ssa/memory/load_cse.c:2486–2522` (+ inlined) | ~1,130 | Wrapper itself is 36 lines, but GCC inlines single-caller `static gload_process_block` (`L1480–2484`) and `lcse_linear_narrow_reloads` (`L1204–1295`) |

> **Compiler observation:** In `ssa_opt_load_cse` (and partially `lt_instr`), the binary symbol bloat comes from `-O2` automatically inlining large single-caller `static` functions (under both host GCC and self-hosted `armv8m-tcc`). When splitting hot/cold phases, use clean phase boundaries (and selective `noinline` only where single-caller fusion would recreate a mega-frame) so the compiler keeps cold/distinct phases in separate stack frames.

---

## 2. Detailed Split Plan for `tcc_ir_codegen_generate` (`source/ir/codegen.c`)

### 2.1. Shared Context (`CGState`)

Roughly 25 local variables and scratch buffers currently stay live across all phases of `tcc_ir_codegen_generate` (several duplicated in `ir->codegen_*`). Consolidate per-function state into a file-local struct:

```c
typedef struct CGState {
  TCCIRState *ir;
  int cg_peep;
  int o0_skips_dry;
  int can_skip_dry_run;
  int original_leaffunc;
  int stack_size;
  int has_stack_params;
  int has_any_op;
  int align_level;
  int align_bytes;
  int cbz_align_bytes;
  int num_return_jumps;
  int epilogue_branches;
  uint32_t extra_prologue_regs;

  /* Per-invocation arrays (mirrored to ir->codegen_* where backend helpers expect them) */
  int *return_jump_addrs;
  uint32_t *cbz_dry_mapping;
  uint16_t *dry_pool_entries;
  uint8_t *rehearsal_empty;
  int *rehearsal_prealign;
  uint8_t *rehearsal_fixed_tail;
  int *widen_plan;
  uint8_t *widen_done;
  int *jump_retarget;
  uint8_t *branch_target_reset;
  int *temp_uses;
  int temp_uses_n;
  int *used_elsewhere_refs;
  MopCache *mop_cache;
} CGState;
```

### 2.2. Phase Decomposition (5 Phase Functions + Extracted Opcode Handlers)

1. **`ir_cg_init_mappings(CGState *cg)`** *(current `L4202–4268`)*
   - Calls `tcc_ir_restamp_ldouble(ir)` and `tcc_gen_machine_rodata_anchor_reset()`.
   - Frees/reallocates `ir->ir_to_code_mapping` and conditionally `ir->orig_ir_to_code_mapping` (`0xFFFFFFFFu` sentinel).
   - Allocates `return_jump_addrs` and jump-tracking arrays.

2. **`ir_cg_prepare_frame_and_dry_gate(CGState *cg)`** *(current `L4270–5025`)*
   - Sub-steps:
     - Pre-scan calls and stack parameters (`has_stack_params`, `has_any_op`), reserving `call_nested_save_base` / `call_outgoing_base`;
     - `tail_call_only` safety guards (`L4611–4641`);
     - `TCCIR_OP_SET_CHAIN` / `INIT_CHAIN_SLOT` scan for `extra_prologue_regs` (R10);
     - Forward-branch scan (`has_forward_branch`, `L4748–4759`) and loop/inner-branch alignment marking (`align_level`, `spans`, `L4793–4890`);
     - Dry-run skip decision (`can_skip_dry_run`, `might_need_scratch`) and `-O0` fixed scratch reservation (`O0_SCRATCH_SAVE_SLOTS`);
     - Fast-skip prologue path (`if (can_skip_dry_run)`) after optional `tcc_ir_cross_jump_alloc` (`L4996–5025`).

3. **`ir_cg_run_pass(CGState *cg, int pass, int outline_planned)`** *(current `L5125–7615`)*
   - Extracts each pass (`pass == 0` discovery, `pass == 1` rehearsal, `pass == 2` real emit) into its own helper called from the 3-step loop in `tcc_ir_codegen_generate`.
   - Decomposes the pass body into three parts:
     - **`ir_cg_pass_begin(CGState *cg, CGPassState *ps, int pass)`** *(L5130–5280)* — cache resets (`imm_cache`, `strldr_cache`, `spill_cache`), `dry_run` / `rehearsal` / `-Os` outliner capture setup, `widen_plan`, and `ir_codegen_mark_orphaned_jumps` for `pass == 2`.
     - **`ir_cg_emit_insn(CGState *cg, CGPassState *ps, int i)`** *(L5290–7360)* — single-instruction lowering for `cq = &ir->compact_instructions[i]`.
     - **`ir_cg_pass_end(CGState *cg, CGPassState *ps, int pass)`** *(L7360–7615)* — Pass 0 finalization (scratch resize, `recompute_dirty_from_allocations`, `cross_jump_alloc`, `mop_cache` trim, real prologue) and Pass 1 finalization (`cbz_dry_mapping`, `tcc_gen_machine_branch_opt_analyze`, outliner plan).

4. **Thinning `switch (cq->op)` inside `ir_cg_emit_insn`** *(current `L5440–7360`)*
   Several 100–210-line inline `case` clusters keep high live-variable counts across simple operations. Extract the six largest opcode families into static helpers (`static void ir_cg_op_*(CGState *cg, CGPassState *ps, IRQuadCompact *cq, int op_i)`):
   - `ir_cg_op_mul_div_mod(...)` (`MUL`, `DIV`, `UDIV`, `IMOD`, `UMOD`, `L5448–5574`)
   - `ir_cg_op_add_sub_cmp(...)` (`ADD`, `SUB`, `CMP` with `SUBS`/`IT`/`CBZ` fusions, `L5709–5978`)
   - `ir_cg_op_load(...)` (`LOAD`, `L6070–6255`)
   - `ir_cg_op_store(...)` (`STORE`, `L6256–6352`)
   - `ir_cg_op_indexed_mem(...)` (`LOAD_INDEXED`, `STORE_INDEXED`, `L6353–6638`)
   - `ir_cg_op_assign_and_branch(...)` (`ASSIGN`, `JUMP`, `JUMPIF`, `L6714–6970`)

   Infrequent ops (`BLOCK_COPY`, `INLINE_ASM`, `SWITCH_TABLE`, `SETJMP`/`LONGJMP`) can stay as short delegations or be grouped into a cold `ir_cg_op_misc(...)` helper so the hot switch stays small with a shallow stack frame.

5. **`ir_cg_finish_and_backpatch(CGState *cg)`** *(current `L7617–7688`)*
   - Backfills `orig_ir_to_code_mapping` gaps (for `&&label`), emits epilogue / `finish_noreturn`, calls `tcc_ir_codegen_backpatch_jumps`, patches return jumps to the epilogue, and frees `CGState` buffers.

### 2.3. Critical Invariants for `codegen.c`

- **`ir->codegen_*` back-pointers:** fields such as `ir->codegen_mop_cache`, `ir->codegen_rehearsal_empty`, and `ir->codegen_dry_insn_saves` are read by codegen helpers and backend files (`arm-thumb-*.c`). Keep them attached to `ir` during `_mop` lowering and clear them on exit.
- **Pass 0 → Pass 1 transition:** Pass 0 finalization mutates `ir->ls.dirty_registers`, `stack_size`, and (via `cross_jump_alloc`) the IR itself; Pass 1 must run afterwards from the exact starting `ind` of Pass 2.
- **Inter-instruction peephole state:** `codegen_cbz_reg`, `codegen_skip_select`, `codegen_or_flag*`, `codegen_subs_subsumes_cmp`, `codegen_cas_jumpif*`, and `elided_from`/`elided_until` belong in `CGPassState` (reset per pass, preserved across consecutive instructions `i` within one pass).

---

## 3. Split Plan for the Other 4 Monolithic Functions

### 3.1. `tcc_ir_opt_sl_forward__timed` (`source/opt/flat/memory/sl_forward.c:995–4129`, `46,805 B`)

Separates cleanly into four phases over a `SlFwdCtx` state struct (`hash_table[128]`, `entries`, `pred_count`, `fwd_stores`, `VregWriteTracker`):
1. **`sl_fwd_collect_cfg_info(SlFwdCtx *ctx)`** *(L1048–1160)* — computes `pred_count` and `actual_targets` bitmask (branches, `INLINE_ASM` goto targets, `SWITCH_TABLE`) plus initial `is_jump_target` cleanup.
2. **`sl_fwd_analyze_addrtaken_and_lea(SlFwdCtx *ctx)`** *(L1160–1605)* — discovers `addrtaken` variables, builds the `LEA`-to-local alias map, and initializes YasOS alias facts (`yf`).
3. **`sl_fwd_walk_instructions(SlFwdCtx *ctx)`** *(L1608–3990)* — main forward pass, split further by opcode role:
   - helper for join snapshots / jump-target merges;
   - helper for `LOAD` matching (full, partial, 64-bit split, post-inc) against `StoreEntry`;
   - helper for `STORE` insertion & invalidation on `STORE` / `CALL` / `INLINE_ASM`.
4. **`sl_fwd_dse_forwarded_stores(SlFwdCtx *ctx)`** *(L3995–4129)* — eliminates dead forwarded stores tracked in `fwd_stores[]` and frees snapshots.

### 3.2. `sra_objects` (`source/opt/flat/memory/sra.c:1932–3293`, `35,614 B`)

Splits into 4 phases operating on a shared `SraCtx` (`SraUnit *u`, `nu`, `defs`/`def_idx`/`toff`/`tfrom`/`troot`/`tbad`, `smask`, `whole[]`):
1. **`sra_collect_addr_temps(SraCtx *ctx)`** *(L1960–2075)* — counts TEMP definitions and iterates `LEA`/`ASSIGN`/`ADD` offset propagation (`round < 8`).
2. **`sra_propagate_value_types_and_bounds(SraCtx *ctx)`** *(L2076–2405)* — value-type/width dataflow and `sra_struct_param` argument matching.
3. **`sra_validate_units_and_plan_splits(SraCtx *ctx)`** *(L2406–2940)* — validates every access against `SraUnit` extents, records disqualification reasons (`sra_whys`), and selects units for field splitting or whole-word promotion (`whole[]`).
4. **`sra_rewrite_ir(SraCtx *ctx)`** *(L2941–3293)* — rewrites loads/stores/split params to scalar vregs and frees `SraCtx` allocations.

### 3.3. `lt_instr` (`source/ir/lifetime.c:4164–5270`, `29,550 B`)

Called per IR instruction in `-Wlifetime` / `yasc` safety analysis. Can be split into 4 focused transfer helpers without changing flow-sensitive semantics:
1. **`lt_instr_check_deref_and_ro(LtCtx *c, int i, const LtOpInfo *op)`** *(L4193–4257)* — null-dereference checks, `inout` write tracking, and `read-only` diagnostics (`c->tro`).
2. **`lt_instr_transfer_aliases(LtCtx *c, int i, const LtOpInfo *op)`** — alias/borrow propagation across `ASSIGN`, `LEA`, `LOAD`, `STORE`.
3. **`lt_instr_transfer_call(LtCtx *c, int i, const LtOpInfo *op)`** — `FUNCPARAMVAL`/`FUNCCALL*` validation (`out`/`keep`/borrowed return tracking and post-call invalidations).
4. **`lt_instr_transfer_nullability_and_return(LtCtx *c, int i, const LtOpInfo *op)`** — nullability/init state updates and `RETURNVALUE` checks.

### 3.4. `ssa_opt_load_cse` (`source/opt/ssa/memory/load_cse.c:1480–2522`, `26,278 B`)

The symbol size here comes almost entirely from GCC inlining the ~1,004-line single-caller `gload_process_block` (`L1480–2484`) into `ssa_opt_load_cse` (`L2486–2522`):
1. Break the per-instruction loop inside `gload_process_block` into:
   - `gload_handle_load(...)` (local, global, and indexed load matching),
   - `gload_handle_store(...)` (insertion and targeted invalidation via `iload_kill_*` / `tcc_ir_yf_alias_*`),
   - `gload_handle_call_or_barrier(...)` (pure-call preservation vs full clobber).
2. Keep `lcse_linear_narrow_reloads` and `gload_process_block` in separate stack frames rather than collapsing the entire CFG walk into `ssa_opt_load_cse`.

---

## 4. Rollout Order and Verification Gates

Recommended incremental order (one file / PR per step, keeping refactoring strictly behavior-preserving):

1. **Step 1 (`load_cse.c` + `lt_instr`):** lowest semantic risk; immediately measures stack-frame and symbol-size wins.
2. **Step 2 (`sra.c`):** introduce `SraCtx` and 4 phases; verify with IR suite + fuzz sweep.
3. **Step 3 (`sl_forward.c`):** introduce `SlFwdCtx` and 4 phases; verify DSE correctness and `-O2` compile speed.
4. **Step 4 (`codegen.c`):** introduce `CGState` / `CGPassState`, phase helpers, and 6 opcode-family handlers; enforce **bit-for-bit output equivalence** across the `tests/ir_tests` corpus before and after the split.

**Verification gates after each step:**
- `python3 scripts/gen_unity.py --check` (`make unity` if new files or conflicting static symbols are introduced)
- `make cross -j16` (clean build under `-Wall -Werror -Wunused-function`)
- `make test-frontend test-asm test-linker test-selfhost`
- `make test-ir -j16`
- Size & stack audit: `nm --size-sort --reverse-sort armv8m-tcc | head -n 20` and `-fstack-usage` / `make test-selfhost-qemu` comparison.
