# source/frontend/gen/decl/default_arg.c

## `yasc_default_marker`

- hash: 123a000020
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the stand-in Sym for @src() while a file-scope default is being parsed, else NULL.

**Needs.**  1. marker_on is set only around expr_cond in yasc_default_param.
2. Not inside a function body (local_stack empty).

**Checked by.**  1. line 98-100 set/clear; yasc_default_bind:176 clears after an error.
2. line 66 `!local_stack`.

**Tried.**  none: every condition is checked.

**Open.**  Nested default inside a default (sizeof of a function-pointer type with a default) clears marker_on early; ends in the bind error anyway, not run.

## `defaults_grow`

- hash: 64106b264e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Grows a YascDefaults to N parameters, zero-filling the new entries.

**Needs.**  1. realloc size covers n entries.
2. first allocation initialises fn and v.
3. new entries zeroed (set=0).

**Checked by.**  1. line 74. 2. line 75-76. 3. line 77.

**Tried.**  none: every condition is checked.

**Open.**  nothing

## `yasc_default_param`

- hash: ebf7e7bbe4
- status: draft
- report: yasc-default-arg-static-target-pruned.md
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  Parses and type-converts a yasc file-scope parameter default (`= expr` or `= @src()`) under `DATA_ONLY_WANTED | CONST_WANTED_BIT` and stores it in `*pd`.

**Needs.**
1. Only permitted in active yasc mode (`tcc_state->yasc && !pp_in_c()`) and at file scope (`!local_stack`).
2. Expression is converted to parameter type `pt` (`gen_assign_cast(pt)`) and validated as either `@src()` itself (`marker`) or a non-lvalue constant (`(VT_VALMASK | VT_LVAL | VT_NONCONST) == VT_CONST`).
3. Any static object or function referenced by a stored default argument is kept alive by `prune_unused_statics` at `-O1`+.
4. `marker_on` and `nocode_wanted` are restored after parsing (even across errors via `yasc_default_bind` / `yasc_default_marker`).

**Checked by.**
1. `default_arg.c:88-91`.
2. `default_arg.c:99-107`.
3. NOTHING in `default_arg.c` / `emit.c` — open report `yasc-default-arg-static-target-pruned.md` (reproduced when `g_val` was `static` in `t11`).
4. `default_arg.c:100,102,182`.

**Tried.**
- `t11_yasc_default_alias.c` (`same`, 23/26 lines with non-static `g_val`): `int`, `double`, pointer to global, `@src()`, and struct method default argument.

**Open.**  Error paths (lines 89-91, 107) not directly tested; `yasc-default-arg-rejected-on-fn-returning-fnptr.md` is in `declarator.c`.

## `yasc_default_attach`

- hash: 9e8fc409c5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Records the function type's defaults as pending, sized to the parameter count, until the declarator names the function.

**Needs.**  1. d sized to nparams.
2. pending array grows by one.
3. every pending entry is later bound or freed (yasc_default_bind).

**Checked by.**  1. line 121. 2. line 123-124. 3. yasc_default_bind: lines 181-206 (not in this group).

**Tried.**  none: every condition is checked.

**Open.**  Error paths between attach and bind leak or are cleared by yasc_default_reset only.

## `defaults_find`

- hash: 8134dccebf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the bound defaults of the function named V, or NULL.

**Needs.**  1. bound entries are keyed by name only.

**Checked by.**  1. yasc_default_bind rejects a second set; name is the identifier of the function (single namespace at file scope).

**Tried.**  none: every condition is checked.

**Open.**  Shadowing by a block-scope redeclaration shares the name, so shares the defaults (as C++).

## `first_line`

- hash: afc8f38047
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the line of the first parameter with a default, else 0.

**Needs.**  1. d non-null, n valid.

**Checked by.**  1. caller yasc_default_bind passes a pending entry.

**Tried.**  none beyond the types

**Open.**  nothing

## `default_same`

- hash: 2e64dd0c6d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when two stored defaults are the same value (same symbol or same pooled string, same offset, compatible type).

**Needs.**  1. r and c.i equal means same value (float/double use c.i too).
2. Same sym, or the same pooled literal, means same object.
3. The marker only equals itself.

**Checked by.**  1. line 148 (the repeated float/double defaults in p1.c compare equal). 2. lines 150, 155-156. 3. lines 150-153.

**Tried.**  Repeated declarations with float, double, string and static-address defaults (p1.c): no false `another default`. Alias symbols would give a false error, not a miscompile; not run.

**Open.**  Two symbols of one object (alias) compare different: a rejected valid redeclaration only.

## `defaults_trailing`

- hash: dda57291c0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Errors when a parameter without a default follows one with a default.

**Needs.**  1. every i of d->n visited.
2. `set` reflects every declaration merged so far.

**Checked by.**  1. line 162. 2. caller yasc_default_bind:214 and 237.

**Tried.**  none: the known cases behave; a reports-kind function with no open report.

**Open.**  Not probed with a program.

## `yasc_default_have`

- hash: 21e457b2a9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Tells whether parameter IDX of the direct callee FSYM has a default.

**Needs.**  1. fsym->v names the function whose defaults are bound.
2. idx within d->n.

**Checked by.**  1. caller call.c: dflt_fn is a direct VT_CONST|VT_SYM function. 2. line 247.

**Tried.**  none

**Open.**  nothing

## `yasc_default_push`

- hash: 0576d2c250
- status: draft
- report: yasc-default-arg-static-target-pruned.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Pushes parameter IDX's recorded default for a direct call of FSYM: a fresh @src() for the caller's line if the default is the marker, otherwise a copy of the stored constant SValue.

**Needs.**
1. defaults_find(fsym->v) is not NULL (a record is bound under that name).
2. idx < d->n (idx is in the record).
3. The default at idx was set (not a hole).
4. idx is the declared parameter index (call.c nb_args - nb_implicit_args), so hidden args (struct return, self) do not shift it.
5. The record found by name belongs to the function being called (names are the key, not Syms).
6. The stored SValue is still valid when pushed: sym pointer alive, type already the parameter's type, constant, no stale vreg/lval.
7. A static symbol the default names stays alive for the pruner/linker (alias-symbol class: a Sym for the object, not the object).
8. The call line given is the caller's @src() line.
9. vstack has room (vpushv checks).

**Checked by.**
1. call.c: yasc_default_have (DFLT_NEXT) before every call at 1993/2161/2169.
2. default_arg.c:yasc_default_have, `idx < d->n`.
3. yasc_default_have `d->d[idx].set`, and defaults_trailing (line ~190) makes the tail contiguous.
4. NOTHING beyond the caller's subtraction (call.c 2002 / 2020); tested only by programs below.
5. NOTHING: key is the token number only; dflt_fn is restricted to a VT_FUNC call_func_sym with VT_CONST|VT_SYM, c.i == 0, which is the only guard.
6. default_arg.c: yasc_default_param, line 98-ish: gen_assign_cast(pt) and the VT_CONST/VT_NONCONST check at store time; the pushed copy is not rechecked.
7. NOTHING (known: yasc-default-arg-static-target-pruned.md).
8. call.c: call_line taken from file->line_num at '(' before next().
9. vstack.c: vpushv.

**Tried.**
5. d2.c: file-scope prototypes and a definition repeating defaults, block-scope redeclaration without defaults, call through a pointer, `(g)(5)`, `(0,g)(5,1)`, nested defaulted calls as arguments: same.
6. d1.c: double, float, long long, &garr[3], function address, string literal, signed char/unsigned short/_Bool conversions, nullptr, int-to-double default, nested defaulted calls: same at all levels.
4. d4.c: struct return (hidden arg) with defaults, variadic with default before `...`, float/double, static inline: same. d5.c: yasc method with inout self, repeated calls in loops, &tab[2] default: same.
8. d3.c: @src() default, two @src() defaults, nested ln(ln(..)), multi-line call: same (line is the '(' line).

**Open.**  Defaults across yasc modules with the same function name in two modules (the key is the token only) not tried; -freverse-funcargs path (DFLT_NEXT is off there) not tried; the function was hardly stressed beyond 5 of 6 lines, line 255 ran only in d3. No new bug found.

## `yasc_default_reset`

- hash: 1043bcb4eb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees pending and bound tables and clears marker_on.

**Needs.**  1. every owned pointer freed once and nulled.

**Checked by.**  1. lines 262-269.

**Tried.**  none

**Open.**  nothing

## `yasc_default_bind`

- hash: a5ad3f419c
- status: draft
- report: yasc-default-arg-static-target-pruned.md, yasc-default-arg-rejected-on-fn-returning-fnptr.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: reports

**Says.**  Binds the pending default arguments of a just-ended declarator to the function's name (keyed by token), merges them with an earlier declaration's, and errors on defaults written anywhere but the function's own parameter list.

**Needs.**
1. Every pending default belongs to the declarator's own function type, and is bound to it. Otherwise an error.
2. A declarator with its own function type, built as the name's parameter list, is recognised as own (`own_functype`).
3. No pending list is lost or double-freed on the error path, or left behind on the success path (`nb_pending = 0`).
4. A redeclaration may add a default or repeat one, but not change it: `default_same` must be exact for every constant kind (int, float, double, long long, address plus offset, string, function address).
5. After a merge, "trailing" holds: once a parameter has a default all later ones do.
6. A name has one binding only if every declaration of it is the same function (the key is the token, with no scope).
7. A default on a redeclaration with a different parameter count is not mis-merged or indexed out of range.
8. The default's value has no dangling symbol (static target kept for the pruner).

**Checked by.**
1. default_arg.c:188 and :190-201.
2. decl.c:2542 (`declarator_last_functype`), but see the new bug: it names the LAST list built, not the name's own.
3. :193-198 and :204.
4. :148-156 (a1.c float/double/long long, b3.c, c4.c: the same value is accepted, a different one refused).
5. :214 and :237 (b2.c: a default added on the definition for a middle parameter).
6. NOTHING (the key is the token; tried, see below).
7. :217-221: the new one is dropped, the earlier type check reports the conflict (not run by my programs: lines 219-220 never ran).
8. NOTHING: known bug, yasc-default-arg-static-target-pruned.md (b1.c is a hit, from it).

**Tried.**
- a1.c: float, double and long long defaults repeated on declaration and definition: same.
- a3.c: a function-typed parameter or a local pointer named like a function with defaults: no defaults leak: same.
- a4.c, b3.c: local block declaration of the function, repeated declarations, several declarators: same.
- b1.c: `&arr[1]` default of a static array: hit, known pruned-static report.
- b2.c, c4.c: middle default added on definition: merged. A different default: refused with the right message.
- c1.c: variadic function with a default, `int p(int a=1), q(int b=2);`: same.
- c3.c: typedef'd function type with a default: refused by design (a typedef).
- c5.c: NEW BUG, a function returning a function pointer cannot take a default: default-arg-rejected-on-fn-returning-fnptr.md.

**Open.**  Lines 192-199 (mixed pending where mine was found first), 206, 219-220 (count mismatch), 230-231, 234 never ran. Calls through a different scope's same-named function (key is the token) were only tried with local declarations and pointers. Two identical strings in different sections (:155) not tried. The default is only judged on this function's side; no call-site check.
