# source/opt/flat/ipa/tu_dead_statics.c

## `tu_named_in_data`

- hash: 0be711bf04
- status: draft
- report: tu-named-in-data-skips-execinstr-section.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns a zero-initialized byte map indexed by ELF symbol index (`0..*count-1`) with `1` for every symbol referenced by a relocation in any allocated non-executable section.

**Needs.**
1. Every data object or table holding the address of a static variable or function lives in a section with `SHF_ALLOC` and without `SHF_EXECINSTR`, with its relocations materialized in `sec->reloc`.
2. Relocations in those sections target the symbol's own ELF index `sym->c` (not a section symbol or an alias symbol).
3. `*count` covers all symbol table entries in `symtab_section` and out-of-bounds indices are guarded.
4. All static data initializers have been emitted into sections before `tu_named_in_data` runs.

**Checked by.**
1. NOTHING — line 32 skips `SHF_EXECINSTR` sections; a static pointer table placed in `.text` via `__attribute__((section(".text")))` is missed (`tu-named-in-data-skips-execinstr-section.md`, `out/a11c_dot_text_data.c`).
2. NOTHING — no alias equivalence is resolved before `tu_named_in_data`; `tccelf` emits `sym->c` for direct references, while `prune_unused_statics` (`emit.c:1051`) marks pending alias targets `a.used`.
3. Lines 27-28 (`*count` from `symtab_section->data_offset / sizeof(ElfW(Sym))`), line 36 (`ELFW(R_SYM)(rel->r_info) < (unsigned)*count`).
4. `state.c: prune_unused_statics` (line 291) and `finalize_tentative_definitions` (line 294) run before `tcc_ir_tu_analyze_dead_statics` (line 312).

**Tried.**  `out/a11_text_section_data.c` (`__attribute__((section(".text.tbl")))` has no `SHF_EXECINSTR`, `same`), `out/a12_in_data_cover.c` (`static int *p = &g;`, `same`; 12 of 12 lines covered). `out/a1_alias_static_var.c` / `a6_alias_static_var_used_before.c` (`same` because pending alias sets `a.used = 1` on deferred static target).

**Open.**  Non-`SHF_ALLOC` sections, `STT_SECTION` relocations in custom asm data, and top-level `asm` placing pointers in `.text` were not tested.

## `tcc_ir_tu_analyze_dead_statics`

- hash: bd8ff90e7e
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Propagates `tu_reachable` from TU entry roots over `e->calls`, marks static write candidates with no data escape or reachable/pre-opt read as `tu_no_readers = 1`, and flags their `tu_reachable` writers with `func_late_reopt = 1`.

**Needs.**
1. Every function callable from outside the TU or indirectly (non-static, address-taken, named in data, constructor/destructor, `__attribute__((used))`, or target of an alias) is marked as a `tu_reachable` root, and every call edge is in `e->calls`.
2. Every candidate `g` in `candidates` is an isolated static storage object (`tu_is_static_global_candidate`) whose address did not escape into data (`in_data[g->c]`).
3. Every pre-opt or post-opt read/escape of `g` is recorded in `tu_source_reads` or a reachable summary's `static_reads`.
4. Only `tu_reachable` writers need `func_late_reopt = 1`, and `g->type.ref` / `fs->type.ref` is not wrongly shared with an unrelated function.

**Checked by.**
1. Lines 61-67 check `!(fs->type.t & VT_STATIC)`, `fs->a.addrtaken`, `in_data[fs->c]`, `func_ctor`, `func_dtor`; NOTHING checks `fs->a.used` or aliases directly in lines 59-68 (though `tu_source_reads` catches direct reads even in unreachable functions). Lines 72-94 propagate over `e->calls`.
2. Line 109 checks `g->c <= 0 || g->c >= nsyms || in_data[g->c]`; candidate membership comes from `tu_func_summary.c:720` (`tu_is_static_global_candidate`).
3. Lines 111-126 check `tu_source_reads` and `e->static_reads` for `tu_reachable` summaries (delegated to `tcc_ir_collect_tu_static_reads_preopt` and `tcc_ir_collect_tu_func_summary`).
4. Lines 131-145 flag `tu_reachable` writers in `tu_summary_head` (which excludes unreachable functions whose stores never run).

**Tried.**  `out/a2_alias_static_fn.c` (`static` fn with `extern` alias, `same`), `out/a3_used_static_fn.c` (`__attribute__((used))` `static` fn called from inline asm, `same` — `tu_source_reads` is not gated by `tu_reachable`, so reads in unreachable summaries still block `tu_no_readers`), `out/a15_dead_statics_cover.c` (`same`, 55 of 68 lines covered).

**Open.**  If a `tu_reachable == 0` function (e.g. `used` or aliased) ever had a read recorded only in `static_reads` (not `tu_source_reads`), `read_by_reachable` would miss it.
