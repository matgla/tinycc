# source/opt/flat/memory/invariant_global_load_hoist.c

## `tcc_ir_opt_invariant_global_load_hoist`

- hash: 944f4f0c70
- status: draft
- report: iglh-written-global-limit-drops-store.md, iglh-ignores-alias-symbol.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  A second read of a global may take the value of an earlier read, because nothing can have written it between them.

**Needs.**
1. Every path to the reuse passes the anchor load.
2. No call or write through an address changes the global in between.
3. No direct store to the same symbol happens in between, under any declaration of it.
4. No store to another name of the same object happens in between.
5. No write of the global by an opcode other than those in `clobber` and STORE.
6. The vreg that took the anchor's value still holds it.
7. Both reads are of the same bytes, width and extension.
8. The vreg holds all bits the reuse needs (anchor destination not narrower than the access).
9. Neither access is volatile.
10. The anchor's destination is not a volatile variable: the reuse would add a read of it.

**Checked by.**
1. Lines 63-82 (no backward or unusual jumps), 283-293 (no jump from before the anchor into the range).
2. Lines 128-149; nested functions: `function_pipeline.c: run_store_load_fwd_passes` (`tcc_ir_frame_shared_with_nested`).
3. Lines 93-113, only for the first 16 stored symbols: NOTHING beyond that (report). A block-scope `extern`:
   `canonical_global_sym` (attr_merge.c) gives both the same `Sym`, when `type.t` is equal and the symbol has an ELF entry.
4. NOTHING (report).
5. NOTHING.
6. Lines 196-210 for a redefinition by a destination; lines 136-149 and the call cases for a write through a pointer.
7. Lines 262-266 (symbol, addend, access btype, sign extension), 260 (64-bit).
8. NOTHING (the key has the access width, not the anchor destination's).
9. Lines 224-230.
10. Line 217 (`dest.is_lval`), by elimination: no other test refuses the anchor in the program under Tried.

**Tried.**  All right at -O0, -O1, -O2, -Os. "Rewritten" and "left alone" are from the dump before and after `ZZ_iglh`.
- 8, rewritten: `char a = g; int b = g;`, and `short`, `unsigned char`, `signed char`, `_Bool` globals read twice with 12 other
  values live. For all but `_Bool` the frontend loads into a full TEMP and narrows a copy (`T0 <-- g; SHL; SHR`), so the
  anchor is T0; `_Bool` is loaded straight into its variable. 8, left alone: `unsigned short` then `short` read of a `short`.
- 10, left alone: `volatile int a = g; int b = g; int c = g;`: `c` takes `b`, nothing takes `a`.
- 3, left alone: a block-scope `extern` with the store behind an `if`, so that `global_sl_fwd` cannot forward it (`static`, later
  definition, array with another bound, `enum` against `unsigned`, `hidden`, `weak`). The `static` one prints 707 for 705
  because of another pass: `global-init-ignores-write-through-block-extern.md`. A union byte store (3).
- 6, left alone: `*(char *)&a = k` (a STORE through `&V0`, which clobbers); a write through `*p` where `&p` is taken (2).
- 5, left alone: `g += k; g++`, float and 64-bit updates (also through a pointer), a call result into a global, `va_start` on a
  global `va_list`, `__atomic_store_n`, bitfield stores. Each is a TEMP followed by a STORE, or a call. In the dumps under
  /tmp/tinycc-review no op other than STORE has a memory destination after `ZZ_gslfwd`.
- `__atomic_load_n` between the reads is a call, so it clobbers.

**Open.**  5 and 8: whether any earlier pass can produce such IR (a non-STORE op with a global destination; a narrowed anchor
destination); the passes were not all read. `store_inplace_arith` has no caller. Weak definitions and linker-script aliases across
files. `irop_dest_defines_vreg` on a post-increment base.

- verified: Claude Opus 5.5, 2026-12-03: both reports reproduce. Need 10 was missing (guarded). Under 3 the guard for a block-scope `extern` was not named, under 6 only line 146. "Tried" did not say which programs reached the rewrite. Found on the way: `global-init-ignores-write-through-block-extern.md`, in another function.
