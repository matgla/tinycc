# Plan: Optimizer Redesign Toward an SSA-First, Consolidated Architecture

**Goal:** Cut optimizer code size and structural complexity by **~40–55%** (targeting a reduction from **308 files / 130,335 LOC / 1,890,257 B `.text`** to **~45–65k LOC / ~0.8–1.0 MB `.text`**) while improving host & RP2350 compile speed and maintaining or improving `-O1` / `-Os` / `-O2` generated code quality.

---

## 1. Current State & Measured Anatomy (`source/opt/`)

Measured across the current tree (`605` files / `390,544` LOC total; `armv8m-tcc` `.text = 4,328,098 B` with `ENABLE_GC_SECTIONS=yes`):

| Component | Files | LOC | Host `.text` (`libopt.a`) | Share of Optimizer / Compiler |
|---|---:|---:|---:|---|
| **`source/opt/` total** | **308** | **130,335** | **1,890,257 B** | **50.9% files · 33.4% LOC · 43.7% compiler `.text`** |
| `opt/flat/` | 150 | 77,420 | — | **59.4% of optimizer LOC** |
| — `flat/memory/` | 35 | 28,198 | — | `sl_forward.c` (4,430), `sra.c` (3,293), `sret_nrvo.c` (2,545), `entry_store_prop.c` (1,850), `dead_local_slot.c` (1,273), `dse.c` (1,265) |
| — `flat/loop/` | 21 | 18,464 | — | `licm.c` (3,190), `vectorize.c` (2,602), `const_sim.c` (2,017), `iv_strength_reduction.c` (1,550), `iv_analysis.c` (1,459) |
| — `flat/scalar/` | 28 | 13,818 | — | `known_bits.c` (1,934), `value_tracking.c` (1,542), `const_call_fold.c` (1,227), `branch.c` (1,208) |
| — `flat/fusion/` | 22 | 6,412 | — | 22 tiny files (`107–803` LOC each) |
| — `flat/dce/` | 16 | 5,640 | — | 16 files (`58–1,343` LOC) |
| — `flat/cfg/` | 8 | 2,867 | — | `if_convert.c`, `jump_thread.c`, `switch_to_data.c`, etc. |
| — `flat/ipa/` | 7 | 1,764 | — | `tu_func_summary.c`, `func_write_summary.c`, `pure_via_sret.c`, `tu_dead_statics.c`, `tu_noreturn.c` |
| `opt/ssa/` | 93 | 38,892 | — | **29.8% of optimizer LOC** |
| — `ssa/scalar/` | 13 | 9,847 | — | `sccp.c` (2,228), `fold.c` (1,832), `gvn.c` (1,732), `cprop.c` (1,317) |
| — `ssa/cfg/` | 8 | 8,608 | — | `vrp.c` (4,768), `branch.c` (2,027) |
| — `ssa/memory/` | 13 | 8,320 | — | `load_cse.c` (2,522), `copy_fwd.c` (2,103), `global_addr_hoist.c` (1,460) |
| — `ssa/loop/` | 13 | 6,858 | — | `dead_loop.c` (1,360), `loop_unroll.c` (1,293), `loop_bottom_test.c` (1,230), `loop_unroll_partial.c` (1,125) |
| — `ssa/dce/` | 14 | 2,307 | — | 12 micro-passes (`55–408` LOC each) |
| — `ssa/string/` | 11 | 1,015 | — | 9 micro-passes (`59–145` LOC each) |
| — `ssa/engine/` | 4 | 1,150 | — | `driver.c`, `rewrite.c`, `stack_resolve.c`, `use_def.c` |
| `opt/{engine,framework,util,analysis,ra}` | 65 | 14,023 | — | Including `opt/ra/` (`4,397` LOC in 10 files) |

---

## 2. Structural Root Causes

1. **Four disconnected optimization drivers executing redundant work:**
   - **Stage A (`source/opt/function_pipeline.c` + `engine/pipeline_table.c`):** Flat-IR `propagation_group` (25 passes × up to 10 iterations), `entry_store_group` (3 iterations + manual cascade), `memory_group` (12 iterations with `sl_forward` + 8-iteration `kb_cascade`), `fusion`, and `late_cleanup` (19 passes).
   - **Stage B (`source/ir/regalloc_entry.c:2591–2920`):** ~16 loop transforms (`ssa:mem_init`, `reroll`, `licm`, `loop_rotate`, `loop_unroll`, `iv_strength_reduction`, `loop_unroll_partial`, `decrement_to_zero`, etc.) run on flat IR before SSA, **plus two full re-invocations of `propagation_group` mid-sequence** (`L2751`, `L2879`).
   - **Stage C (`source/opt/ssa/engine/driver.c`):** Constructs CFG + dominators + SSA + use-def chains, runs `ssa_main_passes` (31 passes × up to 5 iterations) — and maintains a near-duplicate `ssa_fallback_passes` (25 passes) for non-promotable functions — followed by `ssa_addr_reassoc_pass`, `ssa_bool_norm_pass`, and `ssa_tail_passes`.
   - **Stage D (`opt/ra/` + `ra_late_cleanup_group`):** Drops back to flat cleanup after RA (`dse`, `redundant_assign`, `inplace_arith` + `opt/ra/*.c`).
2. **Late SSA construction multiplies every flat-IR pass:**
   - Because SSA is built only inside `regalloc_entry.c`, flat passes (`sl_forward.c`, `entry_store_prop.c`, `ptr_local_fwd.c`, `sra.c`, `licm.c`, `iv_analysis.c`, `const_sim.c`) each rebuild jump-target maps, predecessor counts, DU/reachability tables, and block-boundary snapshots from scratch (`sl_forward.c` alone is 4,430 LOC / 46.8 KB `.text`).
3. **Cross-layer duplication:**
   - Constants propagate in 7+ passes (`const_var_prop`, `const_prop_tmp`, `value_tracking`, `sccp`, `cprop`, `tmp_block_const`, `gvn`).
   - Store-to-load forwarding runs in 8 passes (`entry_store_prop`, `ptr_local_fwd`, `sl_forward`, `global_sl_fwd`, `copy_source_load_fwd`, `load_cse`, `copy_fwd`, `diamond_store_fwd`).
   - Dead stores/code span 28 files across `flat/dce/`, `ssa/dce/`, and `flat/memory/` (`dead_local_slot`, `dead_lea_store`, `dead_temp_local`, `dse`, `dead_static_store`, `dead_var_store`, `dead_addrvar`).
   - Loop helpers are split across `flat/loop/` (21 files) and thin wrappers in `ssa/loop/` (13 files).
4. **Target-specific bloat compiled into all builds (`vectorize.c`):**
   - `source/opt/flat/loop/vectorize.c` (`2,602` LOC) is an x86_64 SSE2 pass; on `armv8m-tcc` it compiles down to `return 0;`, yet remains entangled in `opt/flat/loop/`.

---

## 3. Target Architecture: Consolidated SSA-First Pipeline (4 Pillars)

### Pillar 1 — Build CFG + SSA + Alias Substrate ONCE Early (`SSA-First`)

Move `sra` / `sret_nrvo` + CFG/dominators + SSA construction **to the front of `source/opt/`** (before any major optimization cascade), keep SSA live through loop transforms, and lower out of SSA only when entering register allocation:

```
Frontend IR
  └─► Early Pre-SSA Frame Prep: struct_arg_split, sret_nrvo, sra (scalarizes fields before SSA)
  └─► Build CFG + Dominators + SSA (+ lightweight MemorySSA / alias tags ONCE)
  └─► Core SSA Clean Loop (max 2–3 passes):
        InstCombine ─► SCCP ─► GVN (with CSE/pure-call/symaddr) ─► Unified MemOpt (MemorySSA+DSE) ─► VRP/Branch ─► DCE
  └─► SSA/CFG Loop Pipeline (LoopInfo shared, NO propagation_group re-runs!):
        loop_rotate ─► licm ─► loop_unroll / partial / iv_strength_reduction ─► loop_bottom_test / dec_to_zero
        └─► Targeted post-loop cleanup (InstCombine + Branch/DCE, not full 25-pass flat propagation)
  └─► Target Legalize / Fusion Pass (target hooks: ARM / x86_64) + addr_reassoc
  └─► Out-of-SSA ─► Register Allocation ─► Compact Post-RA Peepholes
```

What retires cleanly once SSA runs first:
- `flat/scalar/` constant/copy propagation redundancy (`const_var_prop`, `const_prop_tmp`, `var_tmp_fwd`, `inline_param_copy`, `redundant_var_assign`, `value_tracking`) collapses into SSA `sccp` + `InstCombine` + `gvn`.
- Multi-pass flat forwarding (`entry_store_prop`, `ptr_local_fwd`, `sl_forward`, `global_sl_fwd`, `copy_source_load_fwd`) shrinks to **`sra` + one MemorySSA-backed forwarding/DSE engine (`MemOpt`)**.

### Pillar 2 — Merge Micro-Passes into 6 Cohesive Engines (~120 files → ~20 modules)

Instead of ~110 standalone passes each scanning the IR or registering separate tables:

1. **Unified `InstCombine` / Peephole Engine** *(replaces ~40 micro-files across `flat/scalar`, `flat/fusion`, `ssa/scalar`, `ssa/string`)*:
   - Single worklist / RPO dispatcher combining `fold`, `narrow`, `reassoc`, `strength`, `bitop_const_fold`, `known_bits`, `setif_or_taut`, `cmp_offset_fold`, `bool_norm`, the 9 tiny `ssa/string/str_*.c` passes (`937` LOC total), and target-hooked 64-bit / barrel-shift / indexed-address fusions (`flat/fusion/`).
2. **Unified `GVN` + Global CSE** *(replaces `gvn`, `pure_call_cse`, `symaddr_cse`, `stackoff_addr_cse`, `dup_diamond`)*:
   - Dominator-tree value numbering handles arithmetic, pure-call results, constant symbol addresses, and equivalent diamonds uniformly.
3. **Unified `MemOpt` (Load-CSE + Forwarding + DSE)** *(replaces `sl_forward` + `entry_store_prop` + `ptr_local_fwd` + `load_cse` + `copy_fwd` + `diamond_store_fwd` + 6 `dead_*` files)*:
   - Runs over SSA + alias classes (`yf_alias`, frame-slot extents, global symbols) with one unified memory state instead of rebuilding stack/address hash tables per pass.
4. **Unified `CFGCleanup + VRP` (`cfg_simplify` + `vrp`)**:
   - Merges `flat/cfg/` (`jump_thread`, `jumpif_invert`, `bool_diamond_branch`, `abort_tail_merge`, `returnvalue_merge`, `switch_head`, `switch_to_data`) with `ssa/cfg/` (`branch`, `cmp_eq`, `switch_fold`, `guard_collapse`, `or_bool_diamond`), updating CFG/SSA incrementally.
5. **Unified `DCE` Engine** *(replaces 12 files in `ssa/dce/` + 16 files in `flat/dce/`)*:
   - One mark-and-sweep live/essential pass (`body_essential` + `dce` + unreachable block pruning + `dead_phi_cycles` + dead stores handled inside `MemOpt`).
6. **Single `LoopInfo` + Unified `opt/loop/`** *(unifies `flat/loop/` + `ssa/loop/`)*:
   - Shares loop nest, preheader, induction-variable, and trip-count analysis cleanly instead of keeping `iv_analysis` + `flat/loop/*` separate from `ssa/loop/*` shims.

### Pillar 3 — Eliminate `ssa_fallback_passes` & Duplicate Pass Lists

- In [driver.c](file:///home/mateusz/repos/yasos.zig/libs/tinycc/source/opt/ssa/engine/driver.c#L252-L278), delete `ssa_fallback_passes` (`25` entries cloning `ssa_main_passes` + separate runner). A function with no promotable locals simply has zero phi nodes (`ssa->num_phis == 0`): the exact same `ssa_main_passes` array runs cleanly by skipping `phi_simplify` when zero phis exist.
- Similarly, retire redundant `ra_late_cleanup_group` vs `late_cleanup_group` overlaps after Out-of-SSA by keeping only post-RA register-copy cleanup and branch optimization in `opt/ra/`.

### Pillar 4 — Isolate Target-Specific Passes Behind `OptTargetHooks`

- Move x86_64-only SSE2 loop vectorization (`source/opt/flat/loop/vectorize.c`, `2,602` LOC) out of shared `source/opt/` into `source/backend/arch/x86_64/`, wired via a minimal `OptTargetHooks` hook alongside `ssa_opt_arm.c` / `target_gens`.
- Keep target-specific instruction fusions (`umaal_fusion`, `smulxy_fusion`, `fma_fusion`, `barrel_shift`, `arm_fuse_*`) strictly behind target hook tables in `source/backend/arch/{arm,x86_64}/` rather than unconditionally compiled into target-independent `opt/`.

---

## 4. Phased Implementation Plan (Starting with Low-Risk Quick Wins)

| Phase | Concrete Scope | Expected Impact & Safety |
|---|---|---|
| **Phase 0: Zero-Risk Quick Wins (current IR)** | 1. Delete `ssa_fallback_passes` in `ssa/engine/driver.c` (unify onto `ssa_main_passes`).<br>2. Consolidate the `ssa/string/str_*.c` micro-files (9 files, 937 LOC) into 1 table-driven `str_builtin_fold.c`.<br>3. Move `vectorize.c` (`x86_64`) into `source/backend/arch/x86_64/` via target hook. | Immediate `-3–4k` LOC & cleaner `libopt.a`; bit-identical output (`diff_olevels`, `golden-ir`). |
| **Phase 1: Merge `DCE` & Post-SSA Cleanups** | 1. Merge `ssa/dce/` micro-files (`dead_global_stores`, `dead_overwrite_stores`, `dead_var_stores`, `stackloc_stores`, `ret_path_frame_store`, etc.) into unified `ssa_dce.c` + `ssa_store_dse.c`.<br>2. Consolidate `flat/dce/dead_*` and `flat/memory/dead_*` into one clean dead-slot/dead-store pass. | Cuts ~15–20 tiny files; measurable `.text` and compile-time reduction on `-O1`/`-O2`. |
| **Phase 2: Unify Loop Infrastructure (`opt/loop/`)** | Merge duplicate `flat/loop/` + `ssa/loop/` wrappers around one `LoopInfo` / IV substrate, replacing the two `propagation_group` re-runs in `regalloc_entry.c` with targeted SSA cleanup (`InstCombine` + `DCE`). | Eliminates repeated CFG/dom rebuilds inside `regalloc_entry.c`. |
| **Phase 3: SSA-First Pipeline Switch** | Promote CFG + SSA construction earlier (right after `sra` / `sret_nrvo`), retire overlapping flat scalar passes (`const_var_prop`, `const_prop_tmp`, `var_tmp_fwd`, `redundant_var_assign`, `value_tracking`), and converge flat forwarding (`entry_store_prop` / `ptr_local_fwd` / `sl_forward`) into `sra` + SSA `MemOpt`. | Largest cut (~50–65k LOC reduction); halves pass count and cuts device `.text` cache pressure. |
| **Phase 4: Unified `InstCombine` & `GVN`** | Fold `ssa/scalar/` + surviving `flat/fusion/` into one worklist `InstCombine` pass + unified dominator `GVN`. | Final target: ~12–15 well-scoped modules in `source/opt/`. |

### Cross-Plan Execution Order (With Today's Other Plans)
1. **Run `opt/ Phase 0–1` + [large_function_splitting.md](large_function_splitting.md)** first (simplifies `sl_forward` / `load_cse` / `sra` / `codegen.c` while keeping every behavior check bit-exact).
2. **Layer [error_message_lzss_compression.md](error_message_lzss_compression.md)** alongside `--gc-sections` for immediate `.rodata`/`.text` budget wins on RP2350.
3. **Execute `opt/ Phase 2–3` (SSA-first)** as the foundation that also makes [yasc_oop_inheritance_and_devirtualization.md](yasc_oop_inheritance_and_devirtualization.md) Tier-2/3 devirtualization clean (early SSA + `MemOpt` + `InstCombine` handles `__vptr` forwarding and `SYMREF` call folding naturally).

---

## 5. Progress & Measured Impact (`2026-12-18`)

Completed since the initial plan:
1. **DSL & pass consolidation (`222` `.c` files currently in `source/opt/`, `armv8m-source/opt/libopt.a` `.text = 1,904,954 B`, `armv8m-tcc` `.text = 5,011,114 B`):**
   - Replaced duplicated pass walkers with declarative macro DSL patterns across `flat/` and `ssa/`, merged/retired overlapping flat passes (`sdiv_pow2`, `self_copy`, `decrement_to_zero`), and consolidated SSA DCE helpers.
2. **Early SSA enabled for cyclic functions (loops) & merged onto `deliver/readonly`:**
   - Removed the `tcc_ir_cfg_has_cycle(ir)` bailout in [function_pipeline.c](file:///home/mateusz/repos/yasos.zig/libs/tinycc/source/opt/function_pipeline.c) so `run_early_ssa_stage` runs on loops too, and fixed `ssa:licm_field_ptr` ([licm.c](file:///home/mateusz/repos/yasos.zig/libs/tinycc/source/opt/flat/loop/licm.c)) when early forwarding leaves a top-tested loop header at `header_idx == 0`.
   - Merged `fix/base-fallthrough` (`FT_DIVERGES` preservation + `r7` inline-asm epilogue restore) and `exp/opt-ssa-first` into `deliver/readonly`; resolved all cycle-exposed correctness and codegen checks (`make test-ir`: **20,159 passed, 193 skipped, 2 xfailed, 0 failed**; `run-ssaopt`: **597 tests / 1,863 asserts**; `test-frontend`: **201 passed**; `test-asm`: **233 passed**).
   - **Instruction count impact (`ssa:early` ON vs `TCC_DISABLE_PASS=ssa:early`, `-ccompat` across `tests/ir_tests/*.c`):**
     - Initial baseline after enabling cycles (1,497 tests / 7,034 functions): `-O1` `-3,042` (`-1.13%`), `-O2` `+380` (`+0.14%`).
     - After resolving the `-O2` regression causes (`sccp` barrel-shift binary evaluation + empty entry-block fallthrough + `max_iterations = 7` in `driver.c`; `UNROLL_MAX_RESIDUAL_INSNS = 48` on non-table-load loops in `try_unroll_loop_ivs`):
       - **`-O1` (1,116 files / 6,682 functions):** `261,657 -> 259,418` (**`-2,239` instructions / `-0.86%`**; 535 improved, 417 worsened, 5,730 unchanged).
       - **`-O2` (1,118 files / 6,601 functions):** `260,197 -> 258,227` (**`-1,970` instructions / `-0.76%`**; 543 improved, 416 worsened, 5,642 unchanged).
   - **Delta vs `step0_base.csv` on `exp/opt-ssa-first` (`-O2`, 318 comparable tests / 2,286 common functions):** **96 improved (`-637`), 81 regressed (`+336`), 2,109 unchanged, net `-301` instructions** (`49,881` total).

---

## 6. Next Steps (From Cyclic `ssa:early` to True Single-Build SSA)

Now that `run_early_ssa_stage` delivers net instruction wins at both `-O1` and `-O2` (`-0.86%` / `-0.76%`), remaining per-function `-O2` outliers (`206_fuzz_disp_fusion_entry_store_indexed`, `277_fuzz_known_bits_switch_target_merge`, `230_fuzz_entry_store_var_runtime_array_ptr`, `263_fuzz_scratch_push_sp_offset`, `401_barrel_shl_add_setif_mask`) come from **running `ssa:early` + `ssa_deconstruct` BEFORE `sra` / `sret_nrvo` / `entry_store_prop` / `sl_forward` / `known_bits`** and `ssa:loop_unroll_midexit` threshold interactions:

1. **Step A — Frame Prep (`sret_nrvo` + `sra`) Before Early SSA, Keep SSA Persistent:**
   - Run `sret_nrvo` and `sra` *before* `run_early_ssa_stage` so aggregate copies (`311_fuzz_mla_fusion_agg_alias`, struct copies) are scalarized once before SSA instead of being split around PHI copies.
   - Measure `-O1`/`-O2` instruction counts (`-ccompat`, `tests/ir_tests/*.c`) and audit remaining `206_*` / `230_*` / `401_*` unroll interactions (`ssa:loop_unroll_midexit`).
2. **Step B — Promote Loop Passes (`opt/flat/loop/` -> Persistent SSA Loop Pipeline):**
   - Gradually move `licm`, `loop_rotate`, `loop_unroll`, `iv_strength_reduction`, and `const_sim` to consume the shared SSA/CFG directly without rebuilding flat loop state or calling `propagation_group` twice inside [regalloc_entry.c](file:///home/mateusz/repos/yasos.zig/libs/tinycc/source/ir/regalloc_entry.c).
   - Remove the redundant `ssa_deconstruct` between `run_early_ssa_stage` and the main SSA optimizer (`driver.c`), lowering out of SSA only once before RA.
3. **Step C — Address `-O2` Regression Root Causes & Retire Duplicate Flat Passes:**
   - Triage why `known_bits`, `entry_store_prop`, and non-loop PHI coalescing regressed (`277_*`, `206_*`, `244_*`, `200_*`); fold missing value/range propagation into `ssa:vrp` / `ssa:fold` / `ssa:load_cse` / `regalloc_phi`.
   - Once parity or net-win is verified at both `-O1` and `-O2`, retire redundant flat passes (`const_var_prop`, `const_prop_tmp`, `var_tmp_fwd`, `value_tracking`, `entry_store_prop` overlaps) and prune `sl_forward` toward `MemOpt`.
4. **Step D — Merge Remaining Micro-Passes & Track Metrics:**
   - Consolidate `ssa/string/str_*.c` + `ssa/dce/` + `flat/fusion/` using the macro DSL, fix `scripts/regression_disasm.py` (`--ccompat` handling for C vs YasC test files) so full-suite instruction tracking runs reliably in `libs/tinycc`, and re-verify `libopt.a` `.text` reduction.

---

## 7. Verification Gates (Required for Every Phase)

- **Bit-identity where refactoring-only (`Phase 0–1`):** `make test-golden-ir` / object comparison across `tests/ir_tests` and `scripts/regression_disasm.py`.
- **Correctness:** `make cross -j16`, `make test-ir -j16`, `make test-x86_64` (critical when moving `vectorize.c`), `make test-selfhost`, and `python3 scripts/diff_olevels.py --seeds 0-5000 --require-qemu`.
- **Code size & compile speed:** measure `size armv8m-source/opt/libopt.a`, `size armv8m-tcc`, and corpus compile time via `TCC_PASS_TIMING=1` / `-bench`.
