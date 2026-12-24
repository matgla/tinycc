# source/frontend/gen/decl/module.c

## `yasc_export_piece`

- hash: aad4d4b639
- status: draft
- report: module-export-private-name-as-member-or-param-rejected.md, module-header-nonnull-on-wrong-declarator-in-list.md, module-header-qconst-twin-duplicate-const.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Turns one exported piece (declaration tokens) into the interface token string with module-qualified names, and with -fmodule-header into its C header text (yasc words, defaults, c_api and qualifiers dropped, `in` const, nonnull, twin, guard), plus the piece's names.

**Needs.**
1. Every private typedef or enumerator the piece names is a real use of it, not a member or parameter name.
2. The nonnull attribute lands on the function whose parameters it numbers (a piece with a declarator list has one name or none).
3. The C text has no duplicated or missing `const` (`in` const added once; `const?` twin has one).
4. The names a piece declares (yasc_piece_declared) list every declarator, for umbrellas.
5. Nesting depth >= 32 (sbody, plist, c_slot_at) never indexes past the arrays and stays correct.
6. Every c_* state machine (c_arm, c_skip, c_sel, c_dflt, c_varr, c_brack) ends in step with the tokens.
7. Interface names are qualified only for module-own file-scope names, not members or parameters.
8. c_slot_at[level+1] read at a ')' was written by the matching '('.

**Checked by.**
1. NOTHING (4571 checks every name; only `.`/`->` is excused, and only for objects)
2. NOTHING (4927 `!strchr(names, ',')` but 4202-4214 never lists a function and a later variable)
3. NOTHING
4. NOTHING (4202-4214 `fn ? fn : last`)
5. 4609, 4641, 4864, 4870 (bounds tests) for sbody/plist/c_slot_at; the stack-arrays pstart_at 4618 guarded by 4609
6. 4692-4697, 4792-4798, 4799-4811 (each state cleared on its closing token)
7. 3805 in yasc_iface_name (in_sbody), 3797 (`.`, `->`); parameters tried, importers still compile
8. 4864-4873 (open and close under the same !in_body, !c_drop condition); a dropped '(' with a kept ')' not found

**Tried.**
1. out/m1.c, m2.c, m3.c (judge: error, refused) -> new bug.
2. out/b1_header_probe.yc (q1 list), a3.yc (q5/*q6, v1/q4): wrong declarator got nonnull -> new bug.
3. out/h/b1.yc, a3.yc fnd2: duplicate const in twin -> new bug.
4. a1.yc f6/f7: f6 got no nonnull (same bug as 2, umbrella not tried).
5. out/h/d2.yc: 40 nested structs, no crash, header right; d1.yc (36 nested fn pointers) refused by yasc itself (plain pointer), not tried at the depth.
6, 7. a1, a2, a4, a5.yc: function pointers, struct members, enums, anonymous structs, inline, defaults, @noreturn, @unimplemented, @discard, out/[?n] arrays: gcc -fsyntax-only clean except above; a5u importer with parameter named like a global compiles.

**Open.**  The judge cannot see header text (it never passes -fmodule-header; judge verdicts are `same`, m4.c ran 156 of 411 lines), so everything about the C text was checked by hand with armv8m-tcc and gcc -fsyntax-only, not by the hosts. Not tried: c_api(T) slot logic (4761-4787), `*?@(buf ? borrows(buf) : owned(free))` (c_sel), regular-C pieces (yasc_pending_c), alias pieces (4410-4497), methods strip, constexpr drop (4380-4402), typedef macro spelling (4912-4921), qconst twin with several parameters/ellipsis errors, the c_unimpl group with parameters. Did not read the earlier local-model card.

## `yasc_alias_decl`

- hash: 003bf2300e
- status: draft
- report: returns-twice-attribute-ignored-name-list.md, yasc-alias-comment-read-as-target.md, yasc-alias-drops-nullability-for-importers.md, yasc-alias-c-header-calls-asm-label.md, yasc-alias-c-header-cast-has-view.md, yasc-alias-c-header-param-named-like-target.md, yasc-alias-of-token-alias-undefined-symbol.md, yasc-alias-redeclaration-silently-ignored.md, yasc-alias-target-shadowed-by-local.md, yasc-alias-variadic-arg-not-converted.md, prune-drops-static-named-only-through-yasc-alias.md, yasc-alias-call-splits-at-comma-in-conditional.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-13
- kind: reports

**Says.**  Reads `= TARGET` after an alias declarator, checks it, and gives the alias the target's linker symbol or a token alias, plus the C header macro when exported.

**Needs.**
1. The alias is at file scope, is not a typedef or inline, and has a function declarator (word and attribute forms aside).
2. Every parameter is named and there are at most YASC_BORROWS_MAX_PARAMS of them.
3. The word or attribute form is told apart, and its text taken, from the code of this declaration only.
4. The argument list passes each parameter once.
5. The alias's C types agree with the target's, argument by argument with a list.
6. The alias's yasc contract (`?`, ownership) agrees with the target's.
7. A call of the alias behaves as a call of the target, including every rule keyed on the target's name.
8. The shared symbol is one that will exist: not static, not a token alias, emitted if inline.
9. An exported alias does not name a private function.
10. A builtin's arguments are converted as a call of the alias would convert them.
11. The C header macro names something C declares.
12. The C header macro's cast types are valid C.
13. A second alias of the name, or a local named like the target, does not change the meaning.
14. A C header macro parameter does not capture the target's name.

**Checked by.**
1. 2754, 2782-2787
2. 2794, 2796
3. NOTHING (yasc-alias-comment-read-as-target.md)
4. 2835-2854
5. 2874, 2883-2899 (`generic` skips it by design; an undeclared builtin has nothing to compare, its result type is the builtin's, as documented)
6. NOTHING for `?` (yasc-alias-drops-nullability-for-importers.md); ownership words: 2874
7. NOTHING (second way of returns-twice-attribute-ignored-name-list.md)
8. static: 2905; token alias: NOTHING (known report); non-static inline: the program ran correctly, no line here
9. 2901
10. 2920-2932; a target's `...`: NOTHING (known report)
11. NOTHING for asm labels (yasc-alias-c-header-calls-asm-label.md)
12. NOTHING (yasc-alias-c-header-cast-has-view.md)
13. NOTHING (known reports)
14. NOTHING (yasc-alias-c-header-param-named-like-target.md)

**Tried.**
- 7: sjr.yc (alias of setjmp): hit at -O1, -O2, -Os; sjc.yc, sjd.yc, sj.yc: same.
- 3: cm.yc: o0; cm_rej.yc: error (the same report); cm_ctl.yc, without the comment: missed, prints 8.
- 6: nul.yc (diag): o0, the missing diagnostic; nm.yc + nu.yc / nuc.yc compiled directly.
- 11, 12, 14: hm.yc, hc.yc, hc2.yc, pn.yc: headers written with -fmodule-header, then read by gcc and armv8m-tcc -ccompat (not judged; plain armv8m-tcc imports the module and never reads the macro).
- 4, 5, 8, 10: v_args.yc (reordered arguments, variadic, `auto`, declared and undeclared builtin, `@assert`, static target, attribute alias): same, 99 of 161 lines ran.
- Non-static `inline` target called through the alias (inl.yc): same.
- Alias dropping `drop ... owned` or adding an `owned` result (own2.yc, own.yc): refused.
- Alias dropping `?` used inside the declaring unit (same.yc): the target's `?` still applies; only importers lose it.
- `alias ... = __atomic_load_n;` (atom.yc): "not declared". Not reported: the docs define builtins as `__builtin_*` and `alloca`.

**Open.**
- Not run: 2806-2807 (`constexpr if`), the error branches of the argument list (2828-2863), 2884-2895 (argument type and count errors).
- Whether two modules' builtin-alias cast typedefs (`__yasc_alias_%d_%d`) can collide.
- Targets declared without a prototype (2874-2901), and types longer than the 256-byte `buf1`, `buf2` and `tb`, were not tried.
- The header lines (2936-2982) never run under the judge; the direct compiler runs above cover the plain, cast and asm-label forms, not a reordered or variadic one.

## `yasc_import`

- hash: f927fc4974
- status: draft
- report: module-quiet-replay-over-own-c-header-redefines.md, module-import-under-pragma-pack-changes-layout.md, recover-file-scope-error-resets-pack-stack.md, module-c-header-twice-when-import-precedes-header.md, module-quiet-replay-skips-dependencies.md, module-own-import-of-loaded-module-not-recorded.md, module-failed-import-reported-as-cycle.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-14
- kind: reports

**Says.**  Returns module NAME's YascLoaded, reading its interface into the unit on the first import (dependencies, headers, c_header text, export tokens).

**Needs.**

1. Each module's declarations enter the unit once; a later import returns the same object.
2. A module's c_header text enters the unit exactly once: from the import, from a later replay, or from its own C header.
3. A quietly loaded module imported for real gives the macros of itself and of its quiet dependencies.
4. An import cycle or self-import is diagnosed, not recursed; a part may name the umbrella after its export section.
5. Only a real cycle is called a cycle.
6. The unit's own imports above its export section are recorded in its interface.
7. A missing or stale interface is built or refused; one of another format, compiler, ABI or module is refused.
8. A damaged interface cannot read out of bounds.
9. The interface is parsed under the state the module was compiled in (pack, yasc mode), not the importer's.
10. The importer's current token, line number, include stack and import flags are restored.
11. Per-unit counters and pending lists are clean for the next unit after a longjmp out of an import.
12. Name lists of re-exports are paired with the right re-exported module.
13. The words read back give the token values that were written.

**Checked by.**

1. module.c: yasc_import 7798-7806, 7855, 8120 (self: 7817-7823).
2. 7976 (first load through the header), 7981 (once per load). NOTHING for replay over the module's own header (7803, 8055: new report) and for header after import (known report).
3. NOTHING (known report).
4. 7807-7846.
5. NOTHING (known report: the 'L' mark is not undone on failure).
6. 7849, only on first load (known report).
7. 7854, 7879-7892. Staleness through a changed dependency: not examined (yasc_ymi_fresh checks the source stamp).
8. yr_u32 7049, yr_bytes 7059, 7480, 8024, 8311. NOTHING for the counts at 8006-8008 (`*np * sizeof` can wrap) and for `(cv.str.size + 3) & ~3u` near UINT_MAX in yr_tokens; only a corrupt file reaches them.
9. NOTHING for pack (new report).
10. 8088-8089, 8116-8119, 7919/7926, 7921/7925.
11. module.c: yasc_module_reset (depth, quiet); 7797 (reexp edge). yasc_cx_pending after a longjmp: not checked.
12. 7939, matched by module name.
13. yr_tokens 7495-7809, read against the writer only in part.

**Tried.**

- 2: `import z;` with z including x.h, and `import z; import y;` through a nested header: both "redefinition" (out/r1, out/r3).
- 9: `import m *;` under pack(1): other sizeof and store offset (out/r2); utmpx and siginfo_t likewise.
- judge, own modules (out/p1-p3): no verdict, only one file is copied and `/` is refused in flags, so no -fmodule-dir.
- judge, libc modules (out/p4-p9, q1, q2): no verdict, `error` from the judge setup (float-ABI mismatch of prebuilt .ymi; newlib headers against sys._time's LITTLE_ENDIAN). q1.c is invalid yasc besides (`(int *)` plain pointer, seen with the POSIX libc headers).
- 1, 10 (verifier): out/j1.c `import stdio; import string; import string;` with qualified calls: same, 202 of 251 lines of yasc_import ran (the second `import string` takes case 'D').
- 11 (verifier): p7.c/q2.c, a failed import under `pack(push, 1)`, are followed by a false "out of pack stack" at the `pop`: file-scope error recovery restores the pack state of the file's start (recover-file-scope-error-resets-pack-stack.md; not yasc_import's code).

**Open.**

- Judge coverage (out/j1.c only; the own-module programs cannot be judged): not run 7807-7808 (cycle), 7817-7823 (self-namespace), 7829-7845 (part/umbrella and cycle branches), 7860-7866, 7872-7874, 7880-7892 (interface refusals), 7908, 7978-7979 (blocks skipped for a header-first load: run only by armv8m-tcc in out/r1, r3), 8000-8018 (C-text and header pieces), 8025, 8084, 8091.
- Carried over from the 12-08 card: the constexpr names collected from the c_header blocks on the replay path (7738-7745) were not attacked.
- Not exercised: reexp name lists, self-import branches, gen_deps, file->sys, `_Pragma("yasc import x")` inside a macro expansion (a live macro_ptr under the nested parse).
- `#line` at 7984 does not escape `"` or `\` in the source path.
- yr_tokens rebuilds long double from a double: precision is lost on a host target with 80-bit long double (not run).

## `yasc_import_decl`

- hash: 4415c9c2a6
- status: draft
- report: yasc-import-constant-overrides-listed-name.md, yasc-reexport-list-narrows-whole-reexport.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: reports

**Says.**  Parses `import M [as a | * | : x, ...];`, loads M, registers how this unit names its exports and, in an export block, records the re-export.

**Needs.**
1. The module name and the names after `as`, `:` and `,` are read as written, not macro-expanded or alias-qualified.
2. A plain name brought by `*` or `:` means that module's export, or is reported ambiguous.
3. `a.x` / `M.x` means M's x even if another module has a constant x.
4. One alias spelling names one module; a list plus a wider import of the same module keeps the wider rule.
5. A listed name that M does not export is an error.
6. A module named by a keyword is refused only when its name would be the qualifier.
7. A re-export by name list is recorded so that importers get exactly the union of what the block re-exports.
8. A whole re-export of M is not narrowed by a name list of M in the same block.
9. The generated C header holds every name of every list of M.
10. Held strings are released once, and `yasc_ns_busy` / `yasc_pragma_header` are restored.

**Checked by.**
1. 452 (alias qualification), 477/492 (constexpr macros after `:` and `,` only); module name and `as` name: NOTHING.
2. `yasc_star_merge` 3302 for symbols and tags; constants: NOTHING (report).
3. tccpp.c macro redefinition rule: two different constants of one name are refused.
4. `yasc_alias_add` 3264-3267.
5. `yasc_only_add` 3354-3357.
6. 507.
7. 530-549 and `yasc_import` (all lists of one module are appended).
8. NOTHING (report yasc-reexport-list-narrows-whole-reexport.md).
9. NOTHING (`yasc_reexp_list` returns the first entry only).
10. 518-525, 500.

**Tried.**
- 1: `import mc as N1;` with N1 an imported constant is rejected ("a name after 'as' expected"); such an alias could hardly be used, so not reported. A module name that is a macro was not run.
- 2: `import me: LIMIT; import ma as other;` and the reverse with `*`: 10 instead of 77, `o0` (out/e1.c, e2.c, t5.c).
- 3: `constexpr unsigned K = 1` against `constexpr int K = 1`: refused.
- 4: list, alias, `*` and plain import of one module together; two lists in one unit: same (out/t6.c, n2.c).
- 7: umbrella with `import mw: one; import mw: two;`: importer sees both: same (out/t7.c).
- 8: umbrella with `import mw: one; import mw;` in the block: importer gets "module 'uc' has no export 'two'" (out/n1.c, uc.yc; also `import mw; import mw: one;`, out/t3.c, ua.yc). A valid program refused (judge `error`): yasc-reexport-list-narrows-whole-reexport.md. docs/yasc_modules.md "the wider rule wins" speaks of unit imports; its next sentence (export with a list is an error) is stale.
- 9: `-fmodule-header` of `import mx: xa; import mx: xb;` writes `int xa(void);` only, `xb` is missing (out/ux.yc, out/hdr/ux.h). Seen in the file, not judgeable, so no report.

**Open.**  9 is a real defect by observation but has no judgeable program. Judge `error`s that are not bugs: n4.c, t1.c, t2.c (two modules' constants of one name with different values, refused by design, docs/yasc_modules.md); n3.c (`as` name that is a constant, see Tried 1); t4.c (link: `mv.LIMIT` needs mv's object, which the judge does not link). Not run: error paths 460-462, 484-486, 503-505, 510; a private-block re-export with a list; one list in the public block and one in the private block; imports from an included file. `yasc_import` itself was not reviewed. The C side of the generated headers was not compiled.

## `yasc_tok_alias_add`

- hash: 48c9624673
- status: draft
- report: yasc-alias-redeclaration-silently-ignored.md, prune-drops-static-named-only-through-yasc-alias.md
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Registers token alias `v -> target` with `nparams`, optional argument permutation `map`, and optional `cast` token array, erroring if `v` already maps to a different `target`.

**Needs.**
1. Reject duplicate alias `v` if `target`, `nparams`, `map`, or `cast` differs from the existing entry.
2. Grow parallel dynamic arrays before appending when `yasc_nb_tok_aliases` is 0 or a power of two (note: `0 -> 4 -> 2 -> 4 -> 8`; at `nb == 1`, `n = 2` shrinks from 4 to 2 which still holds index 1).
3. Copy `cast` (`nparams * sizeof(int)`) and `map` (`map[0] + 1` bytes) when non-NULL, and initialize `cfn` to NULL.

**Checked by.**
1. Lines 1588-1595 check `yasc_tok_alias_target[i] != target` only; `nparams`, `map`, and `cast` are NOT checked — covered by open report `yasc-alias-redeclaration-silently-ignored.md`.
2. Lines 1596-1605.
3. Lines 1606-1621.

**Tried.**  `out/probe.yc` (exercises both `rsub` with `map` and `chk`/`cplx`/`lit_add`).

**Open.**  Known bug `yasc-alias-redeclaration-silently-ignored.md`.

## `yasc_tok_alias_use`

- hash: 595b32a176
- status: draft
- report: prune-drops-static-named-only-through-yasc-alias.md, yasc-alias-call-splits-at-comma-in-conditional.md, yasc-alias-variadic-arg-not-converted.md, yasc-cfn-call-in-arg-evaluated-twice.md, yasc-alias-target-shadowed-by-local.md, yasc-alias-of-token-alias-undefined-symbol.md
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  Rewrites a use of a yasc token alias, `@assert` alias, or `constexpr` function in an expression into its target token or expanded/reordered/cast call.

**Needs.**
1. `@assert` aliases rewrite to `@assert` before `'('`.
2. Plain token aliases (`!map && !cfn`) resolve to the file-scope target regardless of shadowing locals (`yasc-alias-target-shadowed-by-local.md`), and target static symbols remain live for `prune_unused_statics` (`prune-drops-static-named-only-through-yasc-alias.md`).
3. Argument splitting respects balanced `()`/`[]`/`{}` and `?:` conditionals (`yasc-alias-call-splits-at-comma-in-conditional.md`), checks `na == n`, and rejects empty/missing arguments.
4. `constexpr` functions reject side-effecting repeated arguments (`yasc-cfn-call-in-arg-evaluated-twice.md`) and convert each argument/return via `__yasc_alias_arg`.
5. Mapped alias calls convert arguments to the alias's parameter types when forwarded to variadic `...` targets (`yasc-alias-variadic-arg-not-converted.md`).

**Checked by.**
1. `module.c:2561-2567`.
2. `module.c:2568-2572` (open reports `yasc-alias-target-shadowed-by-local.md`, `prune-drops-static-named-only-through-yasc-alias.md`, `yasc-alias-of-token-alias-undefined-symbol.md`).
3. `module.c:2584-2600` (open report `yasc-alias-call-splits-at-comma-in-conditional.md`).
4. `module.c:2601-2609` (open report `yasc-cfn-call-in-arg-evaluated-twice.md`).
5. `module.c:2623-2639` (open report `yasc-alias-variadic-arg-not-converted.md`).

**Tried.**
- `t11_yasc_default_alias.c` (`same`, 56/68 lines): `alias` function, reordered `alias` (`sub_rev`), `@assert` alias, `constexpr` function with `literal` arg and nested call.
- `t23_alias_var.c` (`same`, 44/68 lines): reordered and identity mapped aliases.

**Open.**  Known open reports listed above cover the missing conditions; `t11` also hit `prune-drops-static-named-only-through-yasc-alias.md` when `add3`/`sub2` were `static`.

## `yasc_star_sym`

- hash: a8d511a203
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns the symbol or tag-head for a plain identifier resolved through the star-import map or self-namespace, or NULL if no mapping exists.

**Needs.**
1. `yasc_star_map` entries correctly map plain token indices to qualified tokens of exports that have been installed.
2. `yasc_self_ns` is active only when the module being compiled has a valid self-namespace, and `yasc_self_plain` correctly extracts the plain part of a qualified self-name.
3. No cycle exists between a plain name mapping to a qualified token and that qualified token mapping back.

**Checked by.**
1. NOTHING
2. NOTHING
3. NOTHING

**Tried.** 11 programs (r1_1 through r1_9, r2_1 through r2_6) were compiled as ordinary C translation units; none activated `yasc_star_len` or `yasc_self_ns`, so `sym_find`/`struct_find` never called this function. All verdicts were "same" (no hit).

**Open.** The cycle condition (need 3) was analyzed by the reviewer but no program reached the function to test it. The state shape that would produce a cycle (self-namespace active, star map pointing to an uninstalled qualified token) was not constructed.

## `yasc_ns_check_symbol`

- hash: 5f63c2b524
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: reports

**Says.** Reports an error when a file-scope declaration in the main file of a module unit shares a C symbol name with an export of an imported module.

**Needs.**
1. `yasc_export_len > 0` and `v - TOK_IDENT` is within the export map range with a positive entry.
2. The declaration is in the main file (`yasc_in_main_file()`).
3. The resolved symbol is not a typedef, static, or enum value.

**Checked by.**
1. L3499–3500 (the guard in this function itself).
2. L3500 (`!yasc_in_main_file()` in the same guard).
3. L3503 (the second guard in this function).

**Tried.** 11 programs reached 3 of 8 lines (the guard at L3499–3500 executed and returned early because `yasc_export_len == 0`). No program satisfied the guard to enter the body. All verdicts "same."

**Open.** The body (L3502–3506) was never reached because no program created a yasc module unit with a nonzero export map. The condition that distinguishes a true conflict from a benign redeclaration was not exercised.

## `yasc_ns_undeclared`

- hash: 24e688f3f3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Called for an undeclared identifier: if a loaded module exports it as MODULE.name, raises a tcc_error telling the user how to name it (alias path, restricted list, or a missing import); otherwise returns.

**Needs.**
1. Only a real identifier is looked up (v >= TOK_IDENT) and only when a module is loaded.
2. The name is not truncated: a name over 255 bytes must not be matched against a different (prefix) token.
3. The star-map index v - TOK_IDENT is in range and non-negative before yasc_star_map is read.
4. A module is reported only if it exports exactly this name (own[] holds MODULE.name's token).
5. Names exported only by re-export (reexp, cx constants) are reported too, not only own[].
6. The advice names the alias that actually imports that module (the right alias, restricted or not).
7. If tcc_error returns (error recovery), the loop does not emit a second, contradicting error for the same name.
8. Looking names up (yasc_ns_tok -> tok_alloc) leaves no side effect that changes later resolution.

**Checked by.**
1. module.c:3516.
2. NOTHING (snprintf at 3521 truncates silently; only the false-match case would matter, and it needs an export of 255+ chars).
3. module.c:3519 checks the upper bound; v >= TOK_IDENT makes the lower bound non-negative (3516).
4. module.c:3525-3528.
5. NOTHING (only m->own is searched; yasc_ns_lookup, which handles reexp/cx, is not used here; unverified whether own[] already includes them).
6. module.c:3531-3532 (compares mod pointer).
7. NOTHING (the alias branch ends in tcc_error with no return; relies on tcc_error not returning at 3535/3538/3540; with recovery on, falls into the next alias or the generic error).
8. NOTHING (tok_alloc interns MODULE.name for every loaded module on every undeclared name).

**Tried.**
- a1-a4 in out/: `import string;` then unqualified strlen, `import string: strlen;` then memcmp, two imports of the same module, a local named like the export. All four hit the same wall: the judge's tcc rejects rootfs/usr/include/string.ymi ("built by another compiler or for another ABI ... fabi1, here fabi0"), also with `// float-abi: hard`. So the function never ran (nb_yasc_loaded stays 0 or the import fails). The "o0" verdicts come from this environment mismatch and the judge's host stand-in, not from a compiler bug; not reported.
- No in-file way found to import a module the program itself defines (a module unit is the module), so no other module was reachable.

- Verifier (claude-opus-5-5), out/verify/ (not judge programs: modules a, b, c built in one dir with `armv8m-tcc -mfloat-abi=soft -ccompat -c -I.`, then the importers): m1 `import a;` + `same()` -> "write a.same" (3538); m2 `import a: listed;` -> "'import a:' does not list it: write a.same" (3535); m3 `import a as x;` -> "write x.same" (alias path, 3538); m4 `import a *; import b *;` both exporting `same` -> "exported by more than one module ... (MODULE.same)" (3520); m5 `import c;` where c's `export public { import a; }` brings a in -> "this file does not import it ... import a" (3540); m6 an undeclared name no module exports -> only the implicit-declaration warning (loop falls through). So every branch of the function ran with the right text; conditions 4 and 6 are checked by these runs.
- The judge cannot run it: rootfs/usr/include/*.ymi are built fabi1 and the judge's diag mode compiles fabi0 even with `// float-abi: hard` (hard would be fabi2 anyway).

**Open.**  Weak: the code hardly ran, none of the conditions was exercised. Conditions 2, 5, 7, 8 are unverified. Needs a rebuilt string.ymi (or another module built for fabi0) to run the judge on it. 3 of 4 programs were not usable. Did not read the earlier card.

## `yasc_ns_error`

- hash: d9b95d5663
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: reports

**Says.** Clears the namespace-active flag and reports a formatting error about a qualified name.

**Needs.**
1. `yasc_ns_busy` must be cleared before the error is emitted so that `next()` does not re-enter qualification.

**Checked by.**
1. L3549 (this function's own first line sets `yasc_ns_busy = 0`).

**Tried.** 11 programs never reached this function because no qualified-name parsing occurred. All verdicts "same."

**Open.** The interaction between clearing `yasc_ns_busy` and the error handler's `longjmp` was not tested.

## `yasc_cx_scan`

- hash: 2660c694a9
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Scans a module interface's C-header text for `#pragma tcc yasc_constexpr NAME` lines and appends the named tokens to `yasc_cx_pending`.

**Needs.**
1. `block` is a valid NUL-terminated string.
2. The realloc growth logic (`cx->n & (cx->n - 1)` power-of-two check) correctly doubles capacity.
3. `tok_alloc` is called with a valid (w, e-w) span where e > w.

**Checked by.**
1. NOTHING
2. L3577 (the power-of-two guard in this function).
3. L3575 (`e == w` guard prevents zero-length allocation).

**Tried.** 11 programs never reached this function because no module interface was being read. All verdicts "same."

**Open.** The realloc growth path and the interaction with `yasc_cx_pending` state across multiple calls were not tested.

## `yasc_ns_constexpr`

- hash: 866fb5e8e7
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns the macro Sym for a module's constexpr export if the qualified token has no symbol or tag head, otherwise NULL.

**Needs.**
1. `q` (the qualified token) has no installed symbol or tag head (otherwise the export is a regular symbol, not a constexpr macro).
2. `x` (the plain name) has a macro definition with the `MACRO_CONSTEXPR` flag.

**Checked by.**
1. L3588 (the guard in this function).
2. L3591 (the `define_find` + flag check in this function).

**Tried.** 11 programs never reached this function. All verdicts "same."

**Open.** The case where a constexpr macro exists but the qualified token also has a symbol (conflict) was not tested.

## `yasc_ns_check_constexpr`

- hash: 1277eb0b2f
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: reports

**Says.** Reports an error if a path in a constexpr string's initializer does not name an imported module, or its named export is not a constexpr.

**Needs.**
1. `path` names an imported module or alias.
2. `x` is an export of that module.
3. The export is a constexpr (no symbol/tag head, has a `MACRO_CONSTEXPR` macro).

**Checked by.**
1. NOTHING
2. NOTHING
3. NOTHING

**Tried.** 11 programs never reached this function because no constexpr string initializer with a module-qualified path was parsed. All verdicts "same."

**Open.** The error messages and the `yasc_ns_lookup` resolution path were not exercised.

## `yasc_ns_next`

- hash: ccb621b87b
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** After `next()` reads a token, attempts to qualify it as a module-qualified name if it matches a registered alias or loaded module's first component.

**Needs.**
1. `yasc_ns_busy` is 0, `tok >= TOK_UIDENT`, `yasc_ns_last` is not `.` or `->`, and `yasc_import_depth` is 0.
2. The token matches an alias's first component or a loaded module's first component.
3. The token is not hidden by a local symbol or struct tag.

**Checked by.**
1. L3702 (the guard in this function).
2. L3704–3713 (the alias/module lookup loops in this function).
3. L3714 (`struct_find` check) and L3718 (`sym_find` check).

**Tried.** 11 programs never reached this function because `yasc_ns_active` was 0 (no aliases registered). All verdicts "same."

**Open.** The qualification logic in `yasc_ns_qualify` and the interaction with `unget_tok` were not tested. The macro/word-alias collision case (reviewer Path 8) was not exercised.

## `yasc_ns_reset`

- hash: 8aa3a1f2a3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees every module record the unit loaded (and each record's strings, arrays and re-export lists), the alias table, the star/export maps and the self-module stub, and zeroes the namespace state so the next unit starts empty.

**Needs.**
1. Every heap field a YascLoaded owns is freed once (module.c:7775 yasc_import: name, own, cx, reexp array, includes, imports, c_includes, c_header, c_header_end, c_text, c_text_priv, piece_names(_priv), piece_end(_priv), notice, reexp_only rows + array, nb_reexp_only).
2. Nothing it frees is borrowed: reexp[] holds pointers to other loaded records (only the array is freed); no pointer is shared with the frame or with another record.
3. Each count used as a loop bound is still intact at that point (nb_reexp for reexp_only; dynarray_reset zeroes the counts it takes, so each count is read before its own reset only).
4. Every YascAlias frees its path; no other owned field.
5. Every static that points into the freed records is cleared (yasc_aliases, yasc_loaded, yasc_self_loaded, star/export maps, yasc_cx_pending).
6. Calling it twice, or after an error exit in the middle of an import, does not free twice.
7. Memory the frames hold on a longjmp (yasc_held) is freed after, and not through, the records.

**Checked by.**
1. module.c:3735-3755, 3761-3766 against the assignments at module.c:8038-8060. c_header_end (3743) is always NULL there (module.c:7782), so the free is harmless.
2. module.c:3738 frees only the reexp array; the strings are moved from fr (8030-8037) with fr's pointers set to NULL.
3. module.c:3751 reads loaded->nb_reexp, which no dynarray_reset above touches.
4. module.c:3758-3760 against YascAlias (module.c:203-209): only `path` is owned.
5. module.c:3757, 3760-3773 and 3730-3732; the other statics (module.c:141, 200, 210) are all cleared.
6. Every pointer is set to NULL by dynarray_reset or by an explicit assignment; the records are gone with the array.
7. module.c:7022 ns_reset runs before yasc_held_reset (7030 area, 6987-7030); frames hold fr-> buffers, not records.
Condition 3 for the piece arrays: dynarray_reset(&piece_names,&nb_pieces) frees nb_pieces strings, then piece_end is freed separately: ok.

**Tried.**
- Four yasc programs (out/a1.c, a3.c, a4.c) that import system modules `*`, `:` lists and `as` so the loop would run with loaded records: none reached a run. Every one stops with "ctype/stdlib/string.ymi was built ... fabi1, here fabi0/fabi2: rebuild module" (soft and hard float both mismatch the installed interfaces), so the function's loop body was not executed under the judge. No verdict at all, not even "same".
- out/v1.c (added by the verifier, claude-opus-5-5): `module m1;`, `#include <stdio.h>`, no import: same; 37 of 43 lines of yasc_ns_reset ran (the record loop too, with the records `#include <stdio.h>` loads); not run: 3752-3753 (reexp_only rows), 3759 (alias paths), 3771-3773 (self-module stub).

**Open.**
- Weak: the judge could not load an imported module (interface ABI stamp), so the alias, reexp_only and self-stub frees never ran; only v1.c's record loop did. The rest rests on reading.
- Not shown by a program: a longjmp in yasc_import between `loaded = tcc_mallocz` (module.c:8036) and `dynarray_add(&yasc_loaded,...)` (8077), e.g. a damaged interface hit by yr_bytes in the ids loop, leaks `loaded` and the locals moved into it (c_header, c_text, piece arrays, reexp_only, notice); ns_reset cannot free what is not yet in yasc_loaded and these are not yasc_hold'ed. A leak only, no wrong code; unverified.
- `.ymi` fabi mismatch in the sandbox (fabi1 stamped, judge builds fabi0 / fabi2): environment problem, not looked at.

## `yasc_iface_sym_name`

- hash: e16a793e78
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns the qualified name (`MODULE.T`) that importers use for a symbol, or the plain name if it is not module-owned.

**Needs.**
1. `s->v & ~SYM_STRUCT` correctly encodes the import source (a different token means star-import).
2. `s->ymod` correctly marks module-owned vs. exported status.
3. `yasc_ns_tok` produces a valid qualified token.

**Checked by.**
1. NOTHING
2. NOTHING
3. NOTHING

**Tried.** 11 programs never reached this function because no module interface was being generated. All verdicts "same."

**Open.** The struct-body member exception (typedef/enumerator handling) and the enum-value ownership check were not tested.

## `yasc_iface_name`

- hash: 66454304cf
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns the qualified name for an identifier appearing in a module interface, or the token unchanged if it is a member, already qualified, or not module-owned.

**Needs.**
1. `t` is a valid identifier token (not `< TOK_IDENT`, not `>= SYM_FIRST_ANOM`).
2. `prev` is not `.` or `->` (member access).
3. `t` is not already a qualified token (`yasc_ns_qualified` returns false).
4. If in a struct body, the symbol is a typedef or enumerator (not a member).

**Checked by.**
1. L3797 (the guard in this function).
2. L3797 (`prev == '.' || prev == TOK_ARROW` in the same guard).
3. L3797 (`yasc_ns_qualified(t)` in the same guard).
4. L3805 (the struct-body check in this function).

**Tried.** 11 programs never reached this function because no interface was being written. All verdicts "same."

**Open.** The reviewer identified that `yasc_ns_qualified` depends on `nb_yasc_loaded > 0`; if a qualified token persists while `nb_yasc_loaded` is 0, this function may re-qualify it. No program tested this.

## `yasc_iface_tag`

- hash: c1939aee89
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns the qualified tag name for a struct/union/enum token used as a method marker, or the token unchanged if no tag exists.

**Needs.**
1. `t` is a valid tag token.

**Checked by.**
1. NOTHING

**Tried.** 11 programs never reached this function. All verdicts "same."

**Open.** Nothing.

## `yasc_is_inline_kw`

- hash: 4f29b3fcc1
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns 1 if the token is one of the inline keyword variants, 0 otherwise.

**Needs.**
1. None (trivial lookup).

**Checked by.**
1. Nothing needed.

**Tried.** 11 programs never reached this function because no inline export was being saved. All verdicts "same."

**Open.** Nothing.

## `yasc_check_piece_name`

- hash: c255a9ea15
- status: draft
- report: module-export-private-name-as-member-or-param-rejected.md, module-header-piece-error-next-line-and-false-no-closing-brace.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  For one token of an exported piece, errors if it names a private typedef, a constant of a private enum, or (inside an inline body, not after '.'/'->') a private function/object, or one in an `export private` block when the export is public.

**Needs.**
1. Only identifiers that are references to a file-scope name are checked: not members (after '.', '->'), not member or parameter declarator names.
2. A typedef or enumerator private to the module is rejected in any exported declaration.
3. A private function/object used in an exported inline body is rejected.
4. The lookup finds the file-scope symbol the importer would see, not a local that shadows it.
5. Private-only (export private) names are rejected only from public exports (yasc_check_pub set).
6. Tags (struct/union) are checked by the caller, not here.

**Checked by.**
1. NOTHING for typedef/enum branches (3953-3970 never test prev); the '.'/'->' exemption exists only for functions/objects (3971, 3974); declarator names have no exemption.
2. 3955 and 3962-3965.
3. 3971-3973.
4. 3950 sym_find returns the innermost symbol; the comment at 3941-3943 accepts it (false positive by design).
5. 3957, 3966, 3974 via yasc_private_only (918).
6. module.c:4572-4577 in the caller.

**Tried.**
1. a1.c, a2.c, a3.c, a4.c: member/parameter named like a private typedef or enumerator: rejected valid program (new bug module-export-private-name-as-member-or-param-rejected.md). a1ctl.c, a5.c controls pass.
4. b3.c: local `int T` in an inline body vs private typedef T: rejected, as the comment documents.

**Open.**  Not tried: the `export private` / yasc_check_pub paths (3957, 3966, 3974) never ran (judge shows 3955-3960, 3964-3969, 3972-3975 uncovered in controls); b1/b2 (member declared before the typedef) are refused by an unrelated "declare exports at top" rule. The earlier local-model card was not read.

## `yasc_peek`

- hash: bc0bd36336
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns the next non-linenum token from a token array, advancing the pointer past it.

**Needs.**
1. `p < stop` (the array bounds are valid).
2. `tok_get` correctly decodes tokens from the integer array.

**Checked by.**
1. L3984 (`while (p < stop)` in this function).
2. NOTHING

**Tried.** 11 programs never reached this function. All verdicts "same."

**Open.** The linenum-skipping loop and the `& ~SYM_FIELD` mask were not tested.

## `yasc_ptr_qual`

- hash: 50f6cd7ce9
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns 1 if the token is a pointer qualifier (owned, maybe, const, volatile, restrict, _Atomic), 0 otherwise.

**Needs.**
1. None (trivial range check on token values).

**Checked by.**
1. Nothing needed.

**Tried.** 11 programs never reached this function. All verdicts "same."

**Open.** Nothing.

## `yasc_c_in`

- hash: f2f66e2522
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns 1 if a parameter's outermost pointer or array should be read-only (`const`) in the generated C header, 0 if it is owned or otherwise writable.

**Needs.**
1. The token stream at `p`/`stop` correctly represents the parameter's declaration tokens.
2. `yasc_peek` correctly skips qualifiers and finds the next meaningful token.
3. `yasc_ptr_qual` correctly classifies qualifier tokens.
4. The array-parameter detection (`name` followed by `[`) correctly identifies array parameters.
5. The `owned` keyword in an array subscript (`a[owned]`) is correctly excluded.

**Checked by.**
1. NOTHING
2. NOTHING
3. NOTHING
4. NOTHING
5. NOTHING

**Tried.** 11 programs never reached this function because no exported function was being converted to a C header. All verdicts "same."

**Open.** The reviewer identified that `yasc_c_in` (token-spelling-based) can disagree with `yasc_c_nonnull` (type-flag-based) when a pointer is hidden behind a typedef. No program tested this.

## `yasc_qual_args`

- hash: be2964a5a3
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns 1 if a yasc qualifier token (`owned`, `takes`, `borrows`) is followed by a valid `(...)` argument list in the token stream, 0 otherwise.

**Needs.**
1. The token at `p` is `(` (the qualifier's argument list opener).
2. For `owned`: the content between `(` and `)` is a single identifier.
3. For `takes`/`borrows`: pointer qualifiers are present or a struct/union context applies.

**Checked by.**
1. L4035 (`yasc_peek(p, stop, &q) != '('`).
2. L4038 (the `owned` content check).
3. L4040–4042 (the `takes`/`borrows` checks).

**Tried.** 11 programs never reached this function. All verdicts "same."

**Open.** The struct/union context detection via `prev2` and `prev` was not tested.

## `yasc_discard_attr`

- hash: 5df75dbd29
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns 5 (the number of tokens consumed) if the token is `__attribute__` followed by `((yasc_discard))` or `((__yasc_discard__))`, 0 otherwise.

**Needs.**
1. `t` is `TOK_ATTRIBUTE1` or `TOK_ATTRIBUTE2`.
2. The token stream contains the exact `((yasc_discard))` or `((__yasc_discard__))` sequence.

**Checked by.**
1. L4052 (the token-type guard).
2. L4054–4059 (the sequence matching in this function).

**Tried.** 11 programs never reached this function. All verdicts "same."

**Open.** Nothing.

## `yasc_size_names`

- hash: 8c075503fb
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns 1 if the array size expression after `[` contains an identifier (or yasc word) before its `]`, 0 otherwise.

**Needs.**
1. `p` points to a valid token array bounded by `stop`.
2. Bracket depth tracking correctly handles nested `[`.

**Checked by.**
1. NOTHING
2. L4072–4074 (the depth tracking in this function).

**Tried.** 11 programs never reached this function. All verdicts "same."

**Open.** Nothing.

## `yasc_paren_word`

- hash: 162a7be096
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns 1 if the token is one of the yasc parenthesized-argument words (`owned`, `borrows`, `takes`, `c_api`), 0 otherwise.

**Needs.**
1. None (trivial string comparison against a fixed list).

**Checked by.**
1. Nothing needed.

**Tried.** 11 programs never reached this function. All verdicts "same."

**Open.** The reviewer noted that yasc-only attribute tokens like `yasc_discard` are not in this list, which could cause `yasc_paren_declared` to mistake them for declarator names. Not tested.

## `yasc_paren_declared`

- hash: d072b2db99
- status: draft
- report: yasc-paren-declared-returns-attribute-keyword.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  For a '(' followed by '*' in an exported declaration, returns the declared name inside the parentheses (first identifier past qualifiers and yasc words with their argument lists), else 0.

**Needs.**
1. v[i+1]=='*' is checked, so only `(*...` declarators are considered.
2. Pointer qualifiers (const, volatile, restrict, _Atomic, owned..maybe) are skipped, not returned.
3. GNU attributes between '*' and the name are skipped, not returned.
4. yasc words with (...) (owned(free), borrows(s), takes(p), c_api(T)) and `@(...)` are skipped with balanced parentheses.
5. A nested declarator `(*(*name)(int))(void)` finds the inner name, and a parameter name inside later parens is not returned.
6. The loop ends at the matching ')' and never reads past nv.

**Checked by.**
1. 4114.
2. 4126 (yasc_ptr_qual).
3. NOTHING.
4. 4129, 4131-4139, 4141-4148.
5. 4119-4125 depth tracking; first identifier wins (4130).
6. 4116, 4123.

**Tried.**
3. `int (* __attribute__((unused)) cb)(int);` in a part, `import p: cb;` in an umbrella: its C header lacks cb (hand run, yasc-paren-declared-returns-attribute-keyword.md). The judge cannot see it with one file (out/a1.c: missed).

**Open.**  The judge ran the function 3 of 28 lines on a single file, so a hit needs multi-module runs it cannot do; items 4-6 were read, not run. Other words between '*' and the name (e.g. other yasc keywords that are not in yasc_ptr_qual) were not tried.

## `yasc_export_finish`

- hash: ee9eb63d1b
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Swaps public/private C-header buffers, calls `yasc_export_piece()`, swaps them back, and clears pending-export state.

**Needs.**
1. If `yasc_export_piece()` exits abnormally (error, longjmp), the swap must be undone.
2. `yasc_pending_level` correctly indicates public vs. private.

**Checked by.**
1. NOTHING
2. L4222 (`pub = yasc_pending_level == YASC_LVL_PUBLIC`).

**Tried.** 11 programs never reached this function. All verdicts "same."

**Open.** The reviewer identified that an abnormal exit from `yasc_export_piece` leaves public/private buffers swapped. No program tested this.

## `yasc_cif_decl_piece`

- hash: 448ccfbc5d
- status: draft
- report: yasc-cif-typedef-nullable-pointer-in-c-header.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  At the end of a `constexpr if` group that held typedefs, appends the group's `#if/#elif/#else/#endif` text as one raw piece (with its comma-joined declared names) to the public or private C-header token string and name list; does nothing without -fmodule-header.

**Needs.**
1. The text is closed (`#endif`) and NUL terminated, and TOK_STR's size includes the NUL.
2. Without -fmodule-header nothing is touched.
3. A public-level group goes to the public header/name list, a private one to the private; the swap is undone, also when the pub list is still NULL.
4. The header token string exists before it is appended to.
5. Exactly one TOK_LINEFEED and one name entry per piece, so pieces and names stay index-aligned.
6. The text copied into the token string is not freed/reused by the next group (yasc_cif_dtext reset).
7. `pub` (yasc_export_block) agrees with the level the group sits in, also for a group outside any export block.
8. The text it stores is valid C (the typedef text, written by yasc_cif_typedef).

**Checked by.**
1. 4253-4254 (cstr_cat then NUL; size includes NUL, as strlen+1 elsewhere).
2. 4255.
3. 4251, 4257-4262, 4272-4277 (the swaps are mirror images, no early exit between them).
4. 4263-4264.
5. 4269-4271 (adjacent adds, no return between).
6. tok_str_add2 copies the bytes (4268); begin resets at module.c:1266 (caller).
7. 4251 reads yasc_export_block, reset to 0 at module.c:818 at the block's end (caller).
8. NOTHING (the text comes from yasc_cif_typedef, not from this function).

**Tried.**
- 8: `typedef int (*?cfn_t)(int);` in a `constexpr if` arm: `?` stays in the C header (new report).
- 3, 7: public group, private group (`export private`), group at file scope before the block: private text never reached the public header; public after private is right.
- 5: names picked by `import c: z_t, s2_t` / `import k: other_t, st_t` in an export block: the right pieces (and dependencies) selected; multi-declarator typedef names `y_t,z_t` listed.
- Mixed group (typedef + constexpr), `else if` chains, two groups in a row: order and `#if` text right.
- The judge reaches only 6 of 23 lines (it cannot write a module header in its sandbox); the rest I ran by hand with armv8m-tcc -fmodule-header into DIR/out/h.

**Open.**  Lines 4257-4276 are not covered by any judge verdict. Not tried: error recovery inside a group, the quiet-import replay (`~` import) of a module with such pieces, yasc_part_text_selected consumers beyond name lists.

## `yasc_c_api_list_error`

- hash: c71285e7ad
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: reports

**Says.** Reports an error that `c_api(...)` in a declarator list has no C header form.

**Needs.**
1. None (the function unconditionally reports an error).

**Checked by.**
1. Nothing needed.

**Tried.** 11 programs never reached this function. All verdicts "same."

**Open.** Nothing.

## `yasc_c_nonnull`

- hash: 13d6587d61
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Appends `__attribute__((__nonnull__(...)))` to a function's C-header text for parameters that yasc marks as nonnull view/owned pointers or function pointers.

**Needs.**
1. `sym_find(v)` returns a function symbol with a parameter list.
2. `type_yasc` correctly classifies each parameter's yasc ownership.
3. Parameters marked `YASC_MAYBE` or `YASC_UNCHECKED` are excluded.
4. Function-pointer parameters without a view/owned flag are treated as nonnull unless explicitly marked optional.

**Checked by.**
1. L4295 (the symbol/type guard in this function).
2. NOTHING
3. L4304 (`(q & (YASC_MAYBE | YASC_UNCHECKED))` check).
4. L4302–4303 (the `fnptr` exception logic).

**Tried.** 11 programs never reached this function because no exported function was being converted to a C header. All verdicts "same."

**Open.** The reviewer identified that `yasc_c_nonnull` (type-flag-based) can disagree with `yasc_c_in` (token-spelling-based) for typedef-hidden pointer parameters. The function-pointer auto-nonnull policy was not tested against a C caller passing NULL.

## `yb_put`

- hash: 9d6b96717f
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Appends `n` bytes of `data` to a YBuf, growing the buffer if needed.

**Needs.**
1. `y->n + n` does not overflow `size_t` when computing the new capacity `(y->n + n) * 2 + 256`.

**Checked by.**
1. NOTHING

**Tried.** 11 programs never reached this function. All verdicts "same."

**Open.** The overflow condition was analyzed by the reviewer but is unlikely in practice (requires an enormous interface buffer). Not tested.

## `yb_u32`

- hash: fd1f3fbf41
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Appends a 4-byte little-endian uint32 to a YBuf.

**Needs.**
1. None (trivial wrapper around `yb_put`).

**Checked by.**
1. Nothing needed.

**Tried.** 11 programs never reached this function. All verdicts "same."

**Open.** Nothing.

## `yb_str`

- hash: ae2329808b
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Appends a length-prefixed string to a YBuf (length as uint32, then the bytes).

**Needs.**
1. `s` is a valid string if `len < 0`, or a valid buffer of `len` bytes if `len >= 0`.

**Checked by.**
1. NOTHING

**Tried.** 11 programs never reached this function. All verdicts "same."

**Open.** Nothing.

## `yasc_ymi_compiler_id`

- hash: 917dc96e5c
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Writes a compiler/ABI identification string into `buf` for interface compatibility checking.

**Needs.**
1. `buf` has at least `size` bytes of writable space.

**Checked by.**
1. NOTHING

**Tried.** 11 programs never reached this function. All verdicts "same."

**Open.** Nothing.

## `yasc_header_write`

- hash: dd7a432b6f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Writes the module's one C header, or the public then the private one when both export blocks were used.

**Needs.**  1. yasc_two_headers() is true exactly when both levels were used (the `kind` choice matches what yasc_ymi_write recorded).
2. yasc_cheader/_pub, yasc_cinc_*_used are final (set by yasc_module_finish).

**Checked by.**  1. 6861 via yasc_two_headers (5334), same predicate as yasc_ymi_write 5434/5466.
2. yasc_module_finish 6931-6954 runs before the call at 6958.

**Tried.**  1 and 2 have a line. p1.c (with -fmodule-header= and #include <stdio.h>) fails to compile on stddef.yc's interface ("not found up to date"): judge `error`. Verifier: out/p3.c, the same two-block module with no #include and -fmodule-header=/tmp/yhw15_hdr, ran 4 of 6 lines (6863-6864 not), output as stated: same.

**Open.**  The body, yasc_header_write_kind, is not in this group and was read only for the guards: both defs (attr/unimpl) are #ifndef-guarded, so the private header including the public one does not redefine them. Output of the generated headers not run.

## `yasc_implicit_import_warnings`

- hash: 0ba72f9b27
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Warns once per module imported by a header the main file #included and not imported by the file itself, at the #include's line, then restores line_num.

**Needs.**  1. file is the main file when it runs and line_num is restored.
2. Name and header are stored as name\0header.
3. Duplicates are warned once (earlier index), explicit imports suppress.

**Checked by.**  1. 6879 `!file`; 6881/6899 save and restore. Caller state.c: after parse.
2. Producer in tccpp/module.c, not read here.
3. 6885-6894.

**Tried.**  All three have a line or caller. -Wimplicit-module-import not exercised (did not run: judge lines 6881-6896 not reached).

**Open.**  The producer of yasc_implicit_imports/yasc_implicit_lines (equal length?) not read. A warning is a diagnostic only.

## `yasc_module_finish`

- hash: c934df25fd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Re-checks every export, sets yasc_module_private, writes the .ymi and the C header(s) when there were no errors and not -fsyntax-only, then frees the per-unit state.

**Needs.**  1. The ymi and header are not written after an error or in syntax-only mode.
2. yasc_inc_used/_cinc_*_used cover nb_yasc_includes entries, re-export marks stay in range.
3. yasc_check_pub is cleared afterwards.
4. yasc_module_private is set before yasc_ymi_write reads it.
5. The header is written only when module_header_dir is set.

**Checked by.**  1. 6929 and 6957.
2. mallocz(nb+1) 6933/6940 and loop bound 6946 `i < yasc_inc_reexp_len`.
3. 6924.
4. 6926 before 6955.
5. 6957.

**Tried.**  All have a line. Judge program p2.c (p1.c without the header options: two blocks, public/private; p1.c itself now has them and gives `error`) ran 31 of 38 lines: same. Lines 6949-6953 (re-export marks) and 6958 not reached.

**Open.**  The re-export branch 6946-6954 never ran; the header path ran only in p3.c (no #include). When the unit is not a module (return at 6911) yasc_module_reset_keep_ns at 6962 is not reached; the state is then cleared by the next unit's yasc_module_reset, which is idempotent.

## `yasc_module_reset_keep_ns`

- hash: 6e57a7e9ff
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees and clears the per-unit module state except the namespaces, the include-reexport array and the implicit/explicit import lists.

**Needs.**  1. Every per-unit variable written during the unit is cleared here or by yasc_module_reset.
2. Pointers are NULLed after freeing.
3. yasc_inc_reexp must survive until yasc_module_finish used it.

**Checked by.**  1. 6968-7009 plus yasc_module_reset 7015-7029; I found no static of the unit left out in the code shown.
2. 6976, 6981, 6986, 7007-7008 and dynarray_reset.
3. Not reset here, reset at 7019.

**Tried.**  The caller's chain: finish 6962 and reset 7015 both call it, so it must be idempotent: it is (all frees on NULL or reset dynarrays). The reset of yasc_inc_reexp_len happens in yasc_module_reset only; the unit that follows always calls that first.

**Open.**  A static added elsewhere in the file and not reset was not searched for (a complete variable inventory was not made).

## `yasc_module_reset`

- hash: bc6d00e624
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Starts a unit: resets the module state, token/member aliases, c-if state, reexport marks, namespaces, import lists, pragma state and held memory.

**Needs.**  1. Every per-unit static is cleared.
2. The held (longjmp-skipped) memory is freed.

**Checked by.**  1. 7015-7029 with keep_ns; no omission seen in the code shown.
2. yasc_held_reset 7029.

**Tried.**  Judge ran 17 of 17 lines: same.

**Open.**  Same inventory caveat as yasc_module_reset_keep_ns.

## `yr_bad`

- hash: e69dc994fc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: reports

**Says.**  Reports a damaged interface with tcc_error (does not return).

**Needs.**  none beyond the types

**Checked by.**  none beyond the types: tcc_error longjmps.

**Tried.**  none: no program reaches it; it needs a damaged .ymi interface, which a judge program cannot supply.

**Open.**  unreachable: its callers (module.c:7050 yr_u32, 7060 yr_bytes, 7481/7489/7552/7559 yr_tokens, 7880/8025/8084 in the `import` reader) fire only on a .ymi that is truncated, lacks the YMI1 magic or holds a bad token word. yasc_ymi_find (module.c:7104) looks for NAME.ymi (identifier components only, no path escape) in -fmodule-dir=, the object's directory, -I and the system include dirs, which under the judge hold only interfaces tcc wrote itself (.include-headers/ifc/*.ymi); a foreign or stale one goes to yasc_ensure_interface / the version check (7882), not here. A single-file judged program cannot supply a damaged interface; the tree's tests/ir_tests/test_yasc_modules.py:575/579 (test_import_damaged) run it. Callers treat it as noreturn (tcc_error longjmps).

## `yr_u32`

- hash: cfa1e58a3e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Reads a little-endian u32 from the interface buffer, error if fewer than 4 bytes remain.

**Needs.**  1. At least 4 bytes remain.
2. No signed shift overflow.

**Checked by.**  1. 7049.
2. p[3] is cast to uint32_t before <<24, p[2]<<16 is at most 0xFF0000.

**Tried.**  All have a line. The judge did not reach the error branch 7050 (no damaged file in the judge).

**Open.**  Nothing.

## `yr_bytes`

- hash: be51cb5d5f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns a pointer to N bytes of the buffer and advances, error if fewer remain.

**Needs.**  1. At least n bytes remain.

**Checked by.**  1. 7059: `(uint32_t)(end-p) < n`.

**Tried.**  The 32-bit truncation of the remaining length only matters for a buffer over 4 GiB. Caller 7548 passes `(size+3)&~3u`, which wraps to a small value for size >= 0xFFFFFFFD, so a damaged file could be accepted with a size field that exceeds the bytes read; the data is then used as a token string with size cv.str.size. Not run (needs a crafted .ymi, which the judge cannot supply).

**Open.**  The cv.str.size use after the wrapped read: a hand-edited .ymi only, compiler-written files are consistent. Not investigated further.

## `yr_strdup`

- hash: de3d900d1f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Reads a length-prefixed string and returns it as a NUL-terminated copy.

**Needs.**  1. n bytes are in the buffer.
2. n+1 does not overflow.

**Checked by.**  1. yr_bytes 7069.
2. yr_bytes has already checked n <= remaining, so n+1 fits in uint32 for any real buffer.

**Tried.**  Judge ran 7 of 7 lines.

**Open.**  Nothing.

## `yasc_import_state`

- hash: 875568997b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the state char of the named import ('L' or 'D'), 0 if never imported.

**Needs.**  1. Each entry is a state char then the name.

**Checked by.**  1. Only yasc_import_mark adds entries (7095-7098).

**Tried.**  none

**Open.**  none

## `yasc_import_mark`

- hash: 434606e2d9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Sets the state of an existing import or appends a new entry with that state.

**Needs.**  1. Entry layout matches yasc_import_state.
2. Entry freed by yasc_module_reset_keep_ns (dynarray_reset).

**Checked by.**  1. 7096-7097.
2. 6991.

**Tried.**  Judge ran 9 of 9 lines.

**Open.**  none

## `yasc_ymi_find`

- hash: f304e4a834
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns a malloc'd path of a/b.ymi in the first readable directory: module dirs, the object's directory, -I, system include dirs; NULL if none.

**Needs.**  1. The candidate index maps to the right array.
2. The object directory is cut correctly at the last separator.
3. The result is freed by the caller.

**Checked by.**  1. 7120, 7122, 7129; n at 7109 sums the four counts.
2. 7124-7127: `tcc_basename(outfile) - outfile - 1` drops the separator; for "/x.o" the length is 0 and the path becomes "/a/b.ymi" (right); "x.o" gives ".".
3. Callers: yasc_import frame drop.

**Tried.**  The judge program ran 25 of 28 lines, not 7121, 7127, 7130 (module dirs, -I). Module names with a `/` are not filtered here (caller).

**Open.**  Whether a module name containing `..` can be written is the parser's check, not here. The `.` of an empty -o dirname gives `./`, not the cwd of the output.

## `yasc_ymi_sys`

- hash: 5401e0db2a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when PATH lies under a -isystem directory, so its functions are treated as system declarations.

**Needs.**  1. A directory prefix matches only at a path component boundary.

**Checked by.**  1. 7153 `path[n] == '/'`; yasc_ymi_find always joins with '/', so a trailing-slash entry still matches.

**Tried.**  Judge ran 5 of 6 lines. A predicate whose false answer only loses a -Wlifetime precision, true only makes more calls trusted.

**Open.**  A -I directory nested under a system directory is also treated as system (prefix test, not the find index). Whether that is intended was not decided; no hit-able effect without -Wlifetime programs.

## `yasc_main_filename`

- hash: 2e5abc49f1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the true filename of the main file, "" if none.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types: include_stack[0] is the main file when the stack is non-empty.

**Tried.**  none

**Open.**  none

## `yasc_source_in`

- hash: e048234f44
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns a malloc'd a/b.yc under DIR ("" = current) if readable, else NULL.

**Needs.**  1. Module dots become `/`.
2. cstr freed on all paths.

**Checked by.**  1. 7189-7190.
2. 7195.

**Tried.**  Judge ran 14 of 14 lines.

**Open.**  none

## `yasc_build_allowed`

- hash: f5daaf3ace
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  1 if a missing interface may be built: no -fno-module-build, no dependency-only run, and not a bare -fsyntax-only without -fmodule-dir=.

**Needs.**
1. each of the three option flags is read as the comment says
2. nb_module_dirs is nonzero only when -fmodule-dir= was given

**Checked by.**
1. line 7204 (all three terms)
2. NOTHING beyond the option parser (not read)

**Tried.**  Option reading only; no program can vary these in the judge's single-file mode. Verifier: verifier's out/m3.c (`module m3;` + `#include <stdio.h>`, which builds/reads the stddef and stdarg interfaces) `same` and verifier's out/m4.c (`module q.m4;`, `#include <stdio.h>`, `export public { import stddef *; ... }`) `same` run it (see fsec/r1.verdicts for its lines).

**Open.**  Interaction with `module_header_dir` (yasc_ymi_fresh skips the header requirement under syntax_only) not run.

## `yasc_root_up`

- hash: cd80de43c4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Replaces ROOT by its parent directory (or appends `/..` when ROOT ends in `..`, is empty, or is a symlink).

**Needs.**
1. the last component of ROOT is a real directory name (not `.`, `..`, or a symlink)
2. ROOT has no trailing `/` and is not NUL-terminated
3. a root of `.` is represented as empty

**Checked by.**
1. `..` (7218) and symlink (7224) are tested; a `.` component is NOT
2. caller yasc_module_source 7254-7257 strips one trailing `/` and a lone `.`
3. 7230 and the caller 7256

**Tried.**  Judge copies one file into a temp dir and uses a realpath, so a main path like `d/./m.c` (the case) cannot be given; sibling modules are not copied either. Verifier: verifier's out/m4.c (`module q.m4;`, `#include <stdio.h>`, `export public { import stddef *; ... }`) `same`: 13 of 15 lines (7231, 7235 not run); the `d/./m.yc` case stays unprobed.

**Open.**  Suspected: a main file named `d/./m.yc` of module `x.y` gives root `d/.`; up turns it into `d` (should be `d/..` = `.`), so `x.yc` is looked for in `d/` instead of the current directory. Also `./.` becomes empty instead of `..`. Wrong interface source, unconfirmed by program (judge cannot make such a path).

## `yasc_module_source`

- hash: 3eb43c71ac
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the path of module NAME's .yc source (malloc'ed) searched in the module root, -fmodule-src= dirs, then include dirs; NULL when none or building is not allowed.

**Needs.**
1. building is allowed
2. root is the main file's directory moved up once per `.` of the unit's own module name
3. NAME maps to a relative path without traversal
4. root.data NUL-terminated before use

**Checked by.**
1. 7249
2. 7252-7261
3. NOTHING: the caller yasc_header_module builds NAME from a header path, where `..` or `//` give a name with empty components, e.g. `#include <a//b.h>` gives name `a..b` and source `a//b.yc`
4. 7262

**Tried.**  Single-file judge mode could not supply sources. Verifier: verifier's out/m3.c (`module m3;` + `#include <stdio.h>`, which builds/reads the stddef and stdarg interfaces) `same` and verifier's out/m4.c (`module q.m4;`, `#include <stdio.h>`, `export public { import stddef *; ... }`) `same` run it (see fsec/r1.verdicts for its lines).

**Open.**  Whether names with leading dots (`#include "../x.h"` -> `...x` -> `///x.yc`) are exploitable beyond a wrong accepted module.

## `yasc_read_head`

- hash: d475dfe2c2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Reads up to 4352 bytes of PATH into a new buffer, NULL when it cannot be opened.

**Needs.**  none beyond the types

**Checked by.**  7283

**Tried.**  none (trivial) Verifier: verifier's out/m3.c (`module m3;` + `#include <stdio.h>`, which builds/reads the stddef and stdarg interfaces) `same` and verifier's out/m4.c (`module q.m4;`, `#include <stdio.h>`, `export public { import stddef *; ... }`) `same` run it (see fsec/r1.verdicts for its lines).

**Open.**  `*size` is only set on success; callers check the pointer first. A directory named .ymi reads 0 bytes (not fresh), so is harmless.

## `yasc_ymi_fresh`

- hash: 13395a0b62
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when the interface at PATH has the right format, compiler id, module name, source stamp, and C text when needed.

**Needs.**
1. every read stays inside the bytes read (at most 4352)
2. the source stamp matches SRC (mtime, ns, size)
3. name and compiler id match exactly
4. the C text flag is set when a header is written

**Checked by.**
1. YF_U32 7313 and the `end - p < n` tests 7324, 7328, 7332, size >= 8 at 7318
2. 7335-7340 via yasc_stamp
3. 7324, 7328 (length and bytes)
4. 7342

**Tried.**  Read; no program (needs interface files). Verifier: verifier's out/m3.c (`module m3;` + `#include <stdio.h>`, which builds/reads the stddef and stdarg interfaces) `same` and verifier's out/m4.c (`module q.m4;`, `#include <stdio.h>`, `export public { import stddef *; ... }`) `same` run it (see fsec/r1.verdicts for its lines).

**Open.**  A source path longer than the 4352-byte head makes it never fresh (a rebuild each compile): benign. Stamp has no content hash: a same-size same-mtime edit is missed, by design.

## `yasc_need_build`

- hash: fee3f7c8d2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records the module, source and requesting `file:line` for the driver, freeing earlier records.

**Needs.**  none beyond the types

**Checked by.**  7362-7367 free before replacing; `by` is bounded by snprintf.

**Tried.**  none (trivial) Verifier: verifier's out/m3.c (`module m3;` + `#include <stdio.h>`, which builds/reads the stddef and stdarg interfaces) `same` and verifier's out/m4.c (`module q.m4;`, `#include <stdio.h>`, `export public { import stddef *; ... }`) `same` run it (see fsec/r1.verdicts for its lines).

**Open.**  Nothing.

## `yasc_ensure_interface`

- hash: ead17d9f7a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Stops the compile for a build when NAME's source is found and the interface is not fresh.

**Needs.**
1. src freed on both paths
2. nothing after tcc_compile_stop relies on state

**Checked by.**
1. 7378 and 7381 (7378 runs before longjmp)
2. tcc_compile_stop longjmps, 7381 is unreachable then

**Tried.**  Read. Verifier: verifier's out/m3.c (`module m3;` + `#include <stdio.h>`, which builds/reads the stddef and stdarg interfaces) `same` and verifier's out/m4.c (`module q.m4;`, `#include <stdio.h>`, `export public { import stddef *; ... }`) `same` run it (see fsec/r1.verdicts for its lines).

**Open.**  The caller's `fr` is held by yasc_hold, so the longjmp frees it; not re-checked.

## `yasc_header_module`

- hash: a6b2c9b410
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  For an `#include` that found no file, treats a `.h` that names a module with a source as an import (building the interface first) and returns 1; else 0.

**Needs.**
1. the header name maps to the module name the header was generated for
2. a private header is `private/.../__b.h` and `__` is dropped from the last component only
3. a name with no empty components
4. the unit is regular C and the header is not written: error
5. the interface is fresh before the import

**Checked by.**
1. 7408-7413
2. 7405, 7410
3. NOTHING
4. 7422
5. 7427-7435

**Tried.**  Single-file judge could not give module sources.

**Open.**  Suspected: `private/__.h` makes h reach `.h` at 7411, then 7412 copies the `.` into the name (name `.`). `a//b.h` and `./b.h` give names `a..b`, `..b` that yasc_source_in turns into `a//b.yc`, `//b.yc` (absolute). Wrong source or name, no program. Open reports in the file concern c_header twice, not this. unreachable: the only caller is the missing-header branch of the #include search (tccpp.c:3798), and the judge refuses every `#include <...>` outside its list and every `#include "..."` (scripts/review_pipeline.py:56-59, 566-568), while each listed header exists on its paths. Rework 2026-12-10, unjudged armv8m-tcc runs only: `#include <private/__stddef.h>` in a `#pragma yasc` unit imports module stddef (include/stddef.yc; it compiles on, so a public module is taken through the private-header form), in -ccompat C it is the error 'it is the C header of module 'stddef''; judged copies of both were `rejected: forbidden: header`.

## `yasc_read_file`

- hash: 4dfe549f54
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Reads a whole file into a malloc'ed buffer and sets *size, NULL on failure.

**Needs.**  none beyond the types

**Checked by.**  7456-7466

**Tried.**  none (trivial) Verifier: verifier's out/m3.c (`module m3;` + `#include <stdio.h>`, which builds/reads the stddef and stdarg interfaces) `same` and verifier's out/m4.c (`module q.m4;`, `#include <stdio.h>`, `export public { import stddef *; ... }`) `same` run it (see fsec/r1.verdicts for its lines).

**Open.**  On a failed fread *size is still set; callers check the pointer. A directory gives ftell LONG_MAX and a huge malloc (tcc_malloc errors).

## `yasc_module_import_add`

- hash: 7d4214bdfc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records NAME as an import of this module, `+NAME` when re-exported, upgrading an earlier plain entry; a private-block re-export is also recorded.

**Needs.**
1. an upgrade replaces the entry once and frees the old
2. no duplicate entries
3. private re-exports are deduplicated

**Checked by.**
1. 7588-7594
2. 7583-7597
3. 7578-7581

**Tried.**  Read. Verifier: verifier's out/m4.c (`module q.m4;`, `#include <stdio.h>`, `export public { import stddef *; ... }`) `same`: 8 of 20 lines (the private re-export and only-list paths not run).

**Open.**  Nothing in the open report list about this function's own conditions beyond module-own-import-of-loaded-module-not-recorded (callers).

## `yasc_pragma_note`

- hash: 536124ac70
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns an empty string or fills BUF with the note for a header-requested import.

**Needs.**  none beyond the types

**Checked by.**  7615

**Tried.**  none (trivial) Verifier: verifier's out/m3.c (`module m3;` + `#include <stdio.h>`, which builds/reads the stddef and stdarg interfaces) `same` and verifier's out/m4.c (`module q.m4;`, `#include <stdio.h>`, `export public { import stddef *; ... }`) `same` run it (see fsec/r1.verdicts for its lines).

**Open.**  BUF is truncated by snprintf if the header name is long; the callers size their own totals from the returned string.

## `yasc_chain_push`

- hash: 46084e80bd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pushes NAME with a note (empty unless VIA is the empty string) on the import chain.

**Needs.**  none beyond the types

**Checked by.**  7641-7649

**Tried.**  none (trivial) Verifier: verifier's out/m3.c (`module m3;` + `#include <stdio.h>`, which builds/reads the stddef and stdarg interfaces) `same` and verifier's out/m4.c (`module q.m4;`, `#include <stdio.h>`, `export public { import stddef *; ... }`) `same` run it (see fsec/r1.verdicts for its lines).

**Open.**  Nothing.

## `yasc_chain_pop`

- hash: 4f61b233f5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pops and frees the top chain entry, if any.

**Needs.**  none beyond the types

**Checked by.**  7656

**Tried.**  none (trivial) Verifier: verifier's out/m3.c (`module m3;` + `#include <stdio.h>`, which builds/reads the stddef and stdarg interfaces) `same` and verifier's out/m4.c (`module q.m4;`, `#include <stdio.h>`, `export public { import stddef *; ... }`) `same` run it (see fsec/r1.verdicts for its lines).

**Open.**  Nothing.

## `yasc_cycle_text`

- hash: 3793cbaf3c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Builds the text 'a imports b, b imports a' for the cycle ending at NAME.

**Needs.**
1. the buffer is large enough
2. both loops compute the same strings
3. the cycle starts at NAME's place in the chain

**Checked by.**
1. total per edge = from+to+note+32 (7689); snprintf bounded by total - used (7699)
2. the two loop bodies are copies; close_note is built twice from the same data
3. 7675-7681

**Tried.**  Read.

**Open.**  Edge text is 25 bytes of constants plus a, b and note: under 32 + the lengths. Nothing found. unreachable: called only from yasc_import's two cycle errors (module.c:7809, state 'L': an interface still being loaded; module.c:7835: the unit's own module imported through another module's interface), both needing a second module file whose export section imports back. The judge takes one program file, and the modules on its paths (tinycc include/*.yc; tests/ir_tests/libc_includes and libc_imports hold none) import nothing. Rework 2026-12-10, unjudged armv8m-tcc run: a single foo.yc (`module bar;` exporting `import foo;`) is stopped earlier by the driver's interface-build cycle check (driver/tcc.c:384, 'the export sections of these modules import each other'), not here.

## `yasc_in_main_file`

- hash: 56c9985a4d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when the lexer is in the main file, not in an #include.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed (trivial)

**Tried.**  none

**Open.**  nothing

## `yasc_decl_keyword`

- hash: b88e2d29c7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when tok is keyword T at main-file level and T is not a typedef name.

**Needs.**
1. tok is the keyword token T, in the main file.
2. A typedef named like the keyword (`typedef int module;`) must not read as the keyword.

**Checked by.**
1. line 239.
2. line 242: sym_find(t) with VT_TYPEDEF test.

**Tried.**  p1.c: typedefs named `module` and `import` in an export block, then used as types at file scope: judge `same`, accepted.

**Open.**  A non-typedef variable named like the keyword is not excluded; it cannot start a file-scope declaration, so not reachable.

## `yasc_module_name`

- hash: fb3d06cc82
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Parses NAME or NAME.NAME... (keywords allowed) and returns a malloc'd spelling.

**Needs.**
1. Every part is an identifier or keyword token (tok >= TOK_IDENT).
2. A dot is followed by a part.

**Checked by.**
1. line 255.
2. line 262 then the loop test at 255.

**Tried.**  p1.c ran the single-part path.

**Open.**  Dotted names at runtime (lines 261-262) not reached by the judge; the dotted-name probe p2.c was my invalid program.

## `yasc_name_is_keyword`

- hash: 72d1362db2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the first dot-part of NAME is a C keyword token.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed (trivial)

**Tried.**  out/d2.c (verifier, diag mode): `import float;` gets the keyword error, all 4 lines ran, judge `same`.

**Open.**  nothing

## `yasc_is_word`

- hash: 7ffaa3a00a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when T is a non-keyword identifier spelled W.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed (trivial)

**Tried.**  none

**Open.**  nothing

## `yasc_export_level_word`

- hash: aefafc0c69
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Reads an optional `public`/`private` after export; returns its level, default private (nothing read).

**Needs.**
1. Returns the default private only when no word was read, so the caller sees the next token unconsumed.

**Checked by.**
1. lines 287-297.

**Tried.**  p1.c: public path.

**Open.**  The `private` and default paths were not run.

## `yasc_level_name`

- hash: e1c210b13d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Maps a level to the word public/private for a message.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed (trivial)

**Tried.**  out/d1.c (verifier, diag mode): a second `export public {` block gets the error naming `public`, judge `same`.

**Open.**  nothing

## `yasc_export_block_open`

- hash: 7b1c273361
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Opens an export block of level LVL: rejects a second block of that level, records it, steps past '{'.

**Needs.**
1. LVL is PUBLIC or PRIVATE (a nonzero bit).
2. tok is '{'.

**Checked by.**
1. line 308 works for 1/2 only; the caller at line 862 passes 0 when yasc_method_cur_kind is set, then 308 can never fire and export_block becomes 0. A method replay is not expected to be followed by '{'.
2. both callers test tok == '{' (lines 372, 863).

**Tried.**  out/d1.c (verifier): the second-block error (line 309) ran, judge `same`; method-replay `export {` (lvl 0) not constructed.

**Open.**  The lvl 0 path from a method replay is unproven either way.

## `yasc_module_decl`

- hash: 2686b321ca
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Parses `module NAME;` or `module NAME export [level] {`, setting s1->yasc_module and the source file.

**Needs.**
1. No earlier module declaration, no earlier declaration in the file.
2. The module was not imported above (via a header).
3. yasc_ns_busy is reset on every exit.

**Checked by.**
1. lines 340, 345.
2. line 352.
3. lines 333 and 339; the expect() inside yasc_module_name leaves it set, harmless as tcc_error ends the compile.

**Tried.**  p1.c: simple `module m;` accepted.

**Open.**  Dotted and `module NAME export` forms: p2.c was invalid, not re-run. Known reports about imports before the declaration are in the list; none matched.

## `yasc_hold`

- hash: 9c8e9979d7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Registers P and its drop function so an error can free it; ignores NULL.

**Needs.**
1. The array grows before the store.

**Checked by.**
1. lines 399-403.

**Tried.**  p1.c ran growth path start.

**Open.**  nothing

## `yasc_unhold`

- hash: a1fb2b893c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Removes the newest entry for P from the held list.

**Needs.**
1. Only entries equal to P are removed.

**Checked by.**
1. lines 411-415, NULL P skipped.

**Tried.**  p1.c ran it.

**Open.**  If one pointer is held twice only the newest is removed; callers hold distinct pointers.

## `yasc_held_reset`

- hash: 18b1fe11ae
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Drops every still-held pointer newest first and frees the table.

**Needs.**
1. Each entry is dropped once.

**Checked by.**
1. line 421-425 pops before drop.

**Tried.**  p1.c ran it.

**Open.**  nothing

## `yasc_pragma_import_decl`

- hash: 2824fce65a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Handles __yasc_pragma_import "NAME" LINE ';': imports NAME as `*`, records implicit-import lines and the include's module.

**Needs.**
1. Strings/ints come in the expected form.
2. NAME is held while import may fail.
3. The implicit-line arrays stay in step.

**Checked by.**
1. lines 583, 589, 611.
2. lines 602-604.
3. line 597-599: yasc_implicit_lines is realloc'd to nb+1 before dynarray_add bumps nb; matching.

**Tried.**  p1.c (#include <stdio.h> import path): accepted, same.

**Open.**  Error paths 584, 590 and the warn_implicit_module_import branch 591-600 not run; the file-name buffer e holds name and file name in one block, whose consumer was not read.

## `yasc_note_include_name`

- hash: 10f265c526
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records which main-file #include first gave identifier or tag V.

**Needs.**
1. Index x is non-negative and the arrays are big enough.
2. First include wins.

**Checked by.**
1. lines 622, 624-634 (n > x).
2. line 636.

**Tried.**  p1.c ran the growth path.

**Open.**  Growth when x is far past tok_ident is fine (n = x+256).

## `yasc_in_main_include`

- hash: a435f467cd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when in an include of the main file whose number is valid.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed (trivial)

**Tried.**  none

**Open.**  nothing

## `yasc_note_global`

- hash: 6680608742
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Records, for a file-scope name or tag declared inside a main-file #include (not inside an import, not a field), which include declared it.

**Needs.**
1. Only called for file-scope symbols (not local).
2. A `SYM_FIELD` name is never recorded.
3. The name is recorded only while reading an include of the main file with a valid include index.

**Checked by.**
1. symtab.c: `!local_stack && !local_scope` at the call site (line 1532).
2. line 651 `v & SYM_FIELD`.
3. line 651 `yasc_in_main_include` (`!yasc_in_main_file()` and index range) and `yasc_import_depth`.

**Tried.**  (verification, Opus) out/m1.c, m4.c (a module whose main file #includes <stdio.h>, <string.h>): 5 of 5 lines ran, same. The two-header case of Open is still not run (the judge takes one file).

**Open.**  The first include to declare a name wins (`yasc_note_include_name`): a tag forward-declared in one header and defined in a later one is attributed to the first, so an interface that uses the struct by value keeps only the first include. Not confirmed (needs two project headers; the judge takes one file).

## `yasc_note_include_module`

- hash: 40a9c4a431
- status: draft
- report: module-own-import-of-loaded-module-not-recorded.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Marks every name, tag, constant and re-exported module of module M as coming from the current include, and records M in the name-import list.

**Needs.**
1. M is not the module being compiled (self).
2. M's name is listed once in `yasc_name_imports`.
3. Every own export is noted both qualified and plain, as name and as tag.
4. Constants (`cx`) and re-exported modules are covered recursively.
5. The recursion terminates (no re-export cycle).

**Checked by.**
1. line 662.
2. lines 664-667.
3. lines 670-674.
4. lines 676-679.
5. NOTHING in this function; relies on the loader rejecting import cycles (a reexp cycle cannot be built since a module must be loaded before it is re-exported).

**Tried.**  (verification, Opus) out/m1.c, m4.c: 13 of 16 lines ran (the libc headers the main file includes import their modules); not 663 (self), 677-679 (constants, re-exports); same. A re-export cycle needs two modules on disk.

**Open.**  `yasc_ns_plain_tok` returns 0 for a name without '.', and `yasc_note_include_name(0)` is harmless (x<0). A `~` name-import is recorded only for a module that is not already a real import; that is the neighbouring report's area.

## `yasc_iface_includes`

- hash: 9ff407aec8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Walks a token string and marks in USED each main-file include that declared an identifier or tag that the tokens name.

**Needs.**
1. Every identifier token is looked up in the right table: a tag after `struct`/`union`/`enum`, the declaration table otherwise.
2. The token index is within the table.
3. A stored include number maps to a valid slot of USED (size nb_yasc_includes + 1).
4. A name used in the interface that was first declared in a different include than the one the interface needs is still kept.
5. Line-number and pack tokens, whose payload may look like an identifier, are skipped.

**Checked by.**
1. line 703, with `prev` set after masking SYM_FIELD.
2. line 701.
3. line 704.
4. NOTHING: `yasc_note_include_name` keeps only the first include (`if (!*slot)`), so a name redeclared or completed by a later include is attributed to the first one.
5. line 697 `continue` (the continue skips `prev = t`, so `struct` followed by a LINENUM still sees the tag).

**Tried.**  (verification, Opus) out/m1.c, m4.c: 16 of 17 lines ran (the interface is written for every error-free module unit); same. Item 4 needs two project headers, not run.

**Open.**  Item 4 (forward declaration in an early header, definition in a later one, exported function takes the struct by value or an inline body uses its members). Also, `tok_get` of a token with a string payload advances correctly, so payloads are not misread.

## `yasc_include_kept`

- hash: 30f9106085
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Include i is kept in the interface, or every include is when the table is absent.

**Needs.**  none beyond the types (callers pass i < nb_yasc_includes with the table sized nb_yasc_includes + 1).

**Checked by.**  yasc_ymi_write loop bounds.

**Tried.**  (verification, Opus) out/m1.c, m4.c: 2 of 2 lines ran, same.

**Open.**  nothing.

## `yasc_c_include_kept`

- hash: dd2fbb4ca9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Include i is kept in the C header, or every include when the table is absent.

**Needs.**  none beyond the types.

**Checked by.**  yasc_ymi_write loop bounds.

**Tried.**  (rework, Opus, 2026-12-10) m1.c with `// flags: -fmodule-header=.` (the only DIR form the judge's flag filter takes: FLAG_OK in scripts/review_pipeline.py has no '/', so no absolute path): `error` at -O0, "stddef.yc:37: error: cannot write the module header './stddef.h'" then "cannot build the interface of module 'stddef'". A relative DIR is make's directory (tests/ir_tests/qemu/mps2-an505), which the judge's sandbox cannot write (the same reason -fstack-usage is refused); not a tcc defect. Program removed.

**Open.**  unreachable: its only callers are the -fmodule-header= block of yasc_ymi_write (module.c:5420 `if (s1->module_header_dir)`, calls at 5446 and 5449; yasc_ymi_write called from module.c:6955), and module_header_dir is set only by -fmodule-header=DIR (driver/libtcc.c:4925-4926). The judge refuses an absolute DIR by design and a relative one points into its unwritable build directory, so no judged build writes a module C header.

## `yasc_note_main_include`

- hash: dcc1d48266
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Records whether main-file include i was read inside an export block (and at which level), growing the table as needed.

**Needs.**
1. The table has room for index i.
2. New cells are zeroed.
3. Only a module compile inside an export block marks the include.
4. The table is reset between units.

**Checked by.**
1. line 729 grows to i+16 (always > i).
2. line 733 memset of the new part.
3. line 736.
4. yasc_module_reset_keep_ns frees yasc_decl_inc and the others but NOT `yasc_inc_reexp` / `yasc_inc_reexp_len`.

**Tried.**  (verification, Opus) out/m1.c (an #include <string.h> inside `export public { }`, others outside), m4.c: 8 of 8 lines ran, same. The stale-table case of Open: reading only.

**Open.**  Stale `yasc_inc_reexp` across units if an index is never re-noted (an include counted by s1->nb_yasc_includes always goes through this function, so probably safe).

## `yasc_c_region_export`

- hash: fa98247aa1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when `export` (or an open export block) in a regular-C region of a module's own file must go through the yasc declaration path.

**Needs.**
1. The unit is a module and not yasc syntax.
2. With an open block, the code is in the main file; otherwise the `export` token is the keyword (not a typedef name) in the main file.

**Checked by.**
1. line 743.
2. line 744 (`yasc_in_main_file`, `yasc_decl_keyword`).

**Tried.**  (verification, Opus) out/m1.c, m4.c (`#pragma tcc c_begin` .. `c_end` around a function body after the export block): 3 of 3 lines ran, same.

**Open.**  Nothing found; false "no" would only leave `export` to the C parser, which errors.

## `yasc_section_close`

- hash: b71c7f72b2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Marks the export section closed; under -fmodule-interface writes the interface and stops compiling.

**Needs.**
1. The flag is set before `yasc_module_finish` (it may read it).
2. A stop with failed=0 leaves no state that makes the driver miscount.
3. Callers call it once per section.

**Checked by.**
1. line 752.
2. tcc_compile_stop clears deferred errors; if errors exist `yasc_module_finish` skips the write (`!s1->nb_errors`).
3. callers test `!yasc_section_closed` (yasc_function_body) or the block-close path at 828-831.

**Tried.**  (verification, Opus) out/m1.c, m4.c: 6 of 6 lines ran; m2/m3/m5 (compile errors): 4 of 6; same.

**Open.**  Line 828 reopens the section (`yasc_section_closed = 0`) when only one of public/private blocks has been seen and another `export` follows; the interface is not written until the later close. Not a missing condition here.

## `yasc_section_is_closed`

- hash: fee2811d1d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Getter for the section-closed flag.

**Needs.**  none beyond the types.

**Checked by.**  trivial.

**Tried.**  (verification, Opus) out/m1.c, m4.c: 2 of 2 lines ran, same.

**Open.**  nothing.

## `yasc_export_decl`

- hash: 5d3593d93b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Starts an exported declaration: sets the level and the pending-export state, captures the declaration's tokens and replays them; returns 1.

**Needs.**
1. The token after `export` is not `module` or `export`.
2. The level is public or private; a method replayed after its struct takes the struct's level.
3. The previous pending export is finished before a new one starts.
4. The method fields are valid for non-method exports (yasc_method_cur_kind is 0).
5. A tag lookup of a method's struct succeeds.

**Checked by.**
1. line 769.
2. lines 772-776 (when `yasc_pending_level` is already set by the caller, it is used as is).
3. NOTHING here; the caller / yasc_export_finish is expected to have consumed `yasc_pending` (decl loop runs `yasc_export_finish` at the next declaration).
4. line 782-784 copies whatever is current.
5. line 774 handles NULL (`tag &&`); a missing struct becomes private.

**Tried.**  (verification, Opus) out/m1.c-m5.c: 13 of 16 lines ran (not 770 error path, 774-775 method replay); same.

**Open.**  A missing struct for a method (NULL tag) silently picks private; the method would then be private in a struct that may be public. The tag exists whenever a method is replayed after its struct, so unreachable as far as read.

## `yasc_function_body`

- hash: 13c906b80c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  The first non-exported function body in the module's own main file closes the export section.

**Needs.**
1. Only in a module, not exported, not a struct's method, not inside an import, not inside a `c_header` block, and in the main file.
2. Once only.

**Checked by.**
1. line 898-899 (all conjuncts present).
2. `!yasc_section_closed`.

**Tried.**  (verification, Opus) out/m1.c, m4.c: 5 of 6 lines ran (900 not: the export block already closed the section); same.

**Open.**  A function body inside an #include of the main file (not main file) never closes the section; intended. A body in a regular-C region (c_begin..c_end) closes it too, by decl.c `l == VT_CONST`.

## `yasc_private_tag`

- hash: 1997058782
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True for a tag the module defined and did not export.

**Needs.**  none beyond the types (a "no" would only skip an error).

**Checked by.**  trivial.

**Tried.**  (verification, Opus) out/m1.c (a struct in `export private`), m5.c (a by-value parameter of a never-exported struct: the expected error), m2.c, m3.c: 2 of 2 lines ran, same.

**Open.**  `s` may be an incomplete struct from an import (not MODULE_OWN): not private, no error, correct.

## `yasc_tag_kind`

- hash: 2df6c06cb1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  The keyword text for a tag's kind, for messages.

**Needs.**  none beyond the types.

**Checked by.**  trivial.

**Tried.**  (verification, Opus) out/m2.c, m5.c (the struct error messages): 2 of 2 lines ran, same.

**Open.**  nothing.

## `yasc_private_only`

- hash: 82c09ac937
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when a public export names a tag of the module's own exported-in-private-block set.

**Needs.**
1. `yasc_check_pub` reflects the export being checked.
2. The tag is own, exported, and not public.

**Checked by.**
1. yasc_module_finish line 6915 and yasc_export_decl line 778 set it; `yasc_export_finish` clears it.
2. lines 918-919.

**Tried.**  (verification, Opus) out/m2.c (public function takes a private-block struct by value), m3.c (a private-block enum): 3 of 3 lines ran, the error is given; same.

**Open.**  A public struct whose member is a private-only typedef'd struct reached through `yasc_check_export_members` passes `by_value=1`; a typedef to a private tag through a pointer member stays unchecked by design (opaque pointer), but the installed public C header would still not name the tag. Not run.

## `yasc_private_only_error`

- hash: 7ad76d71d4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Raises the "public export uses a private-block name" error.

**Needs.**  `kind` non-NULL; `v`, `name` valid tokens.

**Checked by.**  callers pass "enum" or yasc_tag_kind (never NULL).

**Tried.**  (verification, Opus) out/m2.c, m3.c (`// diag:` with expect-error): 3 of 3 lines ran, the message matches; same.

**Open.**  nothing.

## `yasc_write_if_changed_but`

- hash: fc6f6f7798
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: reports

**Says.**  Writes OUT to PATH via a pid-named temp file and rename unless the file already holds the same bytes; when only the SKIP_LEN-byte stamp differs, it writes but restores the old atime/mtime.

**Needs.**
1. yasc_same_file_but returns 1 only for byte-identical content, 2 only when everything outside the stamp is identical.
2. For 2, the old times are read before the file is replaced.
3. Parent directories exist before fopen.
4. A failed write leaves no temp file and the old file stays.
5. Memory freed on each path.

**Checked by.**
1. module.c 5264-5283: fread asks for n+1 bytes, so a longer old file is never equal; the skip window is bounds-checked (5275).
2. 5303: stat before the write; on failure same=0.
3. 5305 yasc_mkdirs on a copy of PATH.
4. 5312-5313 remove(tmp) when f is open or the rename failed. If fopen failed there is nothing to remove. NOTHING for the case fwrite fails: fclose is skipped by the short-circuit, so FILE f leaks (no data effect).
5. dir freed on both paths (5300, 5306), tmp at 5318; the error path also reaches 5318.

**Tried.**  Reading only by Sonnet. Verifier (Opus) added out/g1.c (module with public and private blocks, <stddef.h>/<stdio.h> imported): same, 15 of 20 lines ran (first write, not the same==2 restore or the error path). The stdio handle leak when fwrite fails needs a full disk and has no visible output. The renamed file takes default permissions rather than the old file's, which is not a miscompile.

**Open.**  The mtime restore uses utimensat with no error check, so a failure leaves the new time (harmless). Nothing else.

## `yasc_two_headers`

- hash: 21952e9e19
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  True when the unit used both the public and the private export level.

**Needs.**  none beyond the types.

**Checked by.**  trivial.

**Tried.**  out/g1.c (verifier): both blocks, 2 of 2 lines ran, same.

**Open.**  nothing.

## `yasc_imports_has`

- hash: 22cd0e97d5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  True when NAME is one of the unit's own module imports, ignoring the '+' re-export prefix.

**Needs.**  none beyond the types (entries are non-empty strings; the only prefix is '+').

**Checked by.**  trivial. 7583-7606 (yasc_module_import_add) only stores '+name' or 'name'; '~' entries are made at write time (5396) and are not in the array, so the strip is enough. A false "no" only adds a redundant '~' line to the interface.

**Tried.**  out/g1.c (verifier): the stddef/stdio name imports, 3 of 5 lines ran (no match case), same.

**Open.**  nothing.

## `yasc_import_frame_drop`

- hash: 6b5e2a620c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Frees every buffer a YascImportFrame owns, then the frame.

**Needs.**
1. Each pointer is owned by the frame or NULL.
2. Ownership handed to the YascLoaded is cleared first.
3. The frame is held in yasc_held while a tcc_error can unwind.

**Checked by.**
1. 7853-7924: path, src, buf and dep are heap strings; dep passes to imports at 7929 after fr->dep=NULL at 7924. The frame comes from tcc_mallocz (7851), so unset fields are NULL; cstr_free is safe on a zero CString.
2. 8035-8037 set reexp, includes and imports to NULL after the move; nb_reexp stays but is not used here. buf and src are NULLed at 8086 and 8106 after their early frees.
3. 7852 yasc_hold; 8122 yasc_unhold before the normal drop, so no double drop.

**Tried.**  out/g1.c (verifier): the imports of <stddef.h>/<stdio.h>, 12 of 12 lines ran, same.

**Open.**  nothing.

## `yasc_file_scope_decl`

- hash: e7a501c386
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: reports

**Says.**  Dispatches the module-level words at yasc file scope (`module`, `import`, `export` forms, `export { }` ends, `constexpr if`, method markers, `#pragma yasc import`); returns -2 at an imported interface's end, -1 when it consumed the declaration, 1 when an export capture was started for the caller, 0 for an ordinary declaration.

**Needs.**
1. A pending export piece is finished before the next declaration starts (796-797, 819-820).
2. `module` must precede every declaration of the main file: `yasc_main_decl_seen` is set by each declaration kind.
3. Export-block bookkeeping: one public and one private block, `}` ends the block once, the section closes at the right `}` (a second block may follow).
4. `export` is refused outside a module, inside a block, and after the section (except a method replay).
5. Every declaration inside an export block is captured with its level.
6. `constexpr if` handling only in the main file; arms end at the right `}`; the `constexpr` token is pushed back intact when it is not `if`.
7. Tokens of an #included file are never taken for module words (`yasc_in_main_file`); a typedef named like the keyword is not the keyword.
8. A missing `}` at EOF in an export block is reported.

**Checked by.**
1. 796-797, 819-820 (line 820: no program ran it).
2. 845-847, 886-887, 840 (cif path sets it elsewhere: d1 rejected correctly).
3. 308-311 (yasc_export_block_open), 816-832.
4. 847-848, 853-858, 865-866.
5. 874-884.
6. 488, 493-494, 1507-1517.
7. 239-242, 816, 874.
8. 876-880 (not run: no program reached it).

**Tried.**  (about 26 programs, all same or correct diagnostics)
- a1-a4, c1, c2, e1, e2: `constexpr if` arms (else-if chains, typedef struct / fn pointer typedefs, stray `;`), in and outside an export block, together with public and private blocks and trailing `;`.
- b1-b4, f3: `export public int f();` forms, `import M;`, `import M as S;`, `import M: name;`, re-export `import M *;` inside the block, imports below the section.
- d1-d4: `module` after a `constexpr if`, `export` after the section, after blocks: refused as documented.
- e3, e4: empty private block, `module X export private {...};` form, with `;` after blocks.
- f1, f2, f4: struct methods (public and private), `export` inside a block.
- No wrong output or wrong diagnostic found.
- (verifier) The judge's `o0` verdicts on d1-d4 and f3 are slips in the programs' stated diagnostics, not tcc defects: d2-d4 have no `// expect-error:` line, but `export` after the export section is an error by design (docs/yasc_modules.md:34); d1 states only the `module` error, and tcc adds the follow-on "'export' outside a module" on line 7 (the refused `module` leaves the file without one: a consistent cascade); f3 expects an error for `import` below the export section, which docs/yasc_modules.md:35 allows (tcc rightly accepts it).

**Open.**  Not run by any program: line 800 (method marker replay of exported struct methods through an importer), 803 on the `constexpr if` start in some forms, 820 (pending export finishing at a block end), 827-829, 842, 878-879 (missing `}` at EOF), `#pragma yasc import` path (809-813) beyond one include, and `-fmodule-interface` closing (yasc_section_close). Only a one-file judge was used, so importers of a module built from another file (interface files) were not exercised. Weak: the control flow ran, but the interesting state (several modules, re-export lists, interface output) hardly did.

## `yasc_ymi_tokens`

- hash: 191bb532f0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Serialises the module's interface token string (yasc_iface) into 32-bit words: punctuators and values as they are, identifiers as TOK_IDENT + index into a first-seen string table.

**Needs.**
1. Every token kind that tok_get gives a payload is written with the same payload width (so yr_tokens re-reads in step).
2. Constant values round-trip: 32/64-bit ints, signedness (reader's job), float, double, long double (target ld is 8 bytes).
3. Strings: size word, bytes, zero padding to a whole word; `count` equals the words written.
4. Identifiers/keywords: one table slot per distinct token, index within nb_ids; SYM_FIELD stripped.
5. Buffers grow enough (yb_put) and `index` is freed; yasc_iface is non-NULL.
6. nb_words is exactly the number of u32 appended to `words`.

**Checked by.**
1. 5110-5135, 5149-5152: same case lists as tccpp.c tok_get (3180-3230) and the reader yr_tokens (module.c 7494-7545); read, not run for every kind.
2. 5121, 5125, 5135, 5143-5146.
3. 5154-5160 (nw*4 - size pad; count += nw plus 1 for the size word).
4. 5095-5104 (nb_ids = tok_ident - TOK_IDENT; slot dedup).
5. yb_put 5047-5051; tcc_free 5166; caller module.c:5356-5357 allocates yasc_iface.
6. count++ / += at every yb_u32 (5104, 5107, 5121, 5125, 5135, 5146, 5156, 5159).

**Tried.**
- out/a3.c: constexpr functions with string, char, wide char, double, float, long long, long double literals: all 46 lines ran, same.
- out/a1.c: ints, unsigned, long long, double constants in exports: 27 of 46 lines ran, same (float/ld/string branches not reached there).
- out/a2.c: constexpr string constants: same, string case not reached (constants become values, not tokens).
- out/rt/mm.c + use.c (own armv8m-tcc run, not through the judge): module mm with constexpr functions using 'a', 0x1ffffffffll, sizeof("hello"), 2.5e0, 1.5L, 0.5f, 18000000000000000000ull, -1.25e-300, "abc\0def" imported by use.c; the disassembly of use.o shows the values 7, 18e18, -1.25e-300, 5.0, 1.5, 'b' all right.

**Open.**  The judge compares one file, so the read-back (yr_tokens) is only seen by my one hand-made two-unit run; TOK_CINT_I/TOK_CFLOAT_I (imaginary), TOK_CBITINT wider than 64 bits, TOK_PPNUM/PPSTR, TOK_PACK_REPLAY and wide strings were not put through an import. Weak: no condition has a NOTHING, but the cross-unit part was run only once. Long double with LDOUBLE_SIZE != 8 targets is not written correctly by design (comment says target ld is double).

## `yasc_ymi_path`

- hash: 607ce1cbcb
- status: draft
- report: module-interface-path-for-output-in-root-dir-is-object-path.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns a malloc'd path "<dir>/<module name with '.' as '/'><ext>", where dir is the argument, else the first module dir, else the directory of -o, else ".".

**Needs.**
1. s1->yasc_module is non-NULL (it is dereferenced).
2. When dir is NULL and no module dir is set, the -o directory is cut off correctly, including "/x.o" (root) and "a//b.o".
3. A non-NULL dir or module_dirs[0] is a valid string, and a non-empty one (an empty string gives "/name", the root).
4. The module name holds only identifier characters and '.', so the path cannot leave the module dir (no "..", no '/').
5. ext is non-NULL.
6. The result is freed by the caller (tcc_strdup allocation; the CString is freed here).

**Checked by.**
1. NOTHING (both callers run only in a module unit; the first, at 5474, is after yasc_module was set. I did not read how it is set).
2. 5231-5232: NOTHING for the root. basename - outfile - 1 is 0 for "/x.o", and cstr_cat (tccpp.c:1130) reads a length <= 0 as strlen + 1 + len: the whole "/x.o" and its NUL are appended, so the path is "/x.o" (ymi-path-output-in-root-dir-loses-interface.md). "a//b.o" gives "a/" + "/", which is fine.
3. NOTHING for an empty dir. module_dirs[0] comes from the command line (not read).
4. NOTHING here (the module name's lexer is not read).
5. Both callers pass literals (".ymi", ".h").
6. 5241 and callers 5478 (tcc_free(path)). The 6715 caller's free was not read.

**Tried.**
- 3, 4: no program. An empty -I or module dir and a "../" module name are not reachable through the judge.
- out/m1.c: a one-module program; judge verdict same, 13 of 17 lines ran (not 5228, 5231-5234). Only the module_dirs[0] path ran.
- 2 (verifier, outside the judge): `-c mm.c -o /mm.o` with no module dir, in a bwrap root on a scratch directory: only /mm.o is written, no /mm.ymi; `-o /sub/mm.o` writes /sub/mm.ymi. Report ymi-path-output-in-root-dir-loses-interface.md.

**Open.**  The explicit dir branch (5228) and the "." fallback never ran in the judge (it gives no way to pass -o or a module dir); the -o branch ran only in the verifier's bwrap test. Weak: the code hardly ran. The caller at 6715 and the origin of yasc_module were not read.

## `yr_tokens`

- hash: f8333d523e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Reads a module interface's token words (count, then one word per token, identifiers as indices into IDS,
value tokens followed by their payload words) back into a TokenString of this unit ending in TOK_EOF; a malformed
stream is a fatal "damaged" error.

**Needs.**
1. The word count fits in what is left of the buffer.
2. An identifier word indexes inside IDS.
3. Each value token consumes exactly the payload words the writer emitted for it, at this target's LONG_SIZE.
4. Integer payloads extend correctly: CUINT/CULONG zero-extended, the others sign-extended; 64-bit payloads low word
   first.
5. Floating payloads keep their bits (float 1 word, double and long double 2 words; long double stored as double).
6. String payloads (STR/LSTR/PPNUM/PPSTR): size then the bytes padded to 4, inside the buffer, and copied into the
   token string before the buffer is freed.
7. A token word that needs a value but has no reader case, 0 and TOK_EOF are refused.
8. The stream ends exactly at the counted end; TOK_EOF is appended.
9. A stream written for another ABI (long, long double sizes) is never read.

**Checked by.**
1. 7480-7482
2. 7488-7489
3. 7493-7549 (LONG_SIZE switch 7495-7498 / 7515-7518), 7558-7559
4. 7508, 7524-7525
5. 7513, 7533-7540
6. 7547-7548 (yr_bytes bounds check); tccpp.c: tok_str_add2 copies the string data into the token buffer (the file
   buffer is freed at module.c 8085)
7. 7551-7552
8. 7558-7560
9. module.c 7883-7887 (interface format version and the ABI fingerprint, checked before the body is read)

**Tried.**
- out/c1.c (verifier: yasc program importing string.str, errno, limits, stdint with qualified names): same, 28 of 47
  lines ran (identifiers, int/uint tokens, strings).
- out/a1.c, out/a2.c (Sonnet): `error`, but by the program: unqualified names of imported modules are refused by
  design (`strlen`: "write string.str.strlen"; `float` is a keyword module, which needs `import float *;`).
- out/b1.c, out/b2.c (Sonnet): `error` from the environment: modules `ar` and `complex` are not in the judge's module
  set, so tcc found rootfs/usr/include/*.ymi built for the hard-float ABI and refused them (the fingerprint check of
  need 9 working); not a compiler defect.

**Open.**  The float, double/long double and long long / _BitInt token cases (7511-7541) and every damaged-stream
error never ran (no module in the judge's set carries such tokens in its body; the error paths need a corrupted
.ymi).  TOK_LCHAR is sign-extended: a wide char constant above 0x7fffffff in a replayed macro used in `#if`
arithmetic would read negative; not tried.

## `yasc_header_write_kind`

- hash: 4de8658389
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Generates and writes a module's C header file (`.h`, public, private, or single header depending on `kind`) from its exported declarations, part interfaces, includes, and `c_header` blocks.

**Needs.**
1. Every imported part module has `c_text` available (otherwise errors cleanly via `tcc_error`).
2. Re-exported name lists select matching pieces and needed words from both public and private blocks, and their `c_header` fragments, without losing dependencies.
3. Private blocks of parts and `YASC_HDR_PRIVATE` content are never emitted into the installed public header (`YASC_HDR_PUBLIC`).
4. Include guards (`YASC_MODULE_<MOD>[_PRIVATE]_H`), copyright notices (deduplicated via `yasc_once`), C header includes, imported module headers, `<stdbool.h>`, and `__yasc_attr` / `__yasc_unimplemented` helper macros are emitted in valid C order.
5. `c_header` before/after/unguarded blocks are placed in the right guard scope (`YASC_CH_BEFORE` and `YASC_CH_AFTER` inside the `#ifndef` guard; `YASC_CH_UNGUARDED` outside `#endif`), and `#ifdef __YASC__` switches yasc includers to `#pragma yasc import`.
6. Allocated buffers (`sel_text`, `sel_words`, `seen`, `mods`, `cs`, `own`, `path`, `out.b`) are freed before returning.

**Checked by.**
1. L6633–6637 (`if (!parts[i]->c_text) tcc_error(...)`).
2. L6643–6673 (`yasc_part_text_selected`, `yasc_ch_need_words`, `yasc_c_header_selected`).
3. L6680–6694 (`kind != YASC_HDR_PUBLIC && !(kind == YASC_HDR_ONLY && (yasc_levels_used & YASC_LVL_PUBLIC))`).
4. L6723–6795 (`yasc_once`, `yasc_header_include`, `yasc_header_module_include`, `yasc_c_uses_bool`).
5. L6798–6837 (`YASC_CH_BEFORE`, `#ifdef __YASC__`, `YASC_CH_AFTER`, `YASC_CH_UNGUARDED` when `kind != YASC_HDR_PRIVATE`).
6. L6839–6856 (`cstr_free`, `tcc_free`).

**Tried.**  Inspected `module.c:6613-6857`; out of the plain-C judge's reach (`-fmodule-header` is only exercised by yasc module header tests).

**Open.**  Not executed under `review_pipeline.py` coverage because the judge never passes `-fmodule-header=`.

## `yasc_check_type`

- hash: 234eebf3c2
- status: draft
- report: yasc-exported-struct-private-enum-bitfield-accepted.md
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Checks recursively that every tag (struct/union by value, or enum anywhere) named by exported type `t` for symbol `v` is exported, and (when `yasc_check_pub` is set) is not restricted to `export private`.

**Needs.**
1. An `enum` tag is rejected if private or `export private` when `yasc_check_pub`, regardless of `by_value` (including through pointers).
2. A bit-field whose underlying type was an `enum` (`VT_BITFIELD` with `t->ref` pointing to an enum tag, because `struct.c:1095` clears `VT_ENUM` from `type1.t`) must still be checked as an enum.
3. A pointer (`VT_PTR`) resets `by_value` to 0 unless it is an array (`VT_ARRAY`), in which case `by_value` is preserved (so arrays of private structs by value are rejected, while pointers to private structs stay opaque).
4. A function type (`VT_FUNC`) checks its return type and every parameter type (via `sym_first`) with `by_value = 1`.
5. A `struct` or `union` (`bt == VT_STRUCT`) with `by_value != 0` rejects a private tag (`yasc_private_tag`) or an `export private`-only tag when `yasc_check_pub` (`yasc_private_only`).

**Checked by.**
1. Lines 936-945 (`IS_ENUM(t->t)`).
2. NOTHING — `struct.c:1095` overwrites `VT_ENUM` with `VT_BITFIELD`; `yasc_check_type` only checks `IS_ENUM(t->t)`, so `enum PrivE e : 3;` in an exported struct compiles with no error and breaks consumers (`CANDIDATES.md` #1).
3. Lines 946-950 (`(t->t & VT_ARRAY) ? by_value : 0`).
4. Lines 951-958 (checks `s->type` and `sym_first(s)` loop with `by_value = 1`).
5. Lines 959-967 (`bt == VT_STRUCT && by_value`, `yasc_private_tag(s)`, `yasc_private_only(s)`).

**Tried.**  `out/probe.yc` (opaque `struct Opaque *`, `enum Color`, `Pub_t` by value); `out/p_enum_bitfield.yc` and `out/p_enum_bitfield_priv_only.yc` tested with `armv8m-tcc -Wall -fsyntax-only` (both exit 0 without the expected diagnostic, confirming #2).

**Open.**  Candidate bug in `CANDIDATES.md` #1 (`p_enum_bitfield.yc`, `p_enum_bitfield_priv_only.yc`).

## `yasc_check_export_members`

- hash: 6e37e27d74
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Iterates over the field chain of exported struct/union `s` (via `sym_first`) and calls `yasc_check_type` with `by_value = 1` on each member.

**Needs.**  None beyond `sym_first` and `yasc_check_type` (inherits `yasc_check_type`'s bit-field enum gap when called on struct members).

**Checked by.**  Lines 973-975 (`sym_first(f)` loop calling `yasc_check_type(&f->type, s->v & ~SYM_STRUCT, 1)`).

**Tried.**  `out/probe.yc`, `out/p_enum_bitfield.yc`.

**Open.**  Nothing beyond `yasc_check_type`.

## `yasc_module_linkage`

- hash: 63f4dfe512
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Settles the linkage of a file-scope declarator `v` in a yasc module, diagnosing `export static` (non-inline), prior private declarations, and un-exported redeclarations of external header/`extern` symbols, emitting `-Wredundant-static` on private `static`, adding `VT_STATIC` to non-`extern` private declarations, and returning whether `v` is exported.

**Needs.**
1. Typedefs return `exported` immediately and run `yasc_check_type` with `by_value = (type->t & VT_BTYPE) != VT_STRUCT` (allowing opaque `typedef struct s t;` while checking arrays/enums).
2. `exported` non-typedefs reject `VT_STATIC` without `VT_INLINE`, reject redeclaration of a prior `YASC_MODULE_OWN` non-exported symbol, check `yasc_check_type(..., 1)`, and clear `VT_INLINE` on plain `export inline` so an out-of-line symbol is emitted for C callers.
3. A non-`exported` definition of an already-`YASC_EXPORT` symbol returns 1 without adding `VT_STATIC`.
4. A private redeclaration (neither `VT_EXTERN` nor `VT_STATIC`) of a file-scope external symbol not owned by the module (`!(s->ymod & YASC_MODULE_OWN)`) is an error ("write 'export' on it").
5. Private `static` triggers `-Wredundant-static` unless inside a `c_header` or shadowing/redeclaring an external header symbol (which keeps C's warning), and non-`extern` private declarations get `VT_STATIC`.

**Checked by.**
1. Lines 986-993.
2. Lines 994-1007.
3. Lines 1008-1009.
4. Lines 1014-1018.
5. Lines 1022-1028.

**Tried.**  `out/probe.yc` (exports, private object/function, `int sub` prototype + definition); `out/p_linkage_diag.yc` (`-Wredundant-static` verified with `armv8m-tcc`: warns `drop 'static' on 'priv_v'`).

**Open.**  Nothing.

## `yasc_module_sym`

- hash: 9b19729be7
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Marks a module declarator's `Sym` `s` as `YASC_MODULE_OWN`, recording exported non-function/non-typedef symbols via `yasc_export_object = 1` and registering exported symbols via `yasc_export_tag(s)`, while skipping non-exported non-`static` non-`typedef` (`extern`) symbols.

**Needs.**
1. Null `s` is a safe no-op.
2. Exported objects (`(s->type.t & VT_BTYPE) != VT_FUNC && !(s->type.t & VT_TYPEDEF)`) set `yasc_export_object = 1` so `.ymi`/`.h` prepend `extern`.
3. Non-exported `extern` declarations (`!(s->type.t & (VT_STATIC | VT_TYPEDEF))`) do not get `YASC_MODULE_OWN`.

**Checked by.**
1. Lines 1035-1036.
2. Lines 1039-1041.
3. Lines 1043-1045.

**Tried.**  `out/probe.yc` (includes exported object `int g_val`, exported functions, typedefs, and private `sub`/`Opaque`).

**Open.**  Nothing.

## `yasc_export_tag`

- hash: b2d610caf6
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Adds `s` once to `yasc_exports`, sets `YASC_EXPORT_PUBLIC` if `yasc_pending_level == YASC_LVL_PUBLIC`, and sets `YASC_EXPORT` on `s->ymod`.

**Needs.**  None beyond the types.

**Checked by.**  Lines 1051-1057 (`!(s->ymod & YASC_EXPORT)` guards duplicate insertion and preserves earlier level).

**Tried.**  `out/probe.yc`.

**Open.**  Nothing.

## `yasc_target_consts`

- hash: c165486bf5
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Once per module (`yasc_target_done`), pushes `VT_CONST` integer 0 symbols for predefined target names (`__arm__`, `__x86_64__`, etc.) that are neither already macros (`define_find`) nor symbols (`sym_find`).

**Needs.**  None beyond the types (does not overwrite existing macros or symbols, so C `#ifdef` keeps its meaning).

**Checked by.**  Lines 1116-1129 (`yasc_target_done`, `!define_find(t) && !sym_find(t)`).

**Tried.**  `out/probe.yc` (`constexpr if (__x86_64__)` evaluates `__x86_64__` as 0 on ARMv8-M).

**Open.**  Nothing.

## `yasc_cif_decl`

- hash: ecc7f40c7b
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Handles file-scope `constexpr if` in a yasc main file: populates target constants, closes or validates tokens inside an active arm (dispatching `typedef`, skipped `alias`, `constexpr`, `;`, or erroring on `TOK_EOF`/other tokens), and begins a new `constexpr if` group.

**Needs.**
1. Runs only in yasc mode in the main file (`tcc_state->yasc && yasc_in_main_file()`).
2. Inside an arm (`yasc_cif_in_arm`): `}` ends the arm (`yasc_cif_arm_end`); `TOK_EOF` errors at `yasc_cif_line`; `typedef` delegates to `yasc_cif_typedef`; `alias` in a skipped arm delegates to `yasc_cif_skipped_alias`; only `TOK_constexpr`, `;`, and active `TOK_ALIAS1` may fall through.
3. A `TOK_constexpr` followed by `TOK_IF` starts a new `constexpr if` (`yasc_cif_begin`, which rejects nesting via `yasc_cif_open`); any other `TOK_constexpr` pushes `TOK_constexpr` back with `unget_tok` and returns 0.

**Checked by.**
1. Lines 1488-1489.
2. Lines 1491-1506.
3. Lines 1507-1517.

**Tried.**  `out/probe.yc` (`constexpr if (__x86_64__) { ... } else { ... }`); `out/p_cif_err.yc` (`armv8m-tcc` rejects `int bad = 1;` inside `constexpr if`).

**Open.**  Nothing.

## `yasc_cif_reset`

- hash: f6635d3588
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Frees and resets all `yasc_cif_*` strings, macro queue, flags, and `yasc_target_done`.

**Needs.**  None beyond the types.

**Checked by.**  Lines 1523-1532.

**Tried.**  Called from `yasc_module_reset`.

**Open.**  Nothing.

## `yasc_at_assert_tok`

- hash: c71640a1c6
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the interned sentinel token ID for `"@assert"`.

**Needs.**  None beyond the types.

**Checked by.**  Line 1582 (`tok_alloc_const("@assert")`).

**Tried.**  `out/probe.yc` (`alias void chk(_Bool e) = @assert;`).

**Open.**  Nothing.

## `yasc_tok_alias_find`

- hash: d355671751
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Looks up `t` in the symbol table and, if it resolves to a file-scope symbol (`!s->sym_scope`), returns the matching entry index in `yasc_tok_alias_name`, else `-1`.

**Needs.**
1. A local declaration (`s->sym_scope != 0`) shadows any file-scope alias of the same name (`-1`).
2. `import M *` resolves plain `t` to `M.name`'s `Sym`, whose `s->v & ~SYM_STRUCT` matches `yasc_tok_alias_name[i]`.

**Checked by.**
1. Lines 1646-1649 (`!s || s->sym_scope`).
2. Lines 1651-1653 (`yasc_tok_alias_name[i] == (s->v & ~SYM_STRUCT)`).

**Tried.**  `out/probe.yc` (uses `rsub`, `chk`, `cplx`).

**Open.**  Nothing.

## `yasc_member_alias_reset`

- hash: 1b0e6bf7f9
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Frees all member-alias token strings and parallel arrays and resets `yasc_nb_member_aliases` to 0.

**Needs.**  None beyond the types.

**Checked by.**  Lines 1901-1909.

**Tried.**  Called from `yasc_module_reset`.

**Open.**  Nothing.

## `yasc_word_alias_target`

- hash: fdd2242f4e
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the target keyword token if `t` is an active file-scope word alias (`nparams < 0`), else `0`.

**Needs.**  None beyond `yasc_tok_alias_find` (`nparams < 0` distinguishes word aliases from function/constexpr aliases).

**Checked by.**  Lines 1916-1917.

**Tried.**  `out/probe.yc` (`alias cplx = _Complex; cplx double z = 6.0;`).

**Open.**  Nothing.

## `yasc_tok_alias_is_assert`

- hash: d419a352b4
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 if `t` resolves to a file-scope alias whose target is `@assert`, else 0.

**Needs.**  None beyond `yasc_tok_alias_find` and `yasc_at_assert_tok`.

**Checked by.**  Lines 1979-1980.

**Tried.**  `out/probe.yc` (`chk(a > 0)`).

**Open.**  Nothing.

## `yasc_literal_params_check`

- hash: 7241d95031
- status: draft
- report: yasc-literal-param-in-nested-fn-ptr-accepted.md
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Errors if a non-`constexpr` function type has any parameter marked `YASC_PARAM_LITERAL`.

**Needs.**
1. Reject any `literal` parameter on a non-`constexpr` function's direct parameter list (`sym_first(type->ref)`).
2. Reject `literal` parameters inside nested function types (a function pointer parameter `void g(void (*cb)(literal int x))`, a function returning a function pointer `void (*h(void))(literal int x)`, or non-`VT_FUNC` declarators/members/typedefs of function pointers).

**Checked by.**
1. Lines 2091-2094 (`for (pa = type->ref ? sym_first(type->ref) : NULL; pa; pa = pa->next)`).
2. NOTHING — `yasc_literal_params_check` does not recurse into `VT_PTR` or nested `VT_FUNC` return/parameter types, and `decl.c:2600` only calls it when `(type.t & VT_BTYPE) == VT_FUNC` (`CANDIDATES.md` #2).

**Tried.**  `out/probe.yc` (positive `constexpr int lit_add(literal int k, int x)`); `out/p_literal_nested.yc` tested with `armv8m-tcc -Wall -fsyntax-only` (exits 0 with no error on `void (*h(void))(literal int x);` and `void g(void (*cb)(literal int x));`, confirming #2).

**Open.**  Candidate bug in `CANDIDATES.md` #2 (`out/p_literal_nested.yc`).

## `yasc_tok_alias_reset`

- hash: e1b515841e
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Frees all token-alias arrays, `cfn` entries, and C-header alias buffers, and resets alias counters and literal-watching state to zero.

**Needs.**  None beyond the types.

**Checked by.**  Lines 2679-2702.

**Tried.**  Called at end of translation unit (`yasc_module_reset`); `out/probe.yc`.

**Open.**  Nothing.

## `yasc_alias_assert`

- hash: dbdb8b6430
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Validates `alias void NAME(T e) = @assert;` (followed by `;`, `void` return, exactly one non-variadic parameter), registers the token alias targeting `@assert`, and if exported with `-fmodule-header`, appends C's variadic `NDEBUG`-guarded assert macro for `NAME` to `yasc_assert_cdefs`.

**Needs.**
1. Reject trailing tokens after `@assert` (`tok != ';'`).
2. Require `void` return type, non-empty parameter list with at most one parameter (`!pa || pa->next`), and non-variadic signature (`FUNC_ELLIPSIS`).
3. Register `v -> yasc_at_assert_tok()` via `yasc_tok_alias_add(v, ..., 1, NULL, NULL)`.
4. Only emit `yasc_assert_cdefs` when `exported && tcc_state->module_header_dir`, setting `yasc_alias_no_cdef = 1` so the normal cdef emitter is suppressed.

**Checked by.**
1. Lines 2715-2716.
2. Lines 2717-2719.
3. Line 2720.
4. Lines 2721-2733.

**Tried.**  `out/probe.yc` (exported `@assert` alias `my_assert` called in `check_and_add`), `out/p_alias_assert_err.yc` (verified `bad_ret` and `bad_args` errors with `armv8m-tcc`), plus direct `armv8m-tcc -fmodule-header` test of `assertmod.h` and importer `import assertmod` / `import assertmod *`.

**Open.**  Nothing.

## `yasc_ns_tok`

- hash: df919927a3
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Constructs and interns the qualified token `"MODULE.NAME"`.

**Needs.**  None beyond the types (`module` and `name` non-NULL NUL-terminated strings).

**Checked by.**  Lines 3191-3197.

**Tried.**  `out/probe.yc` (`import stddef *; import stddef;`).

**Open.**  Nothing.

## `yasc_ns_qualified`

- hash: 1b44cb8cec
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns non-zero when at least one module is loaded and `t` is a user identifier containing `'.'`.

**Needs.**  Callers must ensure `t < SYM_FIRST_ANOM` if anonymous symbols (whose `get_tok_str` is `"L.N"`) can reach it (`module.c:3797` checks `t >= SYM_FIRST_ANOM`).

**Checked by.**  Line 3204 (`t >= TOK_UIDENT && nb_yasc_loaded && strchr(...)`); caller `module.c:3797` checks `t >= SYM_FIRST_ANOM`.

**Tried.**  `out/probe.yc`.

**Open.**  Nothing.

## `yasc_ns_plain_tok`

- hash: cf4ff0362e
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Extracts and interns the plain name after the last `'.'` of a qualified module token `v`, returning 0 if no modules are loaded, `v < TOK_UIDENT`, or `v` has no `'.'`.

**Needs.**  Callers must pass `v < SYM_FIRST_ANOM` (anonymous tokens format as `"L.N"` and contain `'.'`; `decl.c:2661` checks `v < SYM_FIRST_ANOM`, and `module.c` only passes named module symbols).

**Checked by.**  Lines 3211-3215 (`!nb_yasc_loaded || v < TOK_UIDENT`, `strrchr(n, '.')`).

**Tried.**  `out/probe.yc` (`import stddef *;`, `stddef.ptrdiff_t`).

**Open.**  Nothing.

## `yasc_loaded_find`

- hash: afdafc773c
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the loaded module entry matching `name` in `yasc_loaded`, or `NULL`.

**Needs.**  None beyond the types.

**Checked by.**  Lines 3231-3234.

**Tried.**  `out/probe.yc`.

**Open.**  Nothing.

## `yasc_plain_slot`

- hash: cf1e4c1d32
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns a pointer to slot `plain - TOK_IDENT` in `*map`, growing and zero-initializing `*map` if `i >= *len`.

**Needs.**  Callers must pass `plain >= TOK_IDENT` (if `plain == 0`, `plain - TOK_IDENT` would be negative).

**Checked by.**  Lines 3282-3290; callers pass `yasc_ns_plain_tok(q)` on named module exports (`>= TOK_UIDENT`) or interned identifiers (`>= TOK_IDENT`).

**Tried.**  `out/probe.yc` (`import stddef *;`).

**Open.**  Nothing.

## `yasc_star_merge`

- hash: 559e6b1f71
- status: draft
- report: yasc-import-star-merges-struct-and-union-tags.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Merges an existing `import *` slot `old` with another module's export `q`, returning `q` if empty/identical, keeping `old` for compatible typedefs, picking the complete tag (unless the other also exports an identifier of that name) when `yasc_tags_one_type` holds, and returning `-1` on ambiguity.

**Needs.**
1. Empty (`!old`) or identical (`old == q`) resolves to `q`; already-ambiguous (`old < 0`) stays `-1`.
2. Two `VT_TYPEDEF` exports with `is_compatible_types` collapse to `old`.
3. Two tag exports with the same plain name and at least one incomplete resolve to the complete tag only if they are the SAME tag kind (`struct` vs `union` vs `enum`) and the other does not also declare an identifier (`sym_find`) of that name.

**Checked by.**
1. Lines 3305-3308.
2. Lines 3309-3312.
3. Lines 3313-3324 check `!sym_find` and `c >= 0`, but rely on `yasc_tags_one_type(a, b)` which does NOT check tag kind (`struct` vs `union` vs `enum`) -> `CANDIDATES.md` #1.

**Tried.**  `out/probe.yc` (`import stddef *;`); direct `armv8m-tcc` multi-module test (`modA` incomplete `struct Foo`, `modB` complete `union Foo`) produced `error: redeclaration of 'Foo'` instead of ambiguity.

**Open.**  Candidate bug in `CANDIDATES.md` #1.

## `yasc_star_add`

- hash: e7d0724905
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Populates `yasc_star_map` for all of module `m`'s own exports and recursively for its re-exported modules (or name lists).

**Needs.**
1. Every own export `m->own[i]` is merged into `yasc_star_map` via `yasc_plain_slot` and `yasc_star_merge`.
2. Re-exports with a `reexp_only` list add only the listed names (`yasc_star_add_only`); whole re-exports recurse (`yasc_star_add`, terminating because import cycles are rejected).

**Checked by.**
1. Lines 3332-3337.
2. Lines 3340-3344.

**Tried.**  `out/probe.yc` (`import stddef *;`).

**Open.**  Nothing.

## `yasc_tags_one_type`

- hash: 27b66a6683
- status: draft
- report: yasc-import-star-merges-struct-and-union-tags.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 if tag symbols `s1` and `s2` represent the same cross-module tag under C 6.2.7 (at least one incomplete, at least one `.`-qualified, same plain tag name, non-anonymous).

**Needs.**
1. Only active when modules are loaded or compiling a module (`nb_yasc_loaded || tcc_state->yasc_module`).
2. Both tags are non-NULL, non-anonymous (`>= TOK_IDENT && < SYM_FIRST_ANOM`), and at least one is incomplete (`!(s1->c >= 0 && s2->c >= 0)`).
3. At least one tag is `.`-qualified and their plain names (`yasc_tag_plain`) match.
4. Both tags must have the same tag kind (`struct`, `union`, or `enum`: matching `VT_BTYPE | VT_STRUCT_MASK` / `type.t`).

**Checked by.**
1. Lines 3438-3439.
2. Lines 3440-3444.
3. Lines 3445-3449.
4. NOTHING — `yasc_tags_one_type` does not check `s1->type.t == s2->type.t` (nor tag kind); `compare.c:582` and `yasc_tag_complete:3471` check it before calling, while `yasc_star_merge:3315` does not (`CANDIDATES.md` #1).

**Tried.**  Direct `armv8m-tcc` multi-module test (`modA` incomplete `struct Foo`, `modB` complete `union Foo`) confirmed `yasc_tags_one_type` returns 1 across `struct` and `union`, causing `yasc_star_merge` to pick `modB.Foo` and fail `struct Foo *p` with `redeclaration of 'Foo'`.

**Open.**  Candidate bug in `CANDIDATES.md` #1.

## `yasc_stamp`

- hash: 6523957cee
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Fills `YascStamp` `st` with `mtime` (64-bit), `mtime.tv_nsec` (on non-Windows/Apple), and `st_size` (64-bit) of `path`, or all zeros if `path` is NULL/empty or `stat` fails.

**Needs.**  None beyond the types.

**Checked by.**  Lines 5189-5200.

**Tried.**  Exercised whenever `.ymi` is written/read.

**Open.**  Nothing.

## `yasc_mkdirs`

- hash: 19bc45edb4
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Creates each parent directory component along mutable `path` by temporarily NUL-terminating at each `'/'` after `path[0]`.

**Needs.**  Caller passes a non-empty mutable string (`path + 1` must be valid; `yasc_write_if_changed_but` passes `tcc_strdup` of a `.ymi`/`.h` path).

**Checked by.**  Lines 5248-5259 (`path + 1` loop); caller `module.c:5293`.

**Tried.**  Exercised when writing `.ymi` / `-fmodule-header` files.

**Open.**  Nothing.

## `yasc_same_file_but`

- hash: 5dc9d9b4f8
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Compares file `path` against buffer `y` of length `y->n`, returning 1 for an exact match, 2 if everything outside `[skip, skip + skip_len)` matches (with `skip_len > 0 && skip + skip_len <= y->n`), or 0 otherwise.

**Needs.**
1. File length must equal `y->n` (`fread(old, 1, y->n + 1, f) == y->n` rejects both shorter and longer files).
2. Prefix and suffix comparisons guard `skip + skip_len <= y->n` against size underflow.
3. Temporary buffer `old` is freed and `f` is closed on all paths.

**Checked by.**
1. Lines 5270-5271.
2. Lines 5275-5276.
3. Lines 5279-5280.

**Tried.**  Exercised when writing `.ymi` / `-fmodule-header` files.

**Open.**  Nothing.

## `yasc_export_capture`

- hash: f6375c3769
- status: draft
- report: yasc-export-capture-compound-literal-and-enum-typeof.md
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  Captures an `export` declaration's tokens up to `';'`, `'{'` (non-inline function head), or the closing `'}'` (for `inline`/`constexpr` functions), replays them for `decl()`, and hands the saved tokens to `yasc_export_finish`.

**Needs.**
1. Rejects `export` under active `#pragma pack` (`*s1->pack_stack_ptr`).
2. Captures inline `#pragma pack` directives via `pp_pragma_capture = str` and preserves `yasc_constexpr_name` for `constexpr` declarations.
3. Distinguishes a function-definition opening `'{'` from: (a) a `struct`/`union`/`enum` body even when attributes, yasc qualifiers, `union(k)`, or `__typeof__(...)`/`_Alignof(...)` precede `'{'`, and (b) a compound literal initializer `(type){...}` after `'='`.
4. Rejects non-`inline`, non-method function definitions inside an `export` block, and copies full bodies for `inline`/`constexpr` functions with balanced `{}`.

**Checked by.**
1. `module.c:3843-3844`.
2. `module.c:3847,3885-3886`.
3. `module.c:3858-3880` handles attributes, `borrows`/`takes`/`owned`/`union(k)`/`@`, and enum `:`; NOTHING tracks `'='` (initializer context) or `__typeof__(...)`/`_Alignof(...)` in an enum/struct header (`error` in `t06_export_compound_lit.c`, `t19_export_enum_typeof.c`).
4. `module.c:3896-3923`.

**Tried.**
- `t07_export_strip.c` (`same`, 61/69 lines): `export` struct with fields and methods, `export inline` function.
- `t06_export_compound_lit.c` (`error`): `export int cl_val = (int){ 42 };` and `export const int *cl_ptr = (const int[]){ 10, 20 };` falsely rejected as function bodies.
- `t19_export_enum_typeof.c` (`error`): `export enum E : __typeof__(1) { ... };` falsely rejected (whereas non-exported `t19b_enum_typeof_noexport.c` passes).

**Open.**  Lines 3844 (`#pragma pack`), 3853-3854 / 3913-3914 (`TOK_EOF`), 3886 (`export constexpr`), 3898-3899 (non-inline body error) are error/diagnostic paths not separately probed.

## `yasc_ymi_write`

- hash: 10e66f2ba2
- status: draft
- report: module-interface-path-for-output-in-root-dir-is-object-path.md, module-interface-written-next-to-dev-null.md, module-own-import-of-loaded-module-not-recorded.md, yasc-reexport-list-narrows-whole-reexport.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Serializes the module's `.ymi` interface (header, compiler id, source stamp, includes, imports and quiet `~` imports, re-export lists, `c_header` blocks, optional `-fmodule-header=` C text/pieces/includes/notice, privacy flags, identifier table, and token words) and writes it via `yasc_write_if_changed_but`.

**Needs.**
1. `yasc_iface` is non-NULL before `yasc_ymi_tokens` reads it, and every token kind in `yasc_iface` matches `yr_tokens` in `yasc_import`.
2. Every field order and count (`YMI1`, version, compiler id, module name, source path, `YASC_STAMP_WORDS` stamp words at `stamp_at`, header-dir flag, kept includes, imports + `~` quiet imports, re-export lists, `c_header` blocks, C text/pieces/includes/notice when `module_header_dir` is set, `is_private`, `has_private`, string table, token words) matches `yasc_ymi_fresh` and `yasc_import`.
3. `yasc_module_imports` includes all explicit imports above the export section (not dropped when already loaded by `#include`), and `yasc_reexp_lists` does not narrow a module that is also whole-re-exported.
4. `yasc_ymi_pieces` receives matching `names` and `ends` arrays for both primary (`yasc_cheader_pub` or `yasc_cheader`) and private (`yasc_cheader` when `yasc_two_headers()`) C declarations.
5. `yasc_ymi_path` produces a valid `.ymi` path in a writable directory (not colliding with `-o /name.o` or failing on `-o /dev/null`).
6. `yasc_write_if_changed_but` preserves file mtime when only the `YASC_STAMP_WORDS * 4` bytes at `stamp_at` differ.

**Checked by.**
1. Line 5356 (`if (!yasc_iface) yasc_iface = tok_str_alloc();`); `yasc_ymi_tokens` (lines 5082-5168) matches `yr_tokens` (lines 7473-7552).
2. Lines 5360-5470 match `yasc_ymi_fresh` (lines 7295-7350) and `yasc_import` (lines 7879-8084).
3. NOTHING (known open bugs: `module-own-import-of-loaded-module-not-recorded.md` in `yasc_import`, `yasc-reexport-list-narrows-whole-reexport.md` in `yasc_import_decl`/`yasc_ymi_write`).
4. Lines 5424-5441, plus `yasc_ymi_pieces` mismatch guard at line 5866 (`if (nb_names != nb_ends) nb_ends = 0;`).
5. NOTHING (known open bugs: `module-interface-path-for-output-in-root-dir-is-object-path.md`, `module-interface-written-next-to-dev-null.md`).
6. Lines 5367, 5477 (`stamp_at` and `YASC_STAMP_WORDS * 4`), `yasc_write_if_changed_but` (lines 5290-5319).

**Tried.**
- `out/t_ymi_all.c` (`same`, 62/90 lines): exercises module export public/private, `c_header`, `import string`, `import string : strlen`, used `#include <stddef.h>`, quiet `#include <stdlib.h>`, and `yasc_write_if_changed_but`.
- `out/t_ymi_empty.c` (`same`, 46/90 lines): exercises empty module (`!yasc_iface` at line 5357).
- `out/t_ymi.c` (`same`, 61/90 lines), `out/t_ymi_inc.c` (`same`, 55/90 lines), `out/t_ymi_q.c` (`same`, 54/90 lines): exercise combinations of the above.
- Lines 5424-5450, 5454-5457 (`if (s1->module_header_dir)`) could not run cleanly inside the read-only judge sandbox.

**Open.**
- The `-fmodule-header=` branch (lines 5421-5459) was verified by inspection against `yasc_import` and `yasc_header_write_kind`, not executed under `judge`.
