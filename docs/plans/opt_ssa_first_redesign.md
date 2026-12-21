# Plan: Optimizer Redesign Toward an SSA-First, Consolidated Architecture

**Goal:** Cut optimizer code size and structural complexity by **~40–55%** (toward **~45–65k LOC / ~0.8–1.0 MB `.text`**) while improving host & RP2350 compile speed and maintaining or improving `-O1` / `-Os` / `-O2` generated code quality.

---

## 1. Current State & Measured Anatomy (`deliver/readonly` @ `aeb2e1ffc3`)

Measured across `source/opt/` right after merging `exp/opt-ssa-first` and `fix/base-fallthrough` onto `deliver/readonly` (`armv8m-tcc` `.text = 5,011,538 B`, `.data = 2,396 B` with `ENABLE_GC_SECTIONS=yes`):

| Component | Total Files (`.c` / `.h`) | LOC | Notes |
|---|---:|---:|---|
| **`source/opt/` total** | **293 (`223` / `70`)** | **133,344** | **`libopt.a` `.text = 1,905,347 B` (~38.0% of `armv8m-tcc` `.text`)** |
| `opt/flat/` | 147 (`132` / `15`) | 78,029 | **58.5% of optimizer LOC** |
| — `flat/memory/` | 35 (`35` / `0`) | 28,561 | `sl_forward.c`, `sra.c`, `sret_nrvo.c`, `entry_store_prop.c`, `dead_local_slot.c`, `dse.c` |
| — `flat/loop/` | 20 (`20` / `0`) | 18,592 | `licm.c`, `vectorize.c`, `const_sim.c`, `iv_strength_reduction.c`, `iv_analysis.c` |
| — `flat/scalar/` | 26 (`26` / `0`) | 13,261 | `known_bits.c`, `value_tracking.c` (since retired), `const_call_fold.c`, `branch.c` |
| — `flat/fusion/` | 22 (`22` / `0`) | 6,730 | Target/generic idioms (`barrel_shift.c`, `disp.c`, `pack64.c`, etc.) |
| — `flat/dce/` | 16 (`16` / `0`) | 5,742 | 16 flat DCE / cleanup passes |
| — `flat/cfg/` | 8 (`8` / `0`) | 2,964 | `if_convert.c`, `jump_thread.c`, `switch_to_data.c`, etc. |
| — `flat/ipa/` | 7 (`5` / `2`) | 1,815 | `tu_func_summary.c`, `func_write_summary.c`, `pure_via_sret.c`, `tu_dead_statics.c`, `tu_noreturn.c` |
| `opt/ssa/` | 80 (`52` / `28`) | 40,618 | **30.5% of optimizer LOC** |
| — `ssa/scalar/` | 14 (`12` / `2`) | 10,297 | `sccp.c`, `fold.c`, `gvn.c`, `cprop.c`, `reassoc.c`, `narrow.c`, etc. |
| — `ssa/memory/` | 13 (`9` / `4`) | 8,729 | `load_cse.c`, `copy_fwd.c`, `global_addr_hoist.c`, `deref_indexed.c`, etc. |
| — `ssa/cfg/` | 8 (`8` / `0`) | 8,722 | `vrp.c`, `branch.c`, `phi.c`, `guard_collapse.c`, etc. |
| — `ssa/loop/` | 13 (`12` / `1`) | 7,445 | `dead_loop.c`, `loop_unroll.c`, `loop_bottom_test.c`, `loop_unroll_partial.c`, etc. |
| — `ssa/dce/` | 8 (`6` / `2`) | 2,128 | Consolidated from 14 files (`dce.c`, `var_liveness.c`, `dead_phi_cycles.c`, etc.) |
| — `ssa/engine/` | 4 (`4` / `0`) | 1,567 | `driver.c`, `rewrite.c`, `stack_resolve.c`, `use_def.c` |
| — `ssa/string/` | 3 (`1` / `2`) | 705 | Consolidated from 11 files into `const_string_fold.c` |
| `opt/{engine,framework,util,analysis,ra,root}` | 66 (`39` / `27`) | 14,697 | `opt/ra/` (`10` `.c`, `4,264` LOC), `opt/util/` (`14` `.c`, `3,760` LOC), `opt/engine/` (`8` `.c`, `1,374` LOC), `opt/framework/` (`9` files, `769` LOC), `opt/analysis/` (`5` `.c`, `1,496` LOC), plus `function_pipeline.c` (`914` LOC) |

---

## 2. Remaining Structural Bottlenecks

Several Phase 0/1 quick wins are now landed (`ssa_fallback_passes` removed via mode masks in [driver.c](file:///home/mateusz/repos/yasos.zig/libs/tinycc/source/opt/ssa/engine/driver.c), `ssa/string/` folded into [const_string_fold.c](file:///home/mateusz/repos/yasos.zig/libs/tinycc/source/opt/ssa/string/const_string_fold.c), `ssa:early` enabled on cycles in [function_pipeline.c](file:///home/mateusz/repos/yasos.zig/libs/tinycc/source/opt/function_pipeline.c), and several redundant flat passes retired). Four structural sources of bloat remain:

1. **Two full SSA build/deconstruct round-trips per function:**
   - **Stage A (`function_pipeline.c`):** Runs `run_early_ssa_stage` (`ssa:early`), immediately calls `ssa_deconstruct`, and only **after** deconstructing runs flat `sret_nrvo`, `sra`, `propagation_group`, `entry_store_group`, `memory_group`, `fusion`, and `late_cleanup`.
   - **Stage B (`regalloc_entry.c`):** Runs flat loop passes (`ssa:reroll`, `ssa:licm`, `ssa:loop_rotate`, `ssa:licm_field_ptr`, `ssa:loop_unroll`, `ssa:iv_strength_reduction`, etc.) plus two extra calls to flat `propagation_group`.
   - **Stage C (`regalloc_entry.c` + `driver.c`):** Rebuilds CFG, dominators, and SSA a second time to run `tcc_ir_ssa_opt_run` (`max_iterations = 7`), then deconstructs into `opt/ra/` and `ra_late_cleanup_group`.
2. **Flat IR still dominates optimizer size (`78,029` LOC / 58.5%):**
   - Flat passes (`sl_forward.c`, `entry_store_prop.c`, `ptr_local_fwd.c`, `sra.c`, `licm.c`, `iv_analysis.c`, `const_sim.c`) still rebuild CFG/reachability/snapshot tables from scratch because SSA is deconstructed before them and rebuilt after loops.
3. **Cross-layer pass overlap:**
   - Scalar constant/known-bits tracking still runs in both `flat/scalar/` (`known_bits.c`, `value_tracking.c`) and `ssa/{scalar,cfg}/` (`sccp.c`, `fold.c`, `vrp.c`).
   - Store-to-load forwarding still spans `flat/memory/` (`entry_store_prop`, `ptr_local_fwd`, `sl_forward`, `global_sl_fwd`) and `ssa/memory/` (`load_cse`, `copy_fwd`, `diamond_store_fwd`).
   - Dead stores/slots remain split across `flat/dce/` (16 files) and `flat/memory/dead_*`.
4. **Target-specific code inside shared `source/opt/`:**
   - ARM/target fusion micro-passes remain directly inside `source/opt/` instead of behind `OptTargetHooks`.

---

## 3. Target Architecture: Consolidated SSA-First Pipeline (4 Pillars)

### Pillar 1 — Build CFG + SSA + Alias Substrate ONCE Early (`SSA-First`)

Move `sret_nrvo` / `sra` + CFG/dominators + SSA construction **to the front of `source/opt/`**, keep SSA persistent through loop transforms, and lower out of SSA only once when entering register allocation:

```
Frontend IR
  └─► Early Pre-SSA Frame Prep: struct_arg_split, sret_nrvo, sra (scalarizes aggregates before SSA)
  └─► Build CFG + Dominators + SSA (+ lightweight MemorySSA / alias tags ONCE)
  └─► Core SSA Clean Loop:
        InstCombine ─► SCCP ─► GVN (CSE/pure-call/symaddr) ─► Unified MemOpt (MemorySSA+DSE) ─► VRP/Branch ─► DCE
  └─► SSA/CFG Loop Pipeline (LoopInfo shared, NO propagation_group re-runs):
        loop_rotate ─► licm / licm_field_ptr ─► loop_unroll / partial / iv_strength_reduction ─► loop_bottom_test / dec_to_zero
        └─► Targeted post-loop cleanup (InstCombine + Branch/DCE)
  └─► Target Legalize / Fusion Pass (OptTargetHooks: ARM / x86_64) + addr_reassoc
  └─► Out-of-SSA ─► Register Allocation ─► Compact Post-RA Peepholes
```

### Pillar 2 — Merge Micro-Passes into 6 Cohesive Engines

1. **Unified `InstCombine` / Peephole Engine:** Combine `fold`, `narrow`, `reassoc`, `strength`, `bitop_const_fold`, `setif_or_taut`, `cmp_offset_fold`, `bool_norm`, `known_bits` value tracking, and generic `flat/fusion/` reductions into one worklist dispatcher.
2. **Unified `GVN` + Global CSE:** Fold `gvn`, `pure_call_cse`, `symaddr_cse`, `stackoff_addr_cse`, and `dup_diamond` over one dominator-tree walk.
3. **Unified `MemOpt` (Load-CSE + Forwarding + DSE):** Converge `sl_forward`, `entry_store_prop`, `ptr_local_fwd`, `load_cse`, `copy_fwd`, and `diamond_store_fwd` + dead-store elimination onto shared alias/frame extents.
4. **Unified `CFGCleanup + VRP`:** Merge `flat/cfg/` (`jump_thread`, `jumpif_invert`, `if_convert`, `returnvalue_merge`, `switch_head`, `switch_to_data`) with `ssa/cfg/` (`branch`, `cmp_eq`, `guard_collapse`, `vrp`), updating CFG/SSA incrementally.
5. **Unified `DCE` Engine:** Consolidate remaining `flat/dce/` (16 files) and `flat/memory/dead_*` with `ssa/dce/` (6 `.c` files).
6. **Single `LoopInfo` + Unified `opt/loop/`:** Unify `flat/loop/` (`20` files) and `ssa/loop/` (`12` `.c` files) onto one SSA-aware `LoopInfo` / IV substrate.

### Pillar 3 — Keep One Pass Table & Post-RA Cleanup

- `ssa_fallback_passes` is already deleted and unified into mode-masked `ssa_main_passes` in [driver.c](file:///home/mateusz/repos/yasos.zig/libs/tinycc/source/opt/ssa/engine/driver.c); next, trim redundant `ra_late_cleanup_group` vs `late_cleanup_group` overlaps once out-of-SSA runs only once.

### Pillar 4 — Isolate Target-Specific Passes Behind `OptTargetHooks`

- ~~Move~~ (done) x86_64-only `source/opt/flat/loop/vectorize.c` into `source/backend/arch/x86_64/` behind a minimal target hook.
- Keep target-specific instruction fusions (`umaal_fusion`, `smulxy_fusion`, `fma_fusion`, `barrel_shift`, `arm_fuse_*`) under `source/backend/arch/{arm,x86_64}/` hook tables rather than unconditional shared `source/opt/` dependencies.

---

## 4. Phased Implementation Plan & Status

| Phase | Concrete Scope & Status | Impact & Gate |
|---|---|---|
| **Phase 0: Quick Wins (mostly DONE)** | - **[DONE]** Unify `ssa_fallback_passes` onto `ssa_main_passes` (`SM_MAIN`/`SM_FB`/`SM_EARLY`/`SM_BOTH`).<br>- **[DONE]** Consolidate `ssa/string/` (11 files → 1 `.c` [const_string_fold.c](file:///home/mateusz/repos/yasos.zig/libs/tinycc/source/opt/ssa/string/const_string_fold.c), 705 LOC).<br>- **[DONE]** Enable `run_early_ssa_stage` on cycles and fix `licm_field_ptr` (`header_idx == 0`) / SCCP barrel-shift / `-O2` unroll caps.<br>- **[DONE]** Move x86_64-only `vectorize.c`, `sum_idiom.c` and `vloop.h` into `source/backend/arch/x86_64/` (`x86_64-vectorize.c`, `x86_64-sum-idiom.c`, `x86_64-vloop.h`); `opt.h` declares them only under `TCC_TARGET_X86_64` and `function_pipeline.c` calls them behind that guard (x86 objects byte-identical at `-O1`/`-O2`, ARM instruction counts unchanged). | Cleaner `driver.c`; `-O1` `-0.86%`, `-O2` `-0.76%` instructions; full suite green. |
| **Phase 1: Merge `DCE` & Dead-Store Cleanups (in progress)** | - **[DONE]** Consolidated `ssa/dce/` (14 → 8 files) and retired `sdiv_pow2`, `self_copy_elim`, `decrement_to_zero`, `cmp_expr_fold`, `inline_param_copy`.<br>- **[TODO]** Merge overlapping `flat/dce/` (16 files) and `flat/memory/dead_*` into one dead-slot/dead-store pass. | Shrinks `libopt.a` `.text` and compile time at `-O1`/`-O2` with bit-identical output on refactoring steps. |
| **Phase 2: Frame Prep Before Early SSA & Persistent Loop SSA** | 1. Run `sret_nrvo` + `sra` **before** `run_early_ssa_stage` so struct/array aggregates scalarize once before SSA instead of being split across PHI copies (`311_fuzz_mla_fusion_agg_alias`).<br>2. Move loop passes (`licm`, `loop_rotate`, `loop_unroll`, `iv_strength_reduction`, `const_sim`) onto persistent SSA/CFG; drop the mid-pipeline `ssa_deconstruct` and the two `propagation_group` re-runs in [regalloc_entry.c](file:///home/mateusz/repos/yasos.zig/libs/tinycc/source/ir/regalloc_entry.c). | Removes duplicate CFG/dom/SSA rebuilds and closes remaining `-O2` per-function outliers (`206_*`, `230_*`, `263_*`, `401_*`). |
| **Phase 3: Retire Overlapping Flat Scalar & Forwarding Passes** | 1. Fold remaining `known_bits` (`277_*`), `value_tracking`, and `entry_store_prop` gaps into `ssa:vrp` / `ssa:fold` / `ssa:load_cse`.<br>2. Retire redundant `flat/scalar/` propagation passes (`const_var_prop`, `const_prop_tmp`, `var_tmp_fwd`, `redundant_var_assign`, `value_tracking`) and converge `entry_store_prop` / `ptr_local_fwd` / `sl_forward` into `sra` + SSA `MemOpt`. | Largest LOC cut (`~40–60k` LOC reduction) and faster compilation on device & host. |
| **Phase 4: Unified `InstCombine` / `GVN` / `CFGCleanup` & Metrics** | 1. Merge `ssa/scalar/` + generic `flat/fusion/` into worklist `InstCombine` and dominator `GVN`.<br>2. Fix `scripts/regression_disasm.py` (`--ccompat` handling across `tests/ir_tests/*.c`) for continuous full-suite tracking. | Final target: ~12–15 cohesive modules in `source/opt/`. |

### Cross-Plan Execution Order
1. **Execute `opt/` Phase 0–1 completion (`vectorize.c` + `flat/dce`/`dead_*`) alongside [large_function_splitting.md](large_function_splitting.md)** (`sl_forward`, `load_cse`, `sra`, `codegen.c`).
2. **Layer [error_message_lzss_compression.md](error_message_lzss_compression.md)** alongside `--gc-sections` for immediate `.rodata`/`.text` budget wins on RP2350.
3. **Execute `opt/` Phase 2–3 (persistent SSA-first)** as the foundation for [yasc_oop_inheritance_and_devirtualization.md](yasc_oop_inheritance_and_devirtualization.md) Tier-2/3 devirtualization (`__vptr` forwarding + `SYMREF` call folding).

---

## 5. Measured Progress (`2026-12-18`, `deliver/readonly` @ `aeb2e1ffc3`)

1. **DSL consolidation & dead-pass retirement:**
   - Replaced duplicated pass walkers with macro DSL patterns across `flat/` and `ssa/`, shrinking `source/opt/` to **293 files (`223` `.c`, `70` `.h`), `133,344` LOC**, `libopt.a` `.text = 1,905,347 B`.
   - Retired `ssa_fallback_passes`, `ssa/string/` micro-files (11 → 3), `sdiv_pow2`, `self_copy_elim`, `decrement_to_zero`, `cmp_expr_fold`, and `inline_param_copy`.
2. **Cyclic `ssa:early` landed and verified green:**
   - Enabled `run_early_ssa_stage` on loops ([function_pipeline.c](file:///home/mateusz/repos/yasos.zig/libs/tinycc/source/opt/function_pipeline.c)), added SCCP barrel-shift evaluation + empty-B0 fallthrough + `max_iterations = 7` ([sccp.c](file:///home/mateusz/repos/yasos.zig/libs/tinycc/source/opt/ssa/scalar/sccp.c), [driver.c](file:///home/mateusz/repos/yasos.zig/libs/tinycc/source/opt/ssa/engine/driver.c)), capped non-table-load unrolling (`UNROLL_MAX_RESIDUAL_INSNS = 48` in [loop_unroll.c](file:///home/mateusz/repos/yasos.zig/libs/tinycc/source/opt/flat/loop/loop_unroll.c)), and fixed `ssa:licm_field_ptr` for `header_idx == 0` ([licm.c](file:///home/mateusz/repos/yasos.zig/libs/tinycc/source/opt/flat/loop/licm.c)).
   - Merged `fix/base-fallthrough` and `exp/opt-ssa-first` onto `deliver/readonly`:
     - `make test-ir`: **20,159 passed, 193 skipped, 2 xfailed, 0 failed**.
     - `run-ssaopt`: **597 tests, 1,863 asserts, 0 failed**.
     - `test-frontend`: **201 passed** · `test-asm`: **233 passed** · `scripts/gen_unity.py --check`: **up to date (407 sources → 53 groups)**.
     - `scripts/diff_olevels.py --seeds 0-2000 --require-qemu`: **2,001 seeds checked, 0 divergences** (`-O0`/`-O1`/`-O2`).
   - **Instruction count impact (`ssa:early` ON vs `TCC_DISABLE_PASS=ssa:early`, `-ccompat` across `tests/ir_tests/*.c`):**
     - Initial cyclic baseline: `-O1` `-3,042` (`-1.13%`), `-O2` `+380` (`+0.14%`).
     - Current (`-O2` regressions resolved):
       - **`-O1` (1,116 files / 6,682 functions):** `261,657 -> 259,418` (**`-2,239` instructions / `-0.86%`**; 535 improved, 417 worsened, 5,730 unchanged).
       - **`-O2` (1,118 files / 6,601 functions):** `260,197 -> 258,227` (**`-1,970` instructions / `-0.76%`**; 543 improved, 416 worsened, 5,642 unchanged).
     - `02_stack_budget.c` (`-O2`): `checksum_big` stack frame improved `2,064 B -> 2,056 B` (`-8 B`).

### Phase 2.1 experiment (`2026-12-18`, `feat/opt-ssa-phase2`): `sret_nrvo` + `sra` before `ssa:early` — NOT adopted

Instruction counts over `tests/ir_tests/*.c` (1,444 files, `-ccompat`, vs. `217ab10e1a`):

| Variant | `-O1` | `-O2` |
|---|---:|---:|
| Move only (`sra` just before `ssa:early`, none after) | `+309` (46 better / 67 worse) | `+273` |
| Run before `ssa:early` **and** again in `ssa_regalloc_entry` (SRA var range merged) | `-31` | `-5` |

- Moving alone regresses: passes between early SSA and stage C (`propagation_group`, `sl_forward`, inlined struct returns) expose aggregates `sra` still needs (`890_inline_multi3`, `bug_inline_struct_return_member_arg`, `504_sra_wide_doubleword_fields`).
- Running twice is size-neutral but breaks two codegen tests (`test_sret_zero_fill_is_dead`: 44 vs 42 stored bytes, DSE lock lost; `test_orphaned_jump_dropped_and_exit_inverted` at `-O1/-O2/-Os`: a hop over dead code stays).
- Conclusion: the early-SRA step does not pay off on its own. Do it together with Phase 2.2 (persistent SSA through loops) so the later `sra` rerun disappears, or make `sra` SSA-aware first.
- Pre-existing failures on `217ab10e1a` (unrelated): `1012_asm_conditional_vcvt`, `1060_asm_vcvt_directed_rounding_odd_sreg` (`vmov.gp_sp` no variant), `test_mem_eql_entry_shape`; `make -C tests/unit` does not build (`objsize_fact_ir` undeclared in `test_tccgen.c`).

### Phase 3, first step (`2026-12-18`, `feat/opt-ssa-phase2`): a prep before the only early SSA construction

`run_ssa_prep_passes` (group `ssa_prep`, one round, `-O1` up) resolves what SSA construction cannot see through: `&local` pointers,
frame-slot forwarding, expanded small `mem*` calls, `__builtin_unreachable` branches. After it, the early SSA stage does the folding that
those entries of the flat `propagation` group did.

- **Retired (source deleted):** `value_tracking` (1,552 LOC), `const_agg_fold`, `add_reassoc`, `stack_bool`, `redundant_assign`. The
  `propagation` table also lost `dce` and `const_prop_tmp`, the later groups their `stack_bool`, `redundant_assign` and `dce` entries.
- **`propagation` is now** what must see the result of early SSA: `uninit_ub`, `const_local_table`, `yf_promote`, `ptr_local_fwd` (second run),
  `const_var_prop`, `symref_prop`, `global_init`, `global_sl_fwd`, `known_bits`, `string_calls`, `mem_inline`, `switch_collapse`, `setif_fuse`.
- **Moved into SSA:** constant folding of runtime helper calls (`ssa:bitop_const_fold` with the table in `opt/util/helper_eval.c`).
- `ptr_local_fwd` follows the pre-SSA spelling of an inlined `&v` argument (`T <-- &V; P <-- T [STORE]`).

Against the code before this phase (5,016 files of `tests/ir_tests` and gcc.c-torture, `-ccompat`):

| | `-O0` | `-O1` | `-O2` | `-Os` |
|---|---:|---:|---:|---:|
| `.text` bytes of the corpus (2.6-2.7 MB) | - | `-7,266` | `-8,362` | `-7,926` |
| files better / worse | - | 180 / 93 | 181 / 97 | 178 / 109 |
| compile cost (instructions, every 6th file) | `-0.01%` | `-0.45%` | `-0.29%` | `-0.30%` |

The host `armv8m-tcc` `.text` shrinks by 35,776 B.

What was tried and not kept: `symref_prop` + `global_init` inside the early SSA loop (`-3.8 KB` at `-O1`, against `-6.5 KB` right after it); a second
SSA round after the prep (about `-2 KB` more for `+7%` compile cost).

**Known losses:** `20040709-1` (bit-field read-modify-write chains; recovered in the third step below),
`237_fuzz_bitfield_gcc_o2_miscompile` (a constant loop `const_sim` no longer runs), `scal-to-vec2`.

Pass order had been hiding wrong code in `param_home_fwd`, `licm`, `sl_forward`, `var_liveness` and `const_prop_tmp` (fixed in the commit before
this one). Expect the same when the next group moves: disable one pass at a time over the corpora first.

### Phase 3, second step (`2026-12-20`, `feat/opt-ssa-phase2`): `entry_store` onto SSA

`ssa:slot_const` (`ssa/memory/slot_const.c`) does what the flat `entry_store` pass did: a read of a frame slot takes the constant of its
last write W when the object does not escape, W dominates the read, and every other overlapping write strictly dominates W. It runs in
both SSA stages, uses dominance instead of "the entry block", and shares the address walk of `stack_deref_fold`
(`ssa_opt_resolve_frame_addr`).

- **Retired (source deleted):** `entry_store` (about 1,650 LOC), the `entry_store_prop` group with `esp_cleanup`, and `redundant_loop_check`.
  `param_home_fwd`, which shared the file, is now `flat/memory/param_home_fwd.c`.
- **Wrong code this removed or fixed:** the three open `entry_store` reports that still reproduced (a computed goto, an asm output, a long
  chain of pointer copies), and `dse` deleting stores through `&t[2]` with a negative run-time index. An address one past the end of an
  object also belongs to that object: `tcc_ir_frame_addr_extent` gives both, and `dse`, `sccp` and `dead_local_slot` use it.
- **Tool:** `scripts/pass_ablation.py` compiles the corpus with one pass or group off at a time and compares the allocated bytes.

Against the code before this step (5,445 files of `tests/ir_tests` and gcc.c-torture, `-ccompat`):

| | `-O1` | `-O2` | `-Os` |
|---|---:|---:|---:|
| allocated bytes of the corpus (25.5 MB) | `-6,248` | `-6,194` | `-6,246` |
| compile cost (instructions, every 6th file) | `+0.53%` | `+0.54%` | `+0.51%` |

`-O0` reads `+0.17%` in the same run although none of this runs there; it is spread over preprocessor functions nobody touched, so about that
much of each column is probably the host compiler's inlining. `slot_const` itself is about `0.2%` at `-O2`. The host `armv8m-tcc` `.text`
shrinks by 21,872 B.

**Known losses:** `190_fuzz_mach_mod` and `206_fuzz_disp_fusion` (constants reach the early SSA stage later), `924_long_double_x87`,
`1051_c23_attrs` and `pr47150` (no object is recorded for a `_Complex` call temporary, so `dse` keeps more stores).

### Phase 3, third step (`2026-12-20`, `feat/opt-ssa-phase2`): store-to-load forwarding onto SSA, `sl_forward` retired

`ssa:slot_const` now forwards every value a frame slot can give back, not only constants, and `ssa:fold` reads bit-fields back itself.

- **`ssa:slot_const`:** registers with one definition and unassigned parameters; narrow reads as `AND`/`UBFX`/`SBFX`/`SHR`/`SAR` of the stored
  register; slots whose object escapes, within a block up to the next call or unknown store; a store at a run-time index is an unknown write;
  float/integer puns of constants and, under the soft-float ABI, of 64-bit registers; later stores that cannot come back to the read do not
  count; a `-fyasc-facts` parameter that does not escape is a write at its call. A register is carried within one run of blocks with a single
  predecessor each, a parameter or 64-bit value only up to the next call.
- **`ssa:fold`:** a demanded-bits walk (`fold_demanded_source`) reads a field back out of the word it was inserted into.
- **Retired (source deleted):** `sl_forward` (about 3,600 LOC; its three runs: `ssa_prep`, `memory`, after the late unroll), `bf_insert_extract`,
  `ssa:slfwd_post_unroll`, `memory/setif_fuse`. `yf_promote` and `global_sl_fwd`, which shared the file, have files of their own.
- **After the late unroll** `slot_const` ran once more on the code out of SSA. Gone since Phase 2.2 below.
- **`ssa:cprop`:** a whole-register copy of a parameter goes whatever the signedness of its two ends.
- **The `memory` group is one pass:** `cmp_field_fuse`, one round, no trigger.
- **Wrong code this removed:** the five open `sl_forward` reports (computed goto, a partial store over a float, a temp with two `LEA`
  definitions, `TEST_ZERO` of a narrow slot, narrow demand past a branch); `bug_slot_forward_unseen_paths.c` keeps their programs.

Against the end of the second step (5,451 files of `tests/ir_tests` and gcc.c-torture, `-ccompat`):

| | `-O0` | `-O1` | `-O2` | `-Os` |
|---|---:|---:|---:|---:|
| allocated bytes of the corpus (25.5 MB) | - | `-5,134` | `-5,996` | `-5,962` |
| compile cost (instructions, every 6th file) | `+0.09%` | `-0.45%` | `-0.51%` | `-0.46%` |

**Known losses:** `341_fuzz_add_reassoc_stack_slot_alias` (`+128 B`), `20040709-2`/`-3` (`+100 B`, struct copies of bit-fields), `scal-to-vec3`.

### Phase 3, fourth step (`2026-12-20`): entries that no longer pay

`pass_ablation.py` over every remaining entry, then over the idle ones together (alone they cover for each other: all twelve off cost
2.1-4.3 KB). Nine go for `+18`/`+106`/`-18` B at `-O1`/`-O2`/`-Os` and
`-0.43%`/`-0.44%`/`-0.43%` compile cost (instructions over all 5,452 files; a sample of every 6th file overstated it at `-0.9%`):

- **Source deleted:** `cmp_field_fuse`, `dead_var_store`, `ssa:or_bool_diamond`. Five open wrong-code reports against them close
  (`bug_retired_fold_passes.c`).
- **One run of several dropped:** `propagation/global_sl_fwd`, `ssa_prep/mem_inline`, `late_cleanup/setif_fuse`, the second
  `struct_copy_roundtrip`, and the group `ra_late_cleanup` (`dse`, `inplace_arith`). The `memory` group is gone.
- **Kept although idle:** `string_calls` (it picks the `__tcc_*` helpers, not an optimization), `yf_promote` (needs `-fyasc-facts`),
  `bounds_iv`, `ptr_iv_exit_subst`, `loop_unroll_partial` (speed, or off in this corpus).

What the rest is worth at `-O1`/`-O2`: `global_init` 39.5/39.6 KB, `byte_store_merge` 2.1 KB, `known_bits` 1.6/2.2 KB, `ptr_local_fwd`
1.4 KB before SSA and 0.9 KB after, `dse` 1.0/0.9 KB, `switch_collapse` 0.8 KB, `dead_vla_struct` 0.7 KB; below 0.7 KB each: the other
`late_cleanup` entries, `symref_prop`, `const_var_prop`. `late_cleanup` as a whole: 8.0/7.5 KB.

### Phase 2.2, first step (`2026-12-21`): the unroller between rounds of early SSA

`ssa:early_unroll` (`source/opt/ssa/loop/early_unroll.c`) unrolls short loops after the first round of early SSA, then the round
runs again on the copies; up to three levels, so a nest folds from the inside. `sra`, `dse` and `dead_local_slot_elim` run between levels.

- **Gone:** the late `ssa:loop_unroll` and `ssa:loop_unroll_midexit`, `ra:loop_unroll` with its `slot_const` run, `ra:unroll_cleanup`.
  `ssa:loop_const_sim` keeps its late run: some loops can be simulated only once later passes removed their calls (`20000731-1`).
- **Front-end layout:** a `for` has its step ahead of the body. `unroll_for_loops` puts it behind for one loop at a time and undoes that
  when the unrollers decline; a layout changed for good costs the memcpy/memset idioms and `loop_rotate` (`+8-16 KB` in single files).
- **Budget:** counted before fusion, so the estimate now knows what fuses or folds later: shifts by a constant and rotates (ARM), values the
  loop does not change, an address a constant away from one. Local arrays that never change count as tables
  (`tcc_ir_is_const_local_table`), without an image in `.rodata`.
- **One trip:** a back edge whose test is decided and leaves the loop is dropped, whatever the body holds.
- **Wrong code found on the way:** the ordinary unroller copied a body in memory order although an inner `JUMP` ran it in another
  (`collect_body_instructions`); a folded branch kept the phi operand of its dead edge (`ssa_fold_test_zero`).
- **Measure executed instructions, not size:** at `-O2` most files that grow run faster, and some that shrink run slower.

Against the end of the fourth step (5,453 files, `-ccompat`; executed instructions: the 515 programs of `tests/ir_tests` and gcc.c-torture whose
code differs, counted in QEMU, output identical):

| | `-O0` | `-O1` | `-O2` | `-Os` |
|---|---:|---:|---:|---:|
| allocated bytes of the corpus (25.5 MB) | - | `-21` | `-16,753` | `-27,434` |
| instructions executed | - | - | `-1.56%` | `-0.29%` |
| compile cost (instructions, every file) | `+0.08%` | `-0.02%` | `+1.33%` | `+0.34%` |

**Afterwards (same day), against the same base:** `-14,150`/`-28,220 B` at `-O2`/`-Os`, `-1.58%`/`-0.30%` executed, compile cost `+1.70%` at `-O2`.

- `ra:parked_split` (`regalloc_entry.c`): a hoisted constant that finds no register first asks a value live through its loop, unread there, to
  give up its own (`mibench_sha`: `+1.8%` to `-0.9%`). A value may be split when it saves more loops than it has uses behind them; parameters too.
- Straight loops outside any other loop unroll by the mid-exit unroller (43 programs faster, 1 slower); the raw budget of inner loops is gone.
- `ra:load_sink` also sinks sums waiting for their stores, while ten or more wait.
- `is_jump_target` was lost on labels a computed goto takes whenever `compact_nops` derived the marks again: 12 open reports, one cause.

**Known losses:** `443` (`+4.3%`, 1,032 to 552 B) and `277` (`+2.5%`): inner loops too long to unroll that `loop_rotate` leaves tested at the top;
`708` (`+1.6%`): functions with a computed goto keep their `for` loops (moving their blocks gained as much as it lost).

### Phase 2.2, second step (`2026-12-21`): one SSA form, kept instead of rebuilt

**What forces a rebuild today** is not SSA but the layout: a block is a range of indices in one array, and the use-def chains name
instructions by index. A new block in the middle moves everything behind it, so the loop passes run on the code out of SSA.

**What rebuilding costs** (`callgrind`, 80 files, `-O2`): construction `2.5%` and deconstruction `1.0%` of the compile. The optimizing done
twice is the larger part: early SSA `16.7%`, the late stage `9.5%`, the flat and loop passes in between.

**Design:** while the code is in SSA form a block may stand anywhere. A pass that needs a block appends it to the array and jumps to it: no
instruction moves, the chains stay good. The order is restored once, when SSA ends (`ssa_opt_lay_out_blocks` in
`ssa/engine/block_layout.c`); code generation needs it (a call finds its arguments by scanning back, a frame object lives for a range of indices).

**Checked first:** `TCC_SHUFFLE_BLOCKS=<seed>` puts a random third of the blocks at the end before every round of early SSA and lays them out
again behind it. 13,012 programs with each of four seeds: one pass relied on the order, `ssa:var_to_param_forward` (it looked for reads of a
variable behind its definition only, then deleted the definition; fixed). `test_ssa_block_order*` keep this. Not covered: functions with a
computed goto or an `asm goto`, the passes of the late stage alone (`SM_MAIN` without `SM_EARLY`), and layout quality.

**Order of work:**

1. Editing a CFG in SSA form (`ssa/engine/`): append a block, split an edge, make a preheader, copy a block with its phis, redirect an edge;
   dominators and loop info computed again only when asked for. A checker runs after each edit in debug builds.
2. `loop_rotate` (with `loop_bottom_test`, `loop_header_dup`) on it: the first pass that changes the CFG without leaving SSA.
3. The `licm` family, then `iv_strength_reduction` and the other counter passes; the early unroller stops leaving SSA between levels.
4. The flat passes between the two constructions: about 45 move into SSA or go, about 20 target fusions run after SSA.
5. The second construction goes.

---

## 6. Verification Gates (Required for Every Phase)

- **Bit-identity on pure refactors (`Phase 0–1` remaining):** `make test-golden-ir` and object comparisons across `tests/ir_tests` + `scripts/regression_disasm.py`.
- **Correctness & performance:** `make cross -j16`, `make -C tests/unit/arm/armv8m run-ssaopt`, `make test-frontend test-asm test-ir`, `scripts/gen_unity.py --check`, `make test-selfhost`, and `.venv/bin/python scripts/diff_olevels.py --seeds 0-2000 --require-qemu` (plus `0-5000` on pipeline switches).
