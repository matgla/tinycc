# source/frontend/gen/value/strlit_pool.c

## `str_lit_hash`

- hash: a9095583d0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  FNV-1a 32-bit hash of n bytes.

**Needs.**  1. p readable for n bytes (n may be 0).

**Checked by.**  1. callers: merge (len>0, bytes inside rodata), intern (bytes/len of a NUL-terminated string).

**Tried.**  nothing needed

**Open.**  Hash value is only a filter; find compares length and bytes, so a collision cannot merge different literals.

## `str_lit_pool_reset`

- hash: ee51d96107
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Forgets all pool entries but keeps the array.

**Needs.**  1. Called when rodata is (re)started, else stale offsets would be matched against new rodata.

**Checked by.**  1. state.c: tccgen init (line 156), next to the state's section setup.

**Tried.**  nothing needed

**Open.**  Not checked whether every path that recreates rodata_section goes through that init.

## `str_lit_pool_free`

- hash: 04158b381e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees the entry array and zeroes count and capacity.

**Needs.**  1. No later use of the pool without add re-growing it (cap 0 so add reallocs from NULL).

**Checked by.**  1. add: nb>=cap is true with cap 0.

**Tried.**  nothing needed

**Open.**  nothing

## `str_lit_pool_find`

- hash: fb7799946c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Linear scan: returns 1 and the offset of an entry with equal hash, length and bytes.

**Needs.**  1. len>0 or bytes valid for memcmp.
2. entry off+len lies inside rodata_section->data.
3. rodata bytes of an entry are unchanged since it was recorded.

**Checked by.**  1. merge line 100 (off<cur); intern: len is strlen+1.
2. add records only ranges inside rodata; rodata is only rolled back by merge itself (to pre_off, before any later entry).
3. NOTHING beyond no writable-strings option (grep found none) and rollback sites inspected (icf.c/emit.c touch text, not rodata).

**Tried.**  Quadratic in the number of literals (compile time only). t1.c (150 literals, duplicates, embedded NULs, prefix-sharing lengths) and t2.c: same.

**Open.**  Rollback in emit.c:92 is generic on a Section; only seen called for text.

## `str_lit_pool_add`

- hash: edcd211cb9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends (hash,off,len) to the entry array, doubling capacity from 64.

**Needs.**  1. tcc_realloc succeeds (aborts on failure).
2. nc*sizeof no overflow.

**Checked by.**  1. libtcc.c: tcc_realloc errors out itself.
2. NOTHING; needs ~2^28 literals, unreachable.

**Tried.**  t1.c ran 70 distinct literals plus growth past 64.

**Open.**  nothing

## `str_lit_pool_merge`

- hash: f5da8a0ce3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  After a literal was appended to rodata, rolls it back and repoints vtop->sym at an identical earlier copy, else records it.

**Needs.**  1. The literal is the tail of rodata starting at pre_off aligned to 4 (primary.c sets aligned=3).
2. Nothing else (relocations, other symbols, other sections' data) was added to the window pre_off..cur.
3. vtop is the literal's own symbol with offset 0.
4. Skipped when no data was allocated (dead code) and under bounds-check padding.
5. Rollback zeroes the window: later appends rely on zero fill.
6. The shared copy has the same length, so the symbol size stays right.

**Checked by.**  1. primary.c:213 ad.a.aligned=3; line 99 mirrors it.
2. line 96 (sym, c.i==0) and primary.c str_init allocates only the literal; relocation-free bytes.
3. line 96.
4. lines 91, 94, 100 (off>=cur).
5. line 110.
6. find compares len (line 61); put_extern_sym2 gets len.

**Tried.**  t1.c, t2.c: same (duplicates in functions, static tables, dead branch, prefix/suffix variants, trailing NULs, static const arrays after a rollback). Lines 97 and 101 not reached.

**Open.**  Interaction with -fsanitize/-g symbols of the literal, and a literal whose type has size larger than its bytes, not tried.

## `str_lit_pool_intern`

- hash: a0f357894f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the rodata offset of len bytes, reusing an identical literal or appending and recording a new 4-aligned copy.

**Needs.**  1. bytes/len include the NUL, len>0.
2. rodata offset stays valid (same as find 3).

**Checked by.**  1. callers misc.c:531 (strlen+1), 633.
2. as find.

**Tried.**  t4.c (opus verification; yasc `@src().file`, `@src().func`, stated output): 8 of 8 lines ran, same.

**Open.**  Whether merge later folding a literal into an intern'ed entry (never an anon sym of its own) is harmless: the bytes are equal, so it looks safe; unverified by a program.

## `external_global_sym`

- hash: 25991cbff6
- status: draft
- report: softcall-helper-binds-to-user-symbol.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the symbol for identifier v, creating an extern forward reference of the type if none, retyping an asm symbol.

**Needs.**  1. v is a valid identifier token.
2. An existing non-asm symbol with another meaning (user's local or global of that name) must not be the one returned for a compiler helper.

**Checked by.**  1. callers use tok_alloc_const.
2. NOTHING: sym_find(v) returns whatever is in scope.

**Tried.**  Known: softcall-helper-binds-to-user-symbol.md covers helper calls; no new program.

**Open.**  Whether the same path hits ssp_sym / fp_mop_do_bl names (those are reserved-style names).

## `external_helper_sym`

- hash: b580ccf12b
- status: draft
- report: softcall-helper-binds-to-user-symbol.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  external_global_sym with an untyped asm-function type.

**Needs.**  1. Same as external_global_sym.

**Checked by.**  1. see external_global_sym.

**Tried.**  Known report covers the binding.

**Open.**  nothing

## `vpush_helper_func`

- hash: 85c0ccb9a0
- status: draft
- report: softcall-helper-binds-to-user-symbol.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Pushes a reference to the helper's symbol with func_old_type.

**Needs.**  1. v names a helper; see external_helper_sym.

**Checked by.**  1. see external_helper_sym.

**Tried.**  Known report.

**Open.**  nothing

## `vpush_typed_helper_func`

- hash: 450d2a3415
- status: draft
- report: softcall-helper-binds-to-user-symbol.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Pushes a reference to the helper's symbol with the given type.

**Needs.**  1. type matches the symbol's use; see external_global_sym.

**Checked by.**  1. see external_global_sym.

**Tried.**  t3.c (opus verification; memmove/bcopy with a variable length, fputs in void context): 3 of 3 lines ran, same. Known report for the binding.

**Open.**  nothing
