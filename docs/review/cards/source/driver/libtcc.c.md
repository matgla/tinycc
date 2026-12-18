## `tcc_fe_warning`

- hash: 402ca7705f
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Reports a value-dependent frontend warning for the current parse position at most once per `(option, file, line, message)` in the unit, silenced in `const_eval` speculative parses and system headers.

**Needs.**
1. `warn_offset` is a valid `offsetof(TCCState, warn_*)` field within `DIAG_W_SIZE` (`< 128`), and the diagnostic is skipped when `-w` is active or the warning option is off everywhere in the unit (`diag_snaps_or` and live flag both clear).
2. Value-dependent warnings are suppressed during `const_eval`'s speculative parse (`fe_speculative`) without marking the warning as shown or setting `diag_spec_dropped`.
3. Repeated parses of the same body (inline expansions, deferred/check-only inline parses) report each distinct warning on a line the same number of times without duplicating across parses.
4. Warnings in system headers and inside macros defined in system headers are suppressed unless `-Wsystem-headers` is set.

**Checked by.**
1. `source/include/tcc.h:4152` (`tcc_fe_warning_c` passes `offsetof(TCCState, sw)`), `libtcc.c:2285` (`warn_none`), `libtcc.c:2287` (`diag_snaps_or` and live `WARN_ON`), `libtcc.c:1891-1909` (`diag_state_at` per-line `#pragma diagnostic` state in `error1`).
2. `libtcc.c:2285` (`value_dependent && s1->fe_speculative` returns before line 2302).
3. `libtcc.c:2309-2313` (`diag_once_set` keyed by `diag_parse` for per-parse occurrence index `k` and globally by `(h, k)`).
4. `libtcc.c:1875` (`diag_in_sys_header`) and `libtcc.c:2293` (`!at_line && !s1->warn_system_headers && tcc_sys_macro_prev()`); note `tcc_sys_macro_prev()` (`tccpp.c:462-497`) requires both the lookahead and preceding token to come from the system macro (NOTHING for unparenthesized system macros whose binary operator closes on a user `;`/`)`).

**Tried.**  `out/p6_fe_warning.c` (`same`: tested direct warnings, `const_eval` speculative fold, `static inline` replay, two calls on one line, `#pragma diagnostic push/ignored/error/pop`, and parenthesized system macro `SYS_SHL`); `out/p11_limit_level_controls.c` (`same`).

**Open.**  Unparenthesized system macros (`#define M(x) (x) << 33` in `SYS_M(x);`) where the operator is reduced after `next()` reads the user token ending the macro (`pp_sys_tok(1)` in `tccpp.c`).

## `tcc_warning_shown_at`

- hash: 590547a369
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  Returns 1 if warning `woff` is active and not suppressed by `-w`, `#pragma diagnostic`, or a system header at `(fname, line)`, and 0 otherwise.

**Needs.**
1. `woff` is a valid `offsetof(TCCState, warn_*)` offset (`>= offsetof(TCCState, warn_none)` and `< offsetof(TCCState, warn_num)`).
2. The state at `(fname, line)` reflects `#pragma diagnostic` in force at that line (falling back to the command line when `fname` is NULL, `line` is 0, or no `#pragma` applies), and returns 0 when `-w` (`w[0]`) is on or `WARN_ON` is clear.
3. Warnings inside a system header (`tcc_sys_file(s1, fname, line)`) return 0 unless `-Wsystem-headers` (`warn_system_headers`) is set or `fname` is NULL.

**Checked by.**
1. `source/ir/taint.c:2107` (sole caller passes `offsetof(TCCState, warn_tainted_format)`).
2. `libtcc.c:1468-1470` (`diag_state_at(s1, fname, line)` and `w[0] || !(w[woff - offsetof(TCCState, warn_none)] & WARN_ON)`).
3. `libtcc.c:1471` (`s1->warn_system_headers || !fname || !tcc_sys_file(s1, fname, line)`).

**Tried.**  `out/p10_taint_shown_at.c` (`same`, all 5 lines ran: tested active, `#pragma diagnostic ignored "-Wtainted-format"`, and `#pragma GCC system_header` calls).

**Open.**  Only consulted by `taint.c` for `-Wtainted-format`; if ever called for a `WD_STRICT` option with `-w` (`w[0]`), line 1469 would return 0 without checking `diag_is_strict`.

## `diag_once_hash`

- hash: dddaa4c3a5
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Computes a non-zero 32-bit FNV-1a hash identifying `(ns, key, file, line, text)` for the unit's report-once hash table.

**Needs.**
1. `file` is pointer-canonicalized (`tcc_filename_intern` or NULL) so equal filenames hash identically.
2. Returned hash is never 0 (since 0 marks an empty slot in `s1->diag_once`).
3. Distinct `(ns, key, file, line, text)` tuples do not collide in 31 bits (`h | 1`).

**Checked by.**
1. Callers `libtcc.c:1568`, `1575` (`tcc_diag_file`), `libtcc.c:2289` (`tcc_diag_file`), `libtcc.c:4383`, `4393` (`tcc_filename_intern`), `unused.c:158`, `179` (`tcc_filename_intern`).
2. `libtcc.c:1493` (`return h | 1;`).
3. NOTHING (open-addressed table stores only the 31-bit hash without storing keys; probabilistic collision risk ~2^-31).

**Tried.**  `out/p6_fe_warning.c`, `out/p7_diag_once_first_marked.c`, `out/p8_sys_header_replay.c`, `out/p10_taint_shown_at.c`, `out/p11_limit_level_controls.c`, `out/p12_coverage_rest.c` (all `same`, all 9 lines ran).

**Open.**  On 64-bit targets (`x86_64`), `(unsigned)(uintptr_t)file` (line 1488) folds only the low 32 bits of the interned pointer.

## `tcc_diag_once`

- hash: edf4461abf
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Forwards `(ns, key, file, line, text)` through `diag_once_hash` to `diag_once_set` to query or record whether a diagnostic key has already been seen.

**Needs.**  none beyond the types (trivial wrapper; requires `file` interned or NULL as for `diag_once_hash`).

**Checked by.**  `libtcc.c:1501`.

**Tried.**  `out/p7_diag_once_first_marked.c`, `out/p8_sys_header_replay.c`, `out/p12_coverage_rest.c` (`same`, all 2 lines ran).

**Open.**  nothing.

## `diag_once_set`

- hash: 48adc6291e
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Looks up hash `h` in `s1->diag_once` (inserting it when `insert` is non-zero), returning 1 if `h` was absent and 0 if already present.

**Needs.**
1. `h != 0` so 0 remains an unambiguous empty-slot sentinel.
2. Lookup (`insert == 0`) on an unallocated table (`s1->diag_once == NULL`) does not dereference NULL and returns 1 (absent).
3. Table capacity is a power of two and grows before load exceeds 0.5, rehashing all non-zero entries so linear probing always terminates on an empty slot.

**Checked by.**
1. `diag_once_hash` (`libtcc.c:1493`), `diag_vwarn_once` (`libtcc.c:2310, 2312`) force `| 1`.
2. `libtcc.c:1508-1511` (`if (!s1->diag_once) { if (!insert) return 1; }`).
3. `libtcc.c:1513-1529` (allocates `64` or doubles `diag_once_cap` when `2 * (nb_diag_once + 1) > diag_once_cap`, rehashes into zeroed table) and `1530-1544` (`mask = cap - 1`, linear probe).

**Tried.**  `out/p7_diag_once_first_marked.c` (triggered table growth past 32 entries, hitting lines `1519-1524`, `same`), `out/p12_coverage_rest.c` (lookup on empty table hitting line `1511`, `same`).

**Open.**  `s1->diag_once_cap` is signed `int` (`cap = 2 * diag_once_cap`), safe for realistic diagnostic counts.

## `tcc_diag_first`

- hash: 7763a96ddc
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Records `(DIAG_ONCE_PLACE, key, current_file, line)` in the unit's report-once table and returns 1 only on the first call for that location and key.

**Needs.**
1. Uses the canonical diagnostic filename (`tcc_diag_file(NULL)`, handling `diag_replay_file` and `:asm:`/`:paste:` pseudo-files) so inline replays match the definition file.
2. Clamps non-positive `line` (`<= 0`) to `1` consistently with `tcc_diag_marked`.
3. `key` fits `DIAG_KEY(kind, extra)` without colliding across different statement-check kinds (`DIAG_KEY_*`).

**Checked by.**
1. `libtcc.c:1568` (`tcc_diag_file(NULL)`).
2. `libtcc.c:1568` (`line <= 0 ? 1 : line`).
3. `source/include/tcc.h:4191-4201` (distinct 4-bit low kind tags) and callers in `block.c`, `infix.c`, `symtab.c`, `tccpp.c`.

**Tried.**  `out/p7_diag_once_first_marked.c`, `out/p12_coverage_rest.c` (`same`, all 2 lines ran).

**Open.**  Two `switch` fallthroughs or `if` checks of the same kind on the same line share one key and deduplicate after the first.

## `tcc_diag_marked`

- hash: 865a3f749f
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Queries without inserting whether `tcc_diag_first(s1, line, key)` has already marked `(current_file, line, key)`.

**Needs.**
1. Key, namespace (`DIAG_ONCE_PLACE`), filename (`tcc_diag_file(NULL)`), and line normalization (`line <= 0 ? 1 : line`) match `tcc_diag_first` identically.
2. Query uses `insert = 0` and negates `tcc_diag_once` without mutating `s1->diag_once`.

**Checked by.**
1. `libtcc.c:1575` matches `libtcc.c:1568` in every argument except `insert = 0`.
2. `libtcc.c:1575` (`!tcc_diag_once(..., 0)`).

**Tried.**  `out/p7_diag_once_first_marked.c`, `out/p12_coverage_rest.c` (`same`, all 2 lines ran).

**Open.**  nothing.

## `diag_sys_at`

- hash: 2d09ba47da
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 if `(name, line)` (or `f` when not replaying another file) is inside a system header, and 0 otherwise.

**Needs.**
1. `f` is non-NULL and `name` is an interned filename pointer matching `s1->sys_files[i].name`.
2. During an inline expansion (`s1->diag_replay_file` set), `f->sys` of the caller file is ignored and `name` (the replayed body's file) decides via `s1->sys_files`.
3. When `f` is read directly (`!s1->diag_replay_file`), `f->sys` returns 1 immediately; for replayed/deferred bodies (`f->sys == 0`), `line >= sys_files[i].line` distinguishes lines before vs from `#pragma GCC system_header` onward.

**Checked by.**
1. `libtcc.c:2249-2258` (`!file` checked before `tcc_diag_file(&f)`, which returns interned `name`).
2. `libtcc.c:2227` (`if (f->sys && !s1->diag_replay_file) return 1;`).
3. `libtcc.c:2227-2234` (`f->sys` fast-true, then `sys_files` lookup comparing `line >= s1->sys_files[i].line`).

**Tried.**  `out/p6_fe_warning.c`, `out/p8_sys_header_replay.c`, `out/p12_coverage_rest.c` (`same`; tested inline functions before and after `#pragma GCC system_header`).

**Open.**  Lines 2228-2230 and 2234 were not exercised together in a single `same` run when `f->sys` was set outside a replay.

## `tcc_in_sys_header`

- hash: 042f6fd0d3
- status: draft
- report: sys-header-macro-fe-unused-not-quiet.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 when the current reporting position is in a system header (unless `-Wsystem-headers` is enabled), and 0 otherwise.

**Needs.**
1. `-Wsystem-headers` (`s1->warn_system_headers`) always returns 0 so diagnostics in system headers are emitted.
2. Outside a parse (`!file`) returns 0; pseudo-files starting with `:` (`:asm:`, `:paste:`) are unwrapped to the enclosing real `BufferedFile`.
3. Fast path (`!diag_replay_file && !nb_sys_files`) agrees with `diag_sys_at` on `f->sys`.
4. Expansions of macros defined in system headers are treated as system-header positions so callers (`fe_check_on`, `uu_in_sys`) that emit with explicit `%i:` / `at_line` stay quiet.

**Checked by.**
1. `libtcc.c:2247-2248`.
2. `libtcc.c:2249-2250`, `2254-2255`, and `tcc_diag_file` (`libtcc.c:1553-1555`).
3. `libtcc.c:2251-2259` and `2227`.
4. NOTHING (`tcc_in_sys_header` does not consult `tcc_sys_macro_prev()` / `tcc_sys_macro_here()`, and callers pass explicit line numbers that bypass `error1`'s `!line && tcc_sys_macro_prev()` guard at `libtcc.c:1883`).

**Tried.**  `out/p5_sys_macro_fe_unused.c` (`o0`: `SYS_EMPTY(x)` and `SYS_UNUSED()` from `# 1 "sys.h" 3` falsely warn with `-Wempty-body` and `-Wunused-variable`); `out/p8_sys_header_replay.c`, `out/p9_sys_headers_flag.c` (`same`).

**Open.**  nothing.

## `tcc_add_include_path`

- hash: 21eb69c8b6
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Splits `pathname` on path separators and appends the directories to `s->include_paths`, returning 0.

**Needs.**  none beyond the types (trivial wrapper calling `tcc_split_path`).

**Checked by.**  `libtcc.c:2911-2912`.

**Tried.**  `out/p6_fe_warning.c`..`p12_coverage_rest.c` (`same`, all 3 lines ran via `arm_cc` `-I` flags).

**Open.**  nothing.

## `warn_user_set`

- hash: 7373729f6a
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Marks warning option index `i` in `s->warn_user` as explicitly set by the user so `tcc_safe_defaults` preserves it.

**Needs.**  none beyond the types (trivial bit-set; `0 <= i < 128` enforced at compile time by `options_W_fit_warn_user` at `libtcc.c:3946`).

**Checked by.**  `libtcc.c:3756`, `3946`.

**Tried.**  `out/p6_fe_warning.c`..`p12_coverage_rest.c` (`same`, all 3 lines ran).

**Open.**  nothing.

## `warn_option_name`

- hash: 7257312754
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Looks up and returns the `-W` option name string for a `TCCState` warning offset `wnum` relative to `warn_none`, or NULL if none matches.

**Needs.**  none beyond the types (trivial table lookup over `options_W`).

**Checked by.**  `libtcc.c:3939-3942`.

**Tried.**  `out/p11_limit_level_controls.c` (`same`, 4 of 5 lines ran; line 3942 is the `return NULL` fallback).

**Open.**  nothing.

## `diag_option`

- hash: 960f3fa1be
- status: draft
- report: pragma-diag-option-strips-equals-value.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Looks up a `-W` option name in `options_W` for `#pragma diagnostic` and `warn_user_set`, stripping any `=...` suffix before matching.

**Needs.**
1. Exact option names match their `FlagDef` entry in `options_W`, and unknown names return NULL.
2. Stripping `=...` only matches options that accept a value (`=limit` or `=level`) and rejects or handles `=0` / `=N` appropriately rather than silently toggling non-parameterized options or misinterpreting `=0` as enabling the warning.

**Checked by.**
1. `libtcc.c:4225-4228` (`!strncmp(p->name, name, len) && !p->name[len]`, `return NULL`).
2. NOTHING (`strchr(name, '=')` at line 4223 strips `=...` unconditionally for every option in `options_W`, and `tcc_pragma_diagnostic` never reads the value after `=`).

**Tried.**  `out/p4_pragma_ab_zero.c` (`o0`: `#pragma GCC diagnostic warning "-Warray-bounds=0"` enables `-Warray-bounds` and emits a false warning); `out/p12_coverage_rest.c` (`same`, all 7 lines ran, including unknown option `-Wnonexistent-warning`).

**Open.**  nothing.

## `set_limit_flag`

- hash: a748dc4db6
- status: draft
- report: set-level-limit-flag-drops-wno-error.md
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  Parses `-W[no-|error=]{frame-larger-than,stack-usage}[=N]` into `TCCState` limit, set, and warning flags, returning 1 if handled, 0 if another option, or -1 on error.

**Needs.**
1. Matches only `"frame-larger-than"` and `"stack-usage"` (plus `no-` and `error=` prefixes) at end-of-string or `'='`.
2. `-Wno-{frame-larger-than,stack-usage}` clears `*set` and `*w`; `-Werror=<name>` without `=N` returns 0 so `set_flag` sets `WARN_ERR`; missing `=N` without `error=` or `no-` reports an error and returns -1.
3. Size argument `N` is a valid non-negative decimal integer (rejecting empty, trailing junk, negative values, or overflow).
4. Enabling `-W<name>=N` preserves both `WARN_ERR` and `WARN_NOE` from an earlier `-Werror=<name>` or `-Wno-error=<name>`.
5. `diag_option(names[i])` is non-NULL so `warn_user_set` receives a valid `options_W` index.

**Checked by.**
1. `libtcc.c:4428-4433` (`strstart` and `(*v && *v != '=')`).
2. `libtcc.c:4437-4451` (`no` clears `*set = 0, *w = 0`; `!*v` returns -1 unless `err`, else 0).
3. `libtcc.c:4455-4460` checks `!v[1] || *end`; NOTHING for leading `'-'` (e.g. `-Wstack-usage=-1` accepted as `ULLONG_MAX` by `strtoull`) or `ERANGE` overflow.
4. NOTHING (`libtcc.c:4462` does `(*w & WARN_ERR) | WARN_ON`, dropping `WARN_NOE`).
5. `options_W` lines `3840-3841` contain `"frame-larger-than"` and `"stack-usage"`.

**Tried.**  `out/p2_limit_drops_noe.c` (`o0`: `-Wno-error=stack-usage -Wstack-usage=8 -Werror` emits `error:` instead of `warning:`); `out/p11_limit_level_controls.c` (`same`, 25 of 29 lines ran).

**Open.**  Leading `-` / whitespace / `ERANGE` in `strtoull(v + 1, &end, 10)` (line 4455) was observed via CLI (`tcc -Wstack-usage=-1` exits 0 vs gcc error) but not judged via `// diag:` since invalid-CLI-flag rejection is outside `judge_diag`.

## `set_level_flag`

- hash: eb22c05c92
- status: draft
- report: set-level-limit-flag-drops-wno-error.md, stale-array-bounds-level-after-wno.md
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  Parses `-W[error=]{alloc-size-larger-than,stringop-overflow,format-overflow,format-truncation,array-bounds}=N` (and sets level 1 for plain `-Warray-bounds`), returning 1 if handled, 0 if not, or -1 on bad value.

**Needs.**
1. Matches only the 5 named options with `'='`, and sets `array_bounds_level = 1` for plain `-Warray-bounds` without consuming it (so `set_flag` sets `warn_array_bounds`).
2. Rejects empty, non-numeric, or out-of-range level `N` (`> 2` for `array-bounds`, `> 4` for the other 3 level options) with -1.
3. `N == 0` (or `N >= 0xffffffffull` for `alloc-size-larger-than`) clears `*w = 0`; otherwise enables `WARN_ON` while preserving both `WARN_ERR` and `WARN_NOE`.
4. `-Wno-array-bounds` followed by `-Wall` does not retain an earlier `array_bounds_level = 2`.
5. `diag_option(names[i])` is non-NULL so `warn_user_set` receives a valid `options_W` index.

**Checked by.**
1. `libtcc.c:4483-4492`.
2. `libtcc.c:4493-4498` (`!v[1] || *end || (i && n > (i == 4 ? 2 : 4))`); NOTHING for leading `'-'` on `i == 0` (`-Walloc-size-larger-than=-1` silently accepted as `ULLONG_MAX` and disables the warning).
3. `libtcc.c:4511-4514` clears `*w = 0` for `0`/`>= 0xffffffffull`; NOTHING for preserving `WARN_NOE` (`line 4514` writes `(*w & WARN_ERR) | WARN_ON`).
4. NOTHING (`set_level_flag` returns 0 on `-Wno-array-bounds` and `-Wall`, so `set_flag` toggles `warn_array_bounds` while leaving `array_bounds_level` at 2).
5. `options_W` lines `3876, 3910-3913` contain all 5 option names.

**Tried.**  `out/p1_level_drops_noe.c` (`o0`: `-Wno-error=array-bounds -Warray-bounds=2 -Werror` emits `error:` instead of `warning:`); `out/p3_stale_ab_level.c` (`o0`: `-Warray-bounds=2 -Wno-array-bounds -Wall` still runs level 2); `out/p11_limit_level_controls.c`, `out/p12_coverage_rest.c` (`same`, covering 30 of 31 lines across both, all except error-return line 4496).

**Open.**  `-Walloc-size-larger-than=-1` negative-input handling via `strtoull` (same CLI behavior as `set_limit_flag`).

## `tcc_vwarning_once`

- hash: 78884716a9
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  Forwards a non-value-dependent frontend warning `(woff, at_line, fmt, ap)` to `diag_vwarn_once`, updating `tcc_state->diag_last_shown` for follow-up notes.

**Needs.**  None beyond the types (trivial forwarding wrapper to `diag_vwarn_once`).

**Checked by.**  trivial.

**Tried.**  `out/p01_diag_warn_once.c`, `out/p02_yasc_diag.c`, `out/p04_yasc_runtime.c`, `out/p05_warning_once_calls.c`: all `same`, 3/3 lines ran.

**Open.**  Nothing.

## `_tcc_warning_once`

- hash: a721c1589d
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  Variadic wrapper that forwards `(woff, at_line, fmt, ...)` to `tcc_vwarning_once`.

**Needs.**  None beyond the types (trivial variadic forwarder to `tcc_vwarning_once`).

**Checked by.**  trivial.

**Tried.**  `out/p05_warning_once_calls.c`: `same`, 5/5 lines ran (via `tcc_warning_once` and `tcc_warning_once_at`).

**Open.**  Nothing.

## `_tcc_note`

- hash: 463a8cc7a2
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  Variadic wrapper that emits an `ERROR_NOTE` diagnostic via `error1` when the preceding diagnostic was shown.

**Needs.**  None beyond the types (trivial variadic forwarder; `tcc_state` non-NULL and `diag_last_shown` gating are handled by `TCC_SET_STATE` / `error1:1847-1850`).

**Checked by.**  trivial.

**Tried.**  `out/p01_diag_warn_once.c`, `out/p05_warning_once_calls.c`: both `same`, 5/5 lines ran.

**Open.**  Nothing.

## `tcc_open_bf`

- hash: b4382d5d43
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Allocates and pushes a `BufferedFile` onto `file`, plants `CH_EOB` at `buffer + initlen`, and sets the buffer's `yasc` dialect and `s1->main_file`.

**Needs.**
1. `initlen >= 0` so `bf->buf_end = bf->buffer + initlen` does not write `CH_EOB` out of bounds (`buflen = initlen ? initlen : IO_BUF_SIZE`).
2. `filename` fits in `sizeof(bf->filename)` (1024 bytes) without silent truncation diverging `bf->filename` from `s1->main_file` / `yasc_files`.
3. Internal buffers (`filename[0] == ':'`) inherit `file->yasc` (or `0` if `file == NULL`) without overwriting `s1->main_file`, while real filenames never start with `:`.
4. Non-internal top-level file (`!file && s1->yasc_std`) enables `bf->yasc = 1` and marks `filename` in `s1->yasc_files`; nested non-internal files look up `tcc_yasc_file(s1, filename)`.
5. `s1->yasc` and `tok_flags` are initialized for the new buffer and previous `file` / `tok_flags` are saved for `tcc_close`.

**Checked by.**
1. NOTHING (`initlen` is trusted from callers: `0`, `strlen(str)`, or `CString.size`).
2. NOTHING (`pstrcpy` at line 2362 silently truncates `bf->filename` at 1023 chars while lines 2376 and 2381 intern full `filename`).
3. Lines 2371-2372 and 2380 (`filename[0] == ':'` guard); NOTHING prevents a real source filename starting with `':'` from being treated as an internal buffer.
4. Lines 2373-2379 and 2382.
5. Lines 2367-2368 and 2383-2384.

**Tried.**  `out/p02_yasc_diag.c` (`same`, 26/26 lines ran); `out/p01_diag_warn_once.c`, `out/p03_open_close_bf.c`, `out/p04_yasc_runtime.c`, `out/p05_warning_once_calls.c`, `out/p06_debug_yasc.c` (all `same`, 24/26 lines ran).

**Open.**  Paths >= 1024 bytes and real filenames starting with `:` were not tested; `module.c:7726` passes `m->name` (which only matches `yasc_files` if a module shares a filename, immediately overridden by `#pragma tcc c_begin`).

## `tcc_close`

- hash: 7698342ce1
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Closes the active `BufferedFile` (`file`), frees its owned resources (`fd > 0`, heap `true_filename`, `src_copy`), pops `file`, and restores `tok_flags` and `s1->yasc`.

**Needs.**
1. `file` is non-NULL on entry.
2. Stdin (`bf->fd == 0`) is not closed, while file descriptors `> 0` are closed and their line count added to `total_lines`.
3. `bf->true_filename` is freed only when heap-allocated (`!= bf->filename`), and `bf->src_copy` is freed when present.
4. `file`, `tok_flags`, and `s1->yasc` (when `file` remains non-NULL) are restored to the enclosing buffer's values.
5. Closing `<command line>` records the `"predef macros"` init stamp.

**Checked by.**
1. NOTHING (relies on paired `tcc_open_bf`/`tcc_close` callers or `preprocess_end` loop `while (file)`).
2. Lines 2395-2399 (`bf->fd > 0`); `total_lines` is not incremented for stdin (`fd == 0`).
3. Lines 2400-2406.
4. Lines 2407-2410 (`s1->yasc` is left as-is when popping the last `file == NULL`).
5. Lines 2393-2394.

**Tried.**  `out/p03_open_close_bf.c` (exercises `#line` setting `true_filename != filename`), `out/p01_diag_warn_once.c`, `out/p02_yasc_diag.c`, `out/p04_yasc_runtime.c`, `out/p05_warning_once_calls.c`, `out/p06_debug_yasc.c`: all `same`, 17/19 lines ran (not: 2404-2405 `src_copy` for stdin).

**Open.**  Lines 2404-2405 (`bf->src_copy`) only run when reading from stdin (`-`), which `judge` does not invoke; verified stdin `-x c -` builds via CLI (`echo 'int main(void){return 0;}' | ./armv8m-tcc -ccompat -vvv -x c - -o /tmp/test_libtcc/stdin.o`).

## `_tcc_open`

- hash: dc510716c9
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Opens `filename` read-only (mapping `"-"` to fd `0`), logs `-vv`/`-vvv` include traces, and returns the descriptor or `< 0` on error.

**Needs.**
1. `filename` is non-NULL; `"-"` maps to stdin fd `0` without calling `open("-")`.
2. Verbose level `2` prints only successful opens (`fd >= 0`) and level `3` prints both found (`->`) and not-found (`nf`), indented by include stack depth.
3. Returned fd is non-negative iff open succeeded.

**Checked by.**
1. Lines 2417-2420; NOTHING checks `filename != NULL`. Note line 2418 reassigns local `filename = "<stdin>"` for logging only, so callers (`tcc_open`, `tcc_compile`) keep `"-"`.
2. Lines 2421-2422.
3. Lines 2417-2423 (`open` returns `-1` on failure).

**Tried.**  `out/p01`..`out/p06`: all `same`, 5/7 lines ran (not: 2418 `"-"`, 2422 `-vv`/`-vvv`). CLI check `echo 'int main(void){return 0;}' | ./armv8m-tcc -ccompat -vvv -x c - -o /tmp/test_libtcc/stdin.o` printed `-> <stdin>`.

**Open.**  Lines 2418 (`"-"`) and 2422 (`verbose == 2/3`) are CLI-only paths not reachable through `judge`.

## `tcc_open`

- hash: 43fa56b689
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Opens `filename` via `_tcc_open` and, on success, pushes a new `BufferedFile` via `tcc_open_bf` with `file->fd` set, returning `0` or `-1`.

**Needs.**
1. On `_tcc_open` failure (`fd < 0`), no `BufferedFile` is pushed and `-1` is returned.
2. On success, `tcc_open_bf` receives the opened `filename` (not `"<stdin>"` if `"-"`) and `file->fd` stores `fd`.

**Checked by.**
1. Lines 2428-2430.
2. Lines 2431-2433.

**Tried.**  `out/p01`..`out/p06`: all `same`, 6/7 lines ran (not: 2430 `fd < 0` failure path, since `judge` programs compile cleanly without missing `#include`s).

**Open.**  Missing-include `fd < 0` path (line 2430) in `judge` (verified via CLI `-ccompat m1.yc m2.c` without stdio path: `m2.c:1: error: include file 'stdio.h' not found`).

## `yasc_file_enter`

- hash: 240e988647
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Saves the `-W` option table and C/yasc dialect flags (`cversion`, `ccompat`, `yasc_std`, `strict_lifetime`, `fortify`) into `v` and clears `s->ccompat` for a `.yc` unit.

**Needs.**
1. Every `-W` byte indexed by `options_W` is saved so `tcc_safe_defaults` / `tcc_implied_warnings` / `#pragma diagnostic` changes during the `.yc` file can be undone.
2. Dialect fields (`cversion`, `ccompat`, `yasc_std`, `strict_lifetime`, `fortify`) and per-unit yasc tracking (`yasc_files` / `nb_yasc_files`) are isolated from following regular-C files.
3. `s->ccompat` is cleared before `tcc_safe_defaults` runs.

**Checked by.**
1. Lines 2457-2460 (`v->warn` allocated for `options_W_count()` bytes).
2. Lines 2461-2465 save `cversion`, `ccompat`, `yasc_std`, `strict_lifetime`, `fortify`; NOTHING saves or clears `s->yasc_files` / `s->nb_yasc_files`, so `tcc_yasc_unit(s)` remains true in subsequent `.c` files of the same `TCCState`.
3. Line 2466.

**Tried.**  0 lines ran in `judge` (`judge` cannot pass `-ccompat` together with `.yc`). CLI test `./armv8m-tcc -ccompat -nostdlib -mcpu=cortex-m33 -mthumb -mfloat-abi=soft -fsyntax-only /tmp/test_libtcc/m1.yc /tmp/test_libtcc/m2b.c` confirmed `m1.yc` emitted yasc `-Wmissing-prototypes` while `m2b.c` did not.

**Open.**  Unreachable in `judge` (requires `.yc` + `-ccompat`). Effect of leaked `s->nb_yasc_files` on subsequent C files in multi-file `-ccompat` compiles (e.g. `tcc_yasc_unit(s)` in `attribute.c:975,1001` and `lifetime.c:154,170,14809`) was not reproduced to a miscompile or false error.

## `yasc_file_leave`

- hash: 869bbf591b
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Restores the saved `-W` option bytes and dialect fields from `v`, frees `v->warn`, and calls `unused_options_changed(s)`.

**Needs.**
1. All saved `-W` bytes and dialect flags (`cversion`, `ccompat`, `yasc_std`, `strict_lifetime`, `fortify`) are restored and `v->warn` is freed.
2. `unused_on` and `yasc_files` / `nb_yasc_files` are accurate for the next compilation unit.

**Checked by.**
1. Lines 2471-2479.
2. Line 2480 calls `unused_options_changed(s)` (which only sets `s->unused_on = 1`, never clears it; `unused_unit_begin` in `state.c`/`unused.c` resets `unused_on = 0` at next `tccgen_compile`); NOTHING resets `s->yasc_files` / `s->nb_yasc_files`.

**Tried.**  0 lines ran in `judge` (paired with `yasc_file_enter`, requires `.yc` + `-ccompat`). Verified via CLI multi-file run (`m1.yc m2b.c` above) that `warn_*` and `ccompat` were restored.

**Open.**  Unreachable in `judge`; same leaked `nb_yasc_files` question as `yasc_file_enter`.

## `tcc_compile`

- hash: e85b9bf372
- status: draft
- report: pragma-option-e-switches-action-mid-file-no-output.md
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Compiles, assembles, or preprocesses a source file or string in `s1`, wrapping `yasc_file_enter`/`leave`, `tcc_safe_defaults`, `setjmp` error recovery, `preprocess_*`, `tccgen_*`, `tccelf_*`, and `tcc_diag_queue_flush`.

**Needs.**
1. `yasc_file_enter` and `yasc_file_leave` pair on all exit paths (including `longjmp` errors) when `(filetype & AFF_YASC) && s1->ccompat`.
2. Any error raised during `tcc_safe_defaults` or `tcc_implied_warnings` (e.g. `-Werror -Wno-lifetime`) must cause `tcc_compile` to fail (non-zero return), not be wiped by `s1->nb_errors = 0`.
3. `s1->output_type` and `filetype` chosen at compile start must remain consistent through finalization (`tccelf_end_file`).
4. State globals (`error_set_jmp_enabled`, `recover`, `error_fatal`, `asm_inline`, `diag_in_parse`, `syntax_only` if `recover_flipped`) and `tcc_state` are always cleaned up after `setjmp`.
5. String inputs (`fd == -1`) allocate a buffer of `strlen(str)` bytes and copy `str` in; file inputs (`fd >= 0`) attach `fd` to `file`.

**Checked by.**
1. Lines 2502-2505 and 2613-2614 sit outside `setjmp` (`2511`).
2. NOTHING: `tcc_safe_defaults(s1)` runs at line 2506, before `s1->nb_errors = 0;` at line 2513 and `s1->error_set_jmp_enabled = 1;` at line 2509. Under `-Werror -Wno-lifetime` (CLI), `tcc_safe_defaults` (`libtcc.c:3969`) calls `tcc_warning`, `error1` upgrades it to `ERROR_ERROR` and increments `s1->nb_errors`, and line 2513 resets `s1->nb_errors = 0` so `tcc_compile` returns `0` and writes output despite printing `error:`.
3. Lines 2545 vs 2574 check `s1->output_type` without guarding against `#pragma comment(option, "-E")`: covered by `pragma-option-e-switches-action-mid-file-no-output.md`.
4. Lines 2586-2600.
5. Lines 2515-2525 (`int len = strlen(str)` assumes `strlen(str) <= INT_MAX`).

**Tried.**  `out/p01`..`out/p06`: all `same`, up to 47/79 lines ran (not: `do_bench`, `yasc_file`, `tcc_compile_string`, `-E`, `.s`/`.S` asm, `callgraph_info`, `recover_flipped`). CLI test `./armv8m-tcc -Werror -Wno-lifetime -c /tmp/test_libtcc/ok2.c -o /tmp/test_libtcc/ok2.o` (and `-ccompat -Werror -Wno-lifetime` on `a.yc`) printed `error: -Wlifetime is an error in yasc and cannot be lowered: use unsafe { } or -ccompat` yet exited `rc=0` and wrote the `.o` file.

**Open.**  The `-Werror -Wno-lifetime` `nb_errors` reset bug (lines 2506 vs 2513) is CLI-only and not filed as a `DIR/*.md` report because `judge`'s `diag` mode ignores line-less `error:` lines and accepts `rc=0`, while normal mode passes `-w`; also `-bench`, `-fmodule-deps`, `tcc_compile_string`, and `recover_flipped` paths were not run in `judge`.

## `tcc_new`

- hash: 4676120021
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Allocates a zero-initialized `TCCState`, sets C11/extension/warning/ARM/YASOS defaults, sets `inline_return_vr = -1`, `ppfp = stdout`, `include_stack_ptr`, and `tcc_lib_path`.

**Needs.**
1. Zero-initialized fields are valid defaults except where non-zero defaults are required (`cversion`, `fortify`, `max_errors`, `inline_return_vr = -1`, `warn_*`, ARM/YASOS flags).
2. `include_stack_ptr` points to `include_stack` so `error()` before `preprocess_start()` has a valid stack base.
3. `tcc_lib_path` is initialized to `CONFIG_TCCDIR` via `tcc_set_lib_path`.

**Checked by.**
1. Lines 2644-2745 (`tcc_mallocz` + explicit field assignments).
2. Line 2747.
3. Line 2749.

**Tried.**  `out/p01`..`out/p06`: all `same`, 46/46 lines ran.

**Open.**  `MEM_DEBUG`, `CONFIG_TCC_DEFAULT_FPU`, `CONFIG_TCC_DEFAULT_FP_LIB`, `TCC_TARGET_YASOS`, `CONFIG_NEW_DTAGS` compile-time `#ifdef` branches depend on build configuration.

## `tcc_delete`

- hash: 572e53d79e
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Flushes diagnostic output state and frees all backend, IR cache, ELF, linker, path, yasc, interned-filename, and CLI allocations owned by `s1`, then frees `s1`.

**Needs.**
1. `yasc_files` and `sys_files` (whose pointers borrow from `interned_files`) are freed before `interned_files` is reset.
2. `yasc_include_paths` (borrowing entries from `include_paths`) is freed without freeing its elements, while `yaff_import_set_free` precedes `tcc_archive_cache_free`.
3. Every heap allocation on `TCCState` (including `ld_script`, `dState`, `diag_once`, `dump_ir_passes`, `taint_link`, `stack_usage`, `typesigs`, `arch`) is freed without double-free or leak.
4. `tcc_memcheck(-1)` runs after `tcc_free(s1)` when `MEM_DEBUG` is enabled.

**Checked by.**
1. Lines 2823-2824 precede line 2827 (`dynarray_reset(&s1->interned_files, ...)`).
2. Lines 2793-2795 and 2778-2781.
3. Lines 2755-2850 (`tcc_diag_reset` in `preprocess_end` clears `diag_once`/`diag_stash`/`sys_files` when a unit ran, and `tcc_delete` safely frees/NULLs remaining fields).
4. Lines 2851-2853.

**Tried.**  `out/p03_open_close_bf.c`, `out/p04_yasc_runtime.c`, `out/p06_debug_yasc.c`: all `same`, 74/74 lines ran.

**Open.**  Lines 2836-2837 (`ld_script` cleanup) only run when a linker script is loaded (`p01`, `p02`, `p05` ran `-c` and skipped them; `p03`, `p04`, `p06` linked and ran 74/74 lines).

## `tcc_set_output_type`

- hash: ae6e38f31f
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Records `s->output_type`, adds default sysinclude paths (unless `-nostdinc`), and for non-preprocess outputs initializes ELF sections, library paths, and (for non-OBJ) CRT paths and `crtbegin`.

**Needs.**
1. `TCC_OUTPUT_PREPROCESS` disables `s->do_debug` and skips ELF/library/CRT setup.
2. `TCC_OUTPUT_OBJ` sets `s->output_format = TCC_OUTPUT_FORMAT_ELF` and skips CRT paths / `crtbegin`.
3. `TCC_OUTPUT_EXE` / `TCC_OUTPUT_DLL` add CRT paths and `crtbegin` unless `TCC_OUTPUT_MEMORY`, `nodefaultlibs`, or `nostdlib`.
4. `tcc_set_output_type` is called once before compilation (`s->output_type` and `s->do_debug` are not mutated mid-file after sections are set up).

**Checked by.**
1. Lines 2881-2885.
2. Lines 2894-2899.
3. Lines 2902-2905.
4. NOTHING inside `tcc_set_output_type` prevents later `#pragma comment(option, "-E" / "-g")` mutations (open reports `pragma-option-e-switches-action-mid-file-no-output.md` and `pragma-option-g-crashes-in-tcc-debug-end.md`).

**Tried.**  `out/p03_open_close_bf.c`, `out/p04_yasc_runtime.c`, `out/p06_debug_yasc.c`: all `same`, 13/16 lines ran (not: `2884-2885` `-E`, `2905` `crtbegin` because `judge` passes `-nostdlib`). CLI check `./armv8m-tcc -E -nostdinc /tmp/test_libtcc/t_noext` exited 0.

**Open.**  Lines 2884-2885 (`-E`) and 2905 (`tccelf_add_crtbegin` without `-nostdlib`) do not run under `judge`.

## `tcc_add_sysinclude_path`

- hash: 4c8ac27a8f
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Splits `pathname` on `PATHSEP` (expanding `{B}`, `{R}`, `{f}`) via `tcc_split_path` and appends to `s->sysinclude_paths`.

**Needs.**  None beyond the types (trivial forwarder to `tcc_split_path`).

**Checked by.**  trivial.

**Tried.**  `out/p01`..`out/p06`: all `same`, 3/3 lines ran.

**Open.**  Nothing.

## `tcc_add_file_internal`

- hash: 05953f7acf
- status: draft
- report: stack-usage-unwritable-su-file-segfault.md, ldscript-nested-script-clobbers-reader-state.md
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Determines file type (via `guess_filetype` if unspecified), opens `filename`, and either loads a binary/linker-script input or compiles a source input via `tcc_compile` (optionally writing `.su`/`.ci`).

**Needs.**
1. Binary inputs (`flags & AFF_TYPE_BIN`) are skipped under `-E`, and otherwise dispatched by `tcc_object_type` after rewinding `fd`, closing `fd` afterwards and turning `s1->nb_errors != errors` into `-1`.
2. Missing files (`fd < 0`) emit `"file '%s' not found"` only when `AFF_PRINT_ERROR` is set and return `FILE_NOT_FOUND`.
3. Source files are recorded in `target_deps` and passed to `tcc_compile`; `tcc_stack_usage_write` is called when `stack_usage`/`callgraph_info` is active on a non-OBJ/non-E/non-syntax-only C/yasc link.
4. `s1->current_filename` is set during loading/compiling and cleared on return (without clobbering an outer nested `ldscript` caller).
5. `tcc_stack_usage_write` / `tcc_load_ldscript` errors operate with valid `tcc_state` and preserved outer reader state.

**Checked by.**
1. Lines 2982-2983 and 3007-3055; note `AFF_BINTYPE_DYN` with `TCC_OUTPUT_MEMORY` (lines 3033-3035) leaves `ret = -1` silently without a diagnostic.
2. Lines 2997-3002.
3. Lines 3059-3066.
4. Lines 3004 and 3068 (`s1->current_filename = NULL` unconditionally on return; nested `ld_add_file` from `tcc_load_ldscript` clears outer `current_filename`).
5. NOTHING: open reports `stack-usage-unwritable-su-file-segfault.md` (line 3063 calls `tcc_stack_usage_write` outside `tcc_enter_state`) and `ldscript-nested-script-clobbers-reader-state.md` (line 3044/3049).

**Tried.**  `out/p03_open_close_bf.c`, `out/p04_yasc_runtime.c`, `out/p06_debug_yasc.c`: all `same`, 35/60 lines ran (compiling `.c` and linking `.o`/`.a`). CLI test `./armv8m-tcc -E /tmp/test_libtcc/t_asm.o` skipped the binary and exited 0.

**Open.**  `AFF_BINTYPE_YAFF`, `AFF_BINTYPE_DYN`, `fd < 0` with/without `AFF_PRINT_ERROR`, `-bench` timing lines, and `nb_errors != errors` in binary loads were not exercised by `judge`.

## `guess_filetype`

- hash: 3074c6cda7
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Infers `AFF_TYPE_*` / `AFF_YASC` flags from `tcc_fileextension(filename)` (`.S` asmpp, `.s` asm, `.c`/`.h`/`.i` C, `.yc` yasc, no extension C, other extension binary).

**Needs.**
1. Extension lookup uses the basename only so dots in parent directory names do not misclassify extensionless files.
2. `.S` and `.s` stay case-sensitive (`strcmp`), while `.c`, `.h`, `.i`, and `.yc` use `PATHCMP`.
3. Extensionless filenames (`ext[0] == '\0'`, including `"-"`) default to `AFF_TYPE_C`.

**Checked by.**
1. Line 3078 calls `tcc_fileextension` (`libtcc.c:106-111`), which calls `tcc_basename` first.
2. Lines 3082-3089.
3. Lines 3079, 3093-3096.

**Tried.**  `out/p03_open_close_bf.c`, `out/p04_yasc_runtime.c`, `out/p06_debug_yasc.c`: `same`, 13/16 lines ran (`.c`, `.S`, `.o`/`.a` via link step; not: `3085` `.s`, `3089` `.yc`, `3095` no-ext). CLI checks `./armv8m-tcc -ccompat -c /tmp/test_libtcc/t_asm.s` and `/tmp/test_libtcc/t_noext` exited 0.

**Open.**  `.s`, `.yc`, and extensionless filenames were verified via CLI only (`judge` runs `.c` sources and links `.S`/`.o`/`.a`).

## `diag_in_sys_header`

- hash: 5ba5e8f25b
- status: draft
- report: diag-in-sys-header-ignores-line-before-sys-marker.md, sys-header-line-marker-leave-stays-sys.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 if diagnostic `(fname, line)` belongs to a system header (directly in `f->sys`, or in a marked range of `s1->sys_files`).

**Needs.**
1. When `!s1->diag_replay_file` (`fname == f->filename`) and `line != 0`, return 1 only if `line` is at or after the system-header start line (not before a mid-function `# N "..." 3` / `#pragma GCC system_header`).
2. When `s1->diag_replay_file` is set (`fname != f->filename`), ignore `f->sys` and check `fname` at `line` via `tcc_sys_file`.
3. When `line == 0`, compute `f`'s current parse line (`f->line_num - ((tok_flags & TOK_FLAG_BOL) && !macro_ptr)`).
4. `tcc_sys_file(s1, fname, line)` returns 0 after `# N "file"` (without flag `3`) leaves system-header mode.

**Checked by.**
1. NOTHING — line 1614 (`if (fname == f->filename && f->sys) return 1;`) skips `tcc_sys_file` even when `line != 0` precedes `sys_files[i].line`.
2. Line 1614 (`fname == f->filename`, where `diag_replay_file` is interned and `f->filename` is `BufferedFile.filename[1024]`).
3. Lines 1618-1619.
4. NOTHING — `tcc_sys_file` checks only `line >= sys_files[i].line`.

**Tried.**  `out/p3_sys_header_before_pragma.c` (`o0`) breaks #1; `out/p2_sys_header_line_leave.c` (`o0`) breaks #4; `out/p5_diag_coverage.c` (`same`, 6/8 lines ran) exercises #2 and #3's non-zero `line` path.

**Open.**  Lines 1618-1619 (`line == 0` with `nb_sys_files > 0`) were checked by inspection (all `diag_vwarn_once` callers pass `%i:`; `tcc_warning_c` without `%i:` exercises it).

## `diag_cat_msg`

- hash: 3c7f125e58
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Appends `msg` to `cs`, wrapping `'quoted'` spans from `diag_next_quote` in `DIAG_QUOTE`/`DIAG_RESET` when `color` is nonzero.

**Needs.**
1. `msg` is non-NULL and NUL-terminated (`error1:1966` passes `msg.data` after `cstr_ccat(&msg, 0)`), and `open >= p`, `close > open` (`diag_next_quote`).

**Checked by.**  Lines 1656-1666 (skips `cstr_cat` when `open == p`, avoiding `cstr_cat`'s `len == 0` NUL-append behavior).

**Tried.**  `out/p5_diag_coverage.c` (`same`, 6/12 lines ran with `color == 0`).

**Open.**  Color-enabled path (lines 1658-1663) checked by inspection only.

## `diag_text_out`

- hash: b50474a06d
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Queues a formatted diagnostic line in `dq` when `dq_on(s1)` holds, else writes it via `s1->error_func` or to `stderr` (after `\n` on `stdout` under `-E`).

**Needs.**  none beyond the types (`s1 != NULL` and `line != NULL`).

**Checked by.**  Lines 1773-1790 (`error1:1995` and `diag_out.c:188` pass non-NULL `s1` and NUL-terminated string).

**Tried.**  `out/p5_diag_coverage.c` (`same`, 9/11 lines ran).

**Open.**  nothing.

## `error_longjmp`

- hash: e24bc7ef54
- status: draft
- report: error-longjmp-frees-caller-stk-data-during-speculative-eval.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Attempts error recovery via `tcc_recover_jump` when `!fatal && !s1->fe_speculative`, otherwise unwinds recovery/stack buffers and longjmps to `s1->error_jmp_buf`.

**Needs.**
1. Attempt `tcc_recover_jump(s1)` only when `s1->recover && !fatal && !s1->fe_speculative`.
2. When `!s1->fe_speculative` and not recovered, release `s1->recover` and free all `stk_data` buffers (`nb_stk_data`).
3. When `s1->fe_speculative` is set (`const_eval.c:try_inline_const_eval`), preserve outer recovery frames AND outer `stk_data` buffers.
4. `s1->error_jmp_buf` is armed (`error1:2041` / `tcc_max_errors_stop:2075` check `error_set_jmp_enabled`).

**Checked by.**
1. Lines 1801-1802.
2. Lines 1803-1806.
3. NOTHING — line 1803 guards `tcc_recover_release(s1)` with `if (!s1->fe_speculative)`, but lines 1805-1806 free all `nb_stk_data` unconditionally.
4. `error1:2041`, `tcc_max_errors_stop:2075`.

**Tried.**  `out/p1_const_eval_stk_free.c` (`hit` at `-O1`, `-O2`, `-Os`; aborts with double free, rc 134) breaks #3.

**Open.**  nothing.

## `tcc_compile_stop`

- hash: 5f7d573a7d
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Ends compilation of the current unit early (for `-fmodule-interface` or `yasc_need_src`), optionally incrementing `nb_errors`, unwinding `recover` and `stk_data`, and longjmping to `s1->error_jmp_buf`.

**Needs.**
1. Increment `s1->nb_errors` iff `failed`, reset `error_fatal`, `max_errors_defer`, `max_errors_hit`, `diag_noabort`.
2. `s1->error_jmp_buf` is armed (`tcc_compile`), and caller is not inside `fe_speculative` (`decl/module.c` only calls at top-level export/import).

**Checked by.**
1. Lines 1818-1827.
2. `decl/module.c:756`, `decl/module.c:7356` (top-level only, inside `tcc_compile`).

**Tried.**  Not run under `judge` (requires `-fmodule-interface` or multi-file yasc `import`).

**Open.**  Not executed under `judge`; checked by inspection.

## `tcc_max_errors_defer`

- hash: 23f2d3c0f9
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Sets `s1->max_errors_defer = 1` so `error1` defers the `-fmax-errors` longjmp until `tcc_max_errors_stop`.

**Needs.**  none beyond the types (paired with `tcc_max_errors_stop` before returning from the deferring scope).

**Checked by.**  Line 2068 (`ir/lifetime.c:14758` pairs with `ir/lifetime.c:14800`).

**Tried.**  `out/p1_const_eval_stk_free.c` (`same` at `-O0`, 3/3 lines ran) and `out/p5_diag_coverage.c` (`same`, 3/3 lines ran).

**Open.**  nothing.

## `tcc_max_errors_stop`

- hash: 25acb60c30
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Clears deferred `-fmax-errors` state and, if `max_errors_hit` was set while `error_set_jmp_enabled`, stops parse recovery (`hit == 2`) and aborts compilation via `error_longjmp(s1, 1)`.

**Needs.**
1. Always clear `max_errors_defer` and `max_errors_hit` even when returning early.
2. Longjmp only when `hit != 0 && s1->error_set_jmp_enabled`.
3. When `hit == 2` (`dq_on` was active in `error1:2030`), set `s1->diag_stop = 2` and call `tcc_recover_stop(s1)` before `error_longjmp(s1, 1)`.

**Checked by.**
1. Line 2074.
2. Line 2075.
3. Lines 2077-2083.

**Tried.**  `out/p1_const_eval_stk_free.c` and `out/p5_diag_coverage.c` (`same`, 5/9 lines ran on non-hit path).

**Open.**  `hit != 0` abort path (lines 2077, 2080-2083) checked by inspection only (requires `-fmax-errors=N` hitting `N` errors inside `tcc_ir_flow_checks`).

## `diag_terminated`

- hash: 6bfb88ff0a
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Formats and outputs the `"compilation terminated due to -fmax-errors=N."` message via `diag_out_result`, `stderr`, or `s1->error_func`.

**Needs.**  none beyond the types (`stop[80]` holds the <=56-byte formatted message).

**Checked by.**  Lines 2089-2099.

**Tried.**  Not run under `judge` (only triggers when `-fmax-errors=N` aborts compilation).

**Open.**  Checked by inspection only.

## `tcc_error_seen`

- hash: 6ff67095e4
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  Returns 1 if the 32-bit FNV-1a hash (`h | 1`) of `msg[0..len-1]` is already in `s1->err_seen`, else inserts it (growing at half load) and returns 0.

**Needs.**
1. Non-zero empty-slot sentinel (`h |= 1`), power-of-two table growth before load >= 0.5, and reset per unit (`tcc_diag_reset`).
2. Collision safety: hash-only comparison (`s1->err_seen[i] == h`) assumes distinct error messages in one unit do not collide in 31 bits.

**Checked by.**
1. Lines 2109-2124 and `tcc_diag_reset` (`libtcc.c:1583-1585`).
2. NOTHING — no string copy is stored, so a 1-in-2^31 hash collision would suppress a distinct error (inherent to hash-only table; `kind: reports`).

**Tried.**  Not run under `judge` (only called on `ERROR_ERROR`/`ERROR_NOABORT`, which rejects valid programs).

**Open.**  Not executed under `judge`; checked by inspection.

## `tcc_error_stash_free`

- hash: 1abd48cacc
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  Frees every `msg` in `s1->diag_stash`, frees the array, and zeroes `s1->diag_stash`, `s1->nb_diag_stash`, and `s1->diag_stash_cap`.

**Needs.**  none beyond the types (`DiagStash` owns only `msg` per `tcc.h:4349-4355`).

**Checked by.**  Lines 2135-2139.

**Tried.**  `out/p1_const_eval_stk_free.c` and `out/p5_diag_coverage.c` (`same`, 6/7 lines ran; `nb_diag_stash == 0`).

**Open.**  Line 2136 only runs when a saved body stashes a preprocessor/lexer error.

## `_tcc_error_noabort`

- hash: ae5ff372c5
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Forwards varargs to `error1(ERROR_NOABORT, NULL, fmt, ap)` and returns `-1`.

**Needs.**  none beyond the types.

**Checked by.**  Lines 2151-2155.

**Tried.**  Not run under `judge` (only called on compiler errors).

**Open.**  nothing.

## `_tcc_error`

- hash: 5161a7c42d
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Forwards varargs to `error1(ERROR_ERROR, NULL, fmt, ap)` and calls `exit(1)` if `error1` returns.

**Needs.**  none beyond the types.

**Checked by.**  Lines 2161-2164.

**Tried.**  Not run under `judge` (only called on fatal compiler errors).

**Open.**  nothing.

## `_tcc_warning`

- hash: 966275c764
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Forwards varargs to `error1(ERROR_WARN, NULL, fmt, ap)`.

**Needs.**  none beyond the types.

**Checked by.**  Lines 2185-2188.

**Tried.**  `out/p1_const_eval_stk_free.c` (`same` at `-O0`) and `out/p5_diag_coverage.c` (`same`, 5/5 lines ran).

**Open.**  nothing.

## `tcc_sys_mark_file`

- hash: 8aa5e1a608
- status: draft
- report: sys-header-line-marker-leave-stays-sys.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Records in `s1->sys_files` that interned `filename` is a system header starting at `line` (or updates an existing entry to the smaller `line`).

**Needs.**
1. Intern `filename` before comparing/storing (`filename != NULL`), and grow `s1->sys_files` without overflow.
2. Keep the earliest start line when the same file is marked again.
3. Track closed `[start, end)` ranges when `# N "file"` (without flag `3`) returns to non-system code in the same filename.

**Checked by.**
1. Lines 2194, 2202-2205.
2. Lines 2195-2201.
3. NOTHING — only one `(name, line)` entry is stored per file, with no end line when `pp_line_marker` sees `!(flags & 8)`.

**Tried.**  `out/p5_diag_coverage.c` (`same`, 11/11 lines ran); `out/p2_sys_header_line_leave.c` (`o0`) breaks #3.

**Open.**  nothing.

## `tcc_sys_file`

- hash: e41060b7a2
- status: draft
- report: sys-header-line-marker-leave-stays-sys.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 if `filename` has an entry in `s1->sys_files` whose `line` is `<=` the queried `line`, else 0.

**Needs.**
1. Fast-return 0 when `s1->nb_sys_files == 0`, and caller passes non-NULL `filename` before `tcc_filename_intern`.
2. Return 0 for lines after `# N "file"` (without flag `3`) leaves system-header mode in a previously marked file.

**Checked by.**
1. Lines 2212-2214 (`tcc_warning_shown_at:1471`, `diag_in_sys_header`, `tccpp_setfile_replay` pass non-NULL `filename`).
2. NOTHING — line 2217 checks only `line >= s1->sys_files[i].line`.

**Tried.**  `out/p1_const_eval_stk_free.c` (`2213` ran) and `out/p5_diag_coverage.c` (`same`, 6/8 lines ran); `out/p2_sys_header_line_leave.c` (`o0`) breaks #2.

**Open.**  nothing.

## `diag_vwarn_once`

- hash: 6b2b9699d6
- status: draft
- report: sys-header-macro-fe-unused-not-quiet.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Emits a warning at `at_line` (or current parse line) at most once per `(woff, file, line, message)` across parses (`diag_parse`), marking `diag_spec_dropped` under `fe_speculative`.

**Needs.**
1. Suppress when `!file`, or `-w` (unless strict lifetime), or `value_dependent && s1->fe_speculative`, or option off across all `#pragma diagnostic` snapshots (`!diag_snaps_or[wrel]`).
2. Suppress warnings from system-header macro expansions when `!s1->warn_system_headers` (both when `at_line == 0` and when `at_line != 0`).
3. Do not insert into `diag_once_set` during `s1->fe_speculative` (`diag_spec_dropped = 1`), and disambiguate multiple occurrences on one line via `k++` per `diag_parse`.
4. Pass explicit line `"%i:%s", line, buf` and `s1->warn_num = wrel` to `_tcc_warning` (`error1` checks `#pragma diagnostic` and system headers at `line`).

**Checked by.**
1. Lines 2285-2288.
2. Partially checked at line 2293 (`!at_line && !s1->warn_system_headers && tcc_sys_macro_prev()`); NOTHING for `at_line != 0` (already reported in `docs/bugs/sys-header-macro-fe-unused-not-quiet.md`).
3. Lines 2302-2314.
4. Lines 2315-2316.

**Tried.**  `out/p5_diag_coverage.c` (`same`, 21/24 lines ran, exercising `tcc_sys_macro_prev()`, `k++` same-line warnings, and multi-parse deduplication).

**Open.**  Lines 2288 (option off everywhere), 2291 (`!f`), and 2303 (`fe_speculative`) checked by inspection.

## `options_W_offset`

- hash: 896513d99b
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns the `TCCState` byte offset of warning entry `i` in `options_W`.

**Needs.**
1. none beyond the types (`0 <= i < options_W_count()`).

**Checked by.**  1. `libtcc.c: yasc_file_enter` (2457-2460) and `libtcc.c: yasc_file_leave` (2471-2473) loop `i` from `0` to `options_W_count() - 1`.

**Tried.**  n/a (not run by single-file judge because `yasc_file_enter`/`yasc_file_leave` require `(filetype & AFF_YASC) && s1->ccompat`).

**Open.**  nothing.

## `tcc_safe_defaults`

- hash: dabb07ddb8
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  When `-ccompat` is not set, enables yasc dialect defaults (`yasc_std = 1`, `cversion = 202311`, `strict_lifetime = 1`) and populates `options_W` flags (`WD_STRICT` forced to `WARN_ON | WARN_ERR`, `WD_ALL | WD_SAFE` enabled, `WD_SAFE_ERR` enabled as errors) while respecting non-strict command-line overrides tracked by `warn_user_test`.

**Needs.**
1. `s` is non-NULL and `options_W` entries fit in `s->warn_user` (`options_W_count() <= 32 * 4`).
2. Regular-C compilation (`s->ccompat != 0`, including `-std=c..`/`gnu..`) skips safe defaults.
3. Strict lifetime options (`WD_STRICT`) remain `WARN_ON | WARN_ERR` regardless of command-line attempts to disable or downgrade them, emitting a warning when lowered on CLI.
4. Command-line `-Wno-error=X` on a default-on (`WD_ALL | WD_SAFE | WD_SAFE_ERR`) warning keeps `X` enabled (`WARN_ON`) as a warning rather than an error, while CLI `-WX` / `-Wall` / `-Wextra` on a `WD_SAFE_ERR` option retains `WARN_ERR` when severity was not specified (`*f == WARN_ON`).
5. An explicit CLI `-Wno-X` (`warn_user_test` true, `*f == 0`) on a non-strict warning stays disabled.

**Checked by.**
1. `libtcc.c: tcc_compile` passes non-NULL `s1`; compile-time static assertion `options_W_fit_warn_user` (`libtcc.c:3946`).
2. Line 3957 (`if (s->ccompat) return;`).
3. Lines 3966-3973.
4. Lines 3976-3982.
5. Lines 3975-3983 (`continue` leaves `*f == 0`).

**Tried.**  All checks in place; judged `out/p8_yasc_safe_diag.c`, `out/p9_implied_no_extra.c`, and `out/p6_diag_strict_and_include.c` (`same`, 23/24 lines covered across runs; only line 3969 CLI `-Wno-lifetime` warning text unexercised by `// diag:`).

**Open.**  nothing.

## `tcc_implied_warnings`

- hash: 2de6d28fb6
- status: draft
- report: implied-warnings-wno-error-blocks-implication.md, implied-warnings-unused-param-ignores-wno-unused.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Propagates `-Wconversion` to `-Wsign-conversion` and `-Wextra` + `(-Wunused | -Wall)` to `WD_EXTRA_UNUSED` (`-Wunused-parameter`, `-Wunused-but-set-parameter`), disables `WD_EXTRA_UNUSED` on explicit `-Wno-extra`, and refreshes `s->unused_on`.

**Needs.**
1. Explicit `-Wno-extra` disables `WD_EXTRA_UNUSED` unless those options were explicitly set by the user.
2. `-Wconversion` enables `-Wsign-conversion` even if `-Wno-error=sign-conversion` preceded `-Wconversion` (`*f == WARN_NOE`), while keeping `WARN_NOE`.
3. `-Wextra -Wall -Wno-unused` (or `-Wno-unused -Wextra -Wall`) must not enable `WD_EXTRA_UNUSED` when `-Wno-unused` explicitly disabled `-Wunused`.
4. `s->unused_on` is updated after changing unused-warning flags.

**Checked by.**
1. Lines 3997-3999, 4005-4006.
2. NOTHING: line 4002 (`if (warn_user_test(s, p - options_W)) continue;`) skips `sign-conversion` and `unused-parameter` when `-Wno-error=...` marked `warn_user` with only `WARN_NOE` (`WARN_ON == 0`).
3. NOTHING: line 4011 tests `((s->warn_unused | s->warn_all) & WARN_ON)`, so `s->warn_all & WARN_ON` still enables `WD_EXTRA_UNUSED` after `-Wno-unused` cleared `s->warn_unused`.
4. Line 4014 (`unused_options_changed(s)`).

**Tried.**  Confirmed 2 with `out/p1_implied_wno_error_sign_conv.c` (judge `o0`: `gcc` warns, `armv8m-tcc` silent) and 3 with `out/p2_implied_unused_after_wno_unused.c` (judge `o0`: `gcc` silent, `armv8m-tcc` emits `-Wunused-parameter`); 16/16 lines covered across `p8_yasc_safe_diag.c` and `p9_implied_no_extra.c`.

**Open.**  nothing.

## `tcc_runtime_check_option`

- hash: a5cbd0ca8f
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Parses `-f` runtime-check options (`sanitize=`, `no-sanitize=`, `sanitize-trap`, `no-sanitize-trap`, `sanitize-recover`, `no-sanitize-recover`, `sanitize-undefined-trap-on-error`, `trapv`, `no-trapv`, and `stack-protector*`), updating `TCCState` flags and returning `1` if handled, `0` if unrecognized, or `-1` on invalid sanitizer names.

**Needs.**
1. `opt` is non-NULL NUL-terminated option suffix after `-f`.
2. `SAN_CAST` toggles `s->cast_checks_off` rather than `s->sanitize`, while other `sanitize_names` bits update `s->sanitize`.
3. Mode options (`sanitize-trap`, `no-sanitize-trap`, `sanitize-recover`, `no-sanitize-recover`, `sanitize-undefined-trap-on-error`) only match exact option names (with optional `=LIST` except `sanitize-undefined-trap-on-error`), mask `bits` to `SAN_UNDEFINED`, and preserve `-fsanitize-trap` priority over handler/recover flags.
4. `trapv`/`no-trapv` toggle `SAN_TRAPV` in `s->sanitize`, and `stack-protector*` map to `SSP_*` constants.

**Checked by.**
1. `libtcc.c: tcc_parse_args` (4975) passes non-NULL `optarg` for `-f...`.
2. Lines 4064-4081 (`bits & ~SAN_CAST` and `s->cast_checks_off`).
3. Lines 4098-4122 (`strncmp` + boundary check, `bits &= SAN_UNDEFINED`, switch on `modes[m].what`); `ubsan.c: ubsan_handler_on` (98) checks `sanitize_handler & ~sanitize_trap`.
4. Lines 4125-4145.

**Tried.**  All checks in place; judged `out/p4_runtime_check.c` (`same`, 55/57 lines covered; only error returns 4067/4076 for invalid sanitizer name not triggered).

**Open.**  nothing.

## `diag_is_strict`

- hash: 9bf3431fc7
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns nonzero iff `s1->strict_lifetime` is set and `wnum` (byte offset from `warn_none`) corresponds to a `WD_STRICT` entry in `options_W`.

**Needs.**
1. none beyond the types (`s1 != NULL`; `wnum` is an offset relative to `warn_none`).

**Checked by.**  1. `libtcc.c: error1` (1835, 1908) passes `tcc_state` and `wnum > 0`; line 4211 guards `!s1->strict_lifetime || wnum <= 0`.

**Tried.**  Judged `out/p6_diag_strict_and_include.c` (`same`, 5/7 lines covered, verifying `WD_STRICT` error still fires under `-w`).

**Open.**  nothing.

## `tcc_diag_include_edge`

- hash: 69412fb876
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Records the current diagnostic warning snapshot at `(file, line)` on `#include` entry or exit when at least one `#pragma GCC diagnostic` has been seen.

**Needs.**
1. none beyond the types (`s1`, `file`, `line` valid when called on `#include` open/pop).

**Checked by.**  1. `tccpp.c:3863` and `tccpp.c:6588` pass `file->filename` and line on `#include` push/pop; line 4237 guards with `s1->nb_diag_pragmas`.

**Tried.**  Judged `out/p6_diag_strict_and_include.c` and `out/p7_set_flag_and_argv.c` (`same`, 4/4 lines covered).

**Open.**  nothing.

## `set_flag`

- hash: b38a446170
- status: draft
- report: implied-warnings-wno-error-blocks-implication.md, stale-array-bounds-level-after-wno.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Applies a `-f`/`-m`/`-W` flag (with optional `no-`, and for `options_W` optional `error=` / `no-error=` plus `all`/`extra`/`unused` group expansion) to `TCCState` and returns `0` if found or `-1` otherwise.

**Needs.**
1. `s`, `flags`, `name` are non-NULL and `flags` is NUL-terminated (`p->name == NULL`).
2. `FD_INVERT` only inverts `0`/`1` boolean flags (`options_f`/`options_m`), not multi-bit `WARN_*` fields (`options_W`).
3. For `options_W`, `-W[no-]error=<opt>` preserves `WARN_ON`, `-W<opt>` preserves `WARN_ERR | WARN_NOE`, `-Wall`/`-Wextra`/`-Wunused` expand to their `WD_*` groups, and `warn_user_set` is recorded on every modified entry.
4. When `set_flag` handles `-Wno-array-bounds` or `-Wall`, `array_bounds_level` must remain consistent with `warn_array_bounds` (known open bug `stale-array-bounds-level-after-wno.md`), and `-Wno-error=<opt>` on an implied warning must not block `tcc_implied_warnings` (`implied-warnings-wno-error-blocks-implication.md`).

**Checked by.**
1. Callers (`tcc_parse_args`: `options_f`, `options_m`, `options_W`) pass static tables ending with `{0, 0, NULL}` and non-NULL `optarg`.
2. `options_W` has no `FD_INVERT` entries; line 4553 applies `!!(p->flags & FD_INVERT)`.
3. Lines 4531-4535, 4554-4575 (`warn_user_set`, group loops, `unused_options_changed`).
4. NOTHING: `set_flag` clears `warn_array_bounds` without resetting `s->array_bounds_level` (open bug `stale-array-bounds-level-after-wno.md`), and `warn_user_set` on `-Wno-error=<opt>` prevents `tcc_implied_warnings` from enabling implied `WARN_ON` (filed as `implied-warnings-wno-error-blocks-implication.md`).

**Tried.**  Judged `out/p7_set_flag_and_argv.c` (`same`, 31/31 lines covered) and `out/p1_implied_wno_error_sign_conv.c` (`o0`).

**Open.**  nothing.

## `args_parser_make_argv`

- hash: b5565b7d73
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Splits option string `r` on unquoted ASCII whitespace (`<= ' '`), unescaping `\"` and `\\` and stripping `"..."` quotes, and appends each argument to `(*argc, *argv)`.

**Needs.**
1. `r`, `argc`, `argv` are non-NULL (`r` NUL-terminated).
2. Unquoted whitespace (`0 < c <= ' '`) separates arguments and is skipped between arguments without emitting empty tokens; `""` inside/alone emits an empty/joined argument cleanly.
3. Escapes `\"` and `\\` at end-of-string (`*r == 0`) do not read past the NUL terminator.
4. Temporary `CString` is freed on every token and each token is `tcc_strdup`-owned in `*argv`.

**Checked by.**
1. Callers `args_parser_listfile` (`libtcc.c:4658`, `p` from `tcc_load_text`) and `tcc_set_options` (`libtcc.c:5428`) pass valid pointers (when `r` is non-NULL; note `tcc_set_options` is public API).
2. Lines 4610-4631 (`q` quote state, `c <= ' '`).
3. Line 4619 tests `(*r == '"' || *r == '\\')`, which is false when `*r == '\0'`.
4. Lines 4634-4636 (`cstr_ccat(&str, 0)`, `dynarray_add`, `cstr_free`).

**Tried.**  All checks in place; judged `out/p7_set_flag_and_argv.c` (`same`, 23/23 lines covered including `\"` and `\\` escapes and leading space).

**Open.**  nothing.

## `tcc_set_options`

- hash: ecfa9d398b
- status: draft
- report: set-options-listfile-double-free-argv.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Tokenizes option string `r` via `args_parser_make_argv`, parses them with `tcc_parse_args`, frees the temporary `argv`, and returns `0` on success or negative on error.

**Needs.**
1. `s` and `r` are non-NULL.
2. Temporary `argv` parsed by `tcc_parse_args(s, &argc, &argv, 0)` must remain distinct from `s->argv`/`s->argc` even if `args_parser_listfile` (`@file`) runs, so `dynarray_reset(&argv, &argc)` does not leave `s->argv` dangling for `tcc_delete` (nor leak the initial `argv`).
3. `dynarray_reset(&argv, &argc)` must receive the base `argv` pointer even if `tcc_parse_args` sets `arg_start > 0` (`*pargv = argv + arg_start`).

**Checked by.**
1. Callers (`tcc.c:460`, `libtcc.c:4704`, `tccpp.c:5046`) pass non-NULL `s` and string.
2. NOTHING: `args_parser_listfile` (`libtcc.c:4663-4664`) assigns the new `argv` to `s->argv` and `*pargv`; `tcc_set_options` line 5430 then frees `argv`, leaving `s->argv` dangling and causing `tcc_delete` (`libtcc.c:2842`) to double-free / abort.
3. NOTHING: `tcc_parse_args` (`libtcc.c:5411-5412`) shifts `*pargv` by `arg_start` when `-run` or an `extra_action` runs after `-v`/`-B`, so line 5430 frees an interior pointer.

**Tried.**  Confirmed 2 with `out/p3_set_options_listfile_uaf.c` (judge `error`: `Aborted (core dumped)`; `armv8m-tcc -c` fails with `free(): invalid pointer`, exit 134); 7/7 lines covered in `out/p7_set_flag_and_argv.c`.

**Open.**  Action options (`-E`, `-c`, `-S`, ...) from `#pragma comment(option, ...)` are also covered by existing open bug `pragma-option-e-switches-action-mid-file-no-output.md`.

## `tcc_init_stamp`

- hash: dee548aa55
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Appends a `(label, microsecond timestamp)` entry to `tcc_init_stamps` while capacity `TCC_INIT_STAMP_MAX` remains.

**Needs.**
1. none beyond the types (`label` has static lifetime; `tcc_init_stamp_count < TCC_INIT_STAMP_MAX`).

**Checked by.**  1. Line 5455 checks `tcc_init_stamp_count >= TCC_INIT_STAMP_MAX`, line 5457 checks `gettimeofday(&tv, NULL) != 0`, and all callers pass string literals.

**Tried.**  Judged `out/p4_runtime_check.c` (`same`, 8/9 lines covered).

**Open.**  nothing.

## `tcc_add_dllref`

- hash: 1af47a8c5b
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.** Finds an existing `DLLReference` for `dllname` in `s1->loaded_dlls` (returning it unchanged if `level == -1`, or setting `found = 1` and lowering `level` when `level < ref->level`), or allocates and appends a new zeroed `DLLReference` with `level` and `index = s1->nb_loaded_dlls`.

**Needs.**
1. `s1` and `dllname` are non-null, and every entry in `s1->loaded_dlls[0 .. nb_loaded_dlls - 1]` has a non-null NUL-terminated `name`.
2. `s1->nb_loaded_dlls <= 255` so `ref->index = s1->nb_loaded_dlls` does not truncate (`DLLReference::index` is `unsigned char` in `source/include/tcc.h:1474`).
3. A newly added entry (`level != -1`) starts with `found == 0` so `tcc_load_dll` loads it once, and subsequent lookups with `level != -1` return `found == 1`.
4. `level >= 0` when adding or updating (`level == -1` is lookup-only; other negative values would be stored as `ref->level` and fail the `dllref->level == 0` check for `DT_NEEDED` in `source/obj/tccelf_output.c:1473`).

**Checked by.**
1. NOTHING (`tcc_load_dll`, `tcc_load_yaff`, and `tccelf_sym.c:version_add` pass valid `s1` and non-null `soname`/`sv->lib`).
2. NOTHING (`index` is write-only; no reader exists in `source/`).
3. `source/driver/libtcc.c:2962` (`tcc_mallocz` zeroes `found` to `0`) and lines `2955-2961` (`if (ref)` sets `ref->found = 1`).
4. `source/driver/libtcc.c:2953` (`if (level == -1) return ref;`; active callers pass `0` or `(flags & AFF_REFERENCED_DLL) != 0`).

**Tried.** `out/t1.c`, `out/t2.c`, `out/t3.c` (`x86_64-tcc` `-O0`, `-O1`, `-O2`, `-Os` with `-g`, `-fPIC`, `-fno-pie`): 14/15 lines ran (`same`). Only line `2958` (`ref->level = level;`) did not run because `AFF_REFERENCED_DLL` is only used inside `#if 0` (`source/obj/tccelf_ld.c:280`), so `level` is always `0` at all active callers.

**Open.** Line `2958` (`if (level < ref->level) ref->level = level;`) is unreachable in current builds while `AFF_REFERENCED_DLL` is disabled under `#if 0`; `DLLReference::index` (`unsigned char`) would truncate above 255 loaded DLLs if ever read.

## `tcc_add_crt`

- hash: 01fe76ee70
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.** Searches `s1->crt_paths` (`0 .. nb_crt_paths - 1`) for `filename` via `tcc_add_library_internal` with `AFF_PRINT_ERROR`, returning `0` on success, `-1` on load error, or `FILE_NOT_FOUND` after reporting an error.

**Needs.**
1. `s1` and `filename` are non-null, and `s1->crt_paths[0 .. nb_crt_paths - 1]` are non-null strings populated by `tcc_set_output_type` (`source/driver/libtcc.c:2903`).
2. Each formatted `"%s/%s"` path fits in `tcc_add_library_internal`'s 1024-byte `buf` (`source/driver/libtcc.c:3115, 3124`).
3. `s1->sections` are initialized (`tccelf_new` ran in `tcc_set_output_type`) and `s1->output_type != TCC_OUTPUT_PREPROCESS`.

**Checked by.**
1. `source/driver/libtcc.c:2903` (`tcc_set_output_type` splits `CONFIG_TCC_CRTPREFIX` into `s->crt_paths`); `tccelf_reloc.c:tccelf_add_crtbegin` / `tccelf_add_crtend` pass literal CRT object names.
2. `source/driver/libtcc.c:3124` (`snprintf(buf, sizeof(buf), ...)` prevents buffer overflow, though longer paths silently truncate).
3. `source/driver/libtcc.c:2882-2905` (`tcc_set_output_type` returns early for `TCC_OUTPUT_PREPROCESS` and `TCC_OUTPUT_OBJ`, and calls `tccelf_new` before `tccelf_add_crtbegin`).

**Tried.** `out/t1.c`, `out/t2.c`, `out/t3.c` (`x86_64-tcc` `-O0`, `-O1`, `-O2`, `-Os`): 2/2 lines ran (`same`).

**Open.** Nothing.

## `tcc_add_file`

- hash: 21d212a631
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Forwards `filename` to `tcc_add_file_internal` with `s->filetype | AFF_PRINT_ERROR`.

**Needs.**  none beyond the types (caller sets `s->filetype` appropriately).

**Checked by.**  `libtcc.c:3103`.

**Tried.**  `p1_clean.c` (2 of 2 lines ran, `same`).

**Open.**  Caller `source/driver/tcc.c:665` (`--start-group` archive rescan) calls `tcc_add_file` without restoring `s->filetype = g->type`.

## `tcc_add_library_path`

- hash: d14c4a2bde
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Splits `pathname` via `tcc_split_path` into `s->library_paths` and returns `0`.

**Needs.**  none beyond the types.

**Checked by.**  `libtcc.c:3108-3109`.

**Tried.**  `p1_clean.c` (3 of 3 lines ran, `same`).

**Open.**  Nothing.

## `tcc_add_library_internal`

- hash: 38c1a463b5
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  Searches `paths[0..nb_paths-1]` formatting `fmt` with `(paths[i], filename)`, loading the first match via `tcc_add_file_internal` or reporting `"library '%s' not found"` if `flags & AFF_PRINT_ERROR`.

**Needs.**
1. Formatted path `fmt(paths[i], filename)` fits in `char buf[1024]`.
2. Stops and returns immediately on any non-`FILE_NOT_FOUND` result from `tcc_add_file_internal` without printing a "not found" error.
3. Prints `"library '%s' not found"` only when all paths return `FILE_NOT_FOUND` and `flags & AFF_PRINT_ERROR` is set.

**Checked by.**
1. NOTHING (`snprintf(buf, sizeof(buf), ...)` at `libtcc.c:3124` truncates paths >= 1024 bytes).
2. `libtcc.c:3125-3126, 3135`.
3. `libtcc.c:3145-3147`.

**Tried.**  `p1_clean.c` (12 of 22 lines ran, `same`; unrun lines are `do_bench` timing logs `3120, 3130-3133, 3140-3143` and error line `3146`).

**Open.**  Paths >= 1024 bytes are silently truncated in `buf[1024]`.

## `tcc_add_dll`

- hash: 763bda897e
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Searches `s->library_paths` for `"%s/%s"` with `filename` and `flags` via `tcc_add_library_internal`.

**Needs.**  none beyond the types.

**Checked by.**  `libtcc.c:3153`.

**Tried.**  `p1_clean.c` (2 of 2 lines ran, `same`).

**Open.**  Nothing.

## `tcc_add_support`

- hash: 126c249d1e
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Prepends `CONFIG_TCC_CROSSPREFIX` (if non-empty) to `filename` and loads it via `tcc_add_dll(..., AFF_PRINT_ERROR)`.

**Needs.**
1. `strlen(CONFIG_TCC_CROSSPREFIX) + strlen(filename) < 100` for `char buf[100]`.
2. Passes `AFF_PRINT_ERROR` so missing support files report an error.

**Checked by.**
1. NOTHING inside `tcc_add_support` (`libtcc.c:3159-3161`; callers in `tccelf_reloc.c`, `libtcc.c`, `tcc.c` only pass short fixed helper filenames).
2. `libtcc.c:3162`.

**Tried.**  `p1_clean.c` (4 of 4 lines ran, `same`).

**Open.**  Nothing.

## `tcc_add_library`

- hash: 3d6b2d11e5
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Searches `s->library_paths` for `lib<libraryname>.so` (unless `s->static_link`) then `lib<libraryname>.a` with `s->filetype & AFF_WHOLE_ARCHIVE`, falling back to `tcc_add_dll(s, libraryname, AFF_PRINT_ERROR)`.

**Needs.**
1. Skips `.so` search when `s->static_link` is set.
2. Forwards `s->filetype & AFF_WHOLE_ARCHIVE` to `tcc_add_library_internal` and returns immediately on any non-`FILE_NOT_FOUND` result.
3. Fallback `tcc_add_dll` preserves `AFF_WHOLE_ARCHIVE` if used for an archive named directly.

**Checked by.**
1. `libtcc.c:3176`.
2. `libtcc.c:3177-3183`.
3. NOTHING (`libtcc.c:3185` passes `AFF_PRINT_ERROR` only, dropping `AFF_WHOLE_ARCHIVE`).

**Tried.**  `p1_clean.c` (9 of 9 lines ran via `#pragma comment(lib, "m")`, `same`).

**Open.**  Line `3185` fallback drops `AFF_WHOLE_ARCHIVE` and passes `AFF_TYPE_MASK == 0`.

## `tcc_add_pragma_libs`

- hash: 4eefae53dd
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Iterates `s1->pragma_libs[0..nb_pragma_libs-1]` and calls `tcc_add_library` for each entry.

**Needs.**  none beyond the types.

**Checked by.**  `libtcc.c:3191-3193`.

**Tried.**  `p1_clean.c` (4 of 4 lines ran, `same`).

**Open.**  Nothing.

## `tcc_set_lib_path`

- hash: 342fd9bdd6
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Frees `s->tcc_lib_path` and sets it to `tcc_strdup(path)`.

**Needs.**  none beyond the types (`path` non-NULL).

**Checked by.**  `libtcc.c:3211-3212`.

**Tried.**  `p1_clean.c` (4 of 4 lines ran, `same`).

**Open.**  Nothing.

## `strstart`

- hash: f6c7ec8ee6
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns `1` and advances `*str` past `val` if `*str` starts with `val`, otherwise returns `0` leaving `*str` unchanged.

**Needs.**
1. Stops at NUL of `val` or first mismatch (including NUL of `*str`) without reading past `*str`.
2. Writes `*str` only when the full `val` prefix matched.

**Checked by.**
1. `libtcc.c:3223-3229`.
2. `libtcc.c:3230`.

**Tried.**  `p1_clean.c` (10 of 10 lines ran, `same`).

**Open.**  Nothing.

## `link_option`

- hash: f555b5682a
- status: draft
- report: wl-split-chain-replays-earlier-options.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Matches `-` or `--` prefixed linker option `str` against `val` (with optional leading `?` for `no-` returning `-1` and optional trailing `=` for `,arg` or `=arg`), setting `*ptr` to the argument or next delimiter/NUL (or `""` on `=` with `*p == 0` to signal continuation).

**Needs.**
1. Accepts 1 or 2 leading `'-'` characters and rejects 0 or 3+.
2. With leading `'?'` in `val`, matches optional `"no-"` and returns `-1` vs `1`.
3. With trailing `'='` in `val`, accepts `','` or `'='`, and sets `*ptr = p` while returning `0` if `*p == 0`.
4. Without `'='` in `val`, requires `*p == '\0' || *p == ','` so longer options sharing a prefix do not falsely match.
5. Caller (`tcc_set_linker`) must not replay already-applied earlier suboptions in a `-Wl,` chain when `link_option` signals continuation via `*ptr`.

**Checked by.**
1. `libtcc.c:3248-3251, 3267`.
2. `libtcc.c:3257-3263`.
3. `libtcc.c:3274-3281`.
4. `libtcc.c:3282-3289`.
5. NOTHING (`tcc_set_linker` / `TCC_OPTION_Wl` re-parses `s->linker_arg` from index 0 when the next `-Wl,` arrives, re-executing `--start-group` and `-rpath=`).

**Tried.**  `p1_clean.c` (24 of 27 lines, `same`), `p6_link_opts.c` (25 of 27 lines, `same`; combined 26 of 27 lines, only `3249` unrun), `p10_wl_split_group_link.c` (judged `error` in `-c` via group marker bug; direct link with `armv8m-tcc` fails with `missing --end-group` while `gcc`/`clang` succeed).

**Open.**  `wl-split-chain-replays-earlier-options.md`.

## `skip_linker_arg`

- hash: 5aec22704c
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Sets `*str` to the next `','` (or NUL) in `*str` and returns a pointer just past that `','` (or to the NUL).

**Needs.**
1. Leaves `*str` pointing at `','` or NUL so `copy_linker_arg` computes length `q - s` without reading past the argument.
2. Returns the pointer after `','` (or to NUL) so `tcc_set_linker` advances to the next suboption or terminates.

**Checked by.**
1. `libtcc.c:3303-3304`.
2. `libtcc.c:3304-3305`.

**Tried.**  `p1_clean.c` and `p6_link_opts.c` (5 of 5 lines ran, `same`).

**Open.**  Nothing.

## `args_parser_add_file`

- hash: fc32e127c3
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Allocates a `struct filespec` for `filename` with `filetype` and appends it to `s->files`.

**Needs.**  none beyond the types (`sizeof(struct filespec) + strlen(filename)` includes space for NUL because `name[1]` has size >= 1).

**Checked by.**  `libtcc.c:3321-3324`.

**Tried.**  `p1_clean.c` (6 of 6 lines ran, `same`).

**Open.**  Nothing.

## `tcc_yasc_interface_job`

- hash: 075c78ab45
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Replaces `s->files` with `src` (`filetype = 0`) and configures `s` to emit only its `-fmodule-interface` (`TCC_OUTPUT_OBJ`, `module_interface = 1`, no deps/run/link/syntax-only).

**Needs.**
1. Frees existing `s->files` entries and resets `nb_files` and `nb_libraries` so `-c` validation sees one file and zero libraries.
2. Resets `s->filetype = 0` and adds `src` with `filetype = 0` so prior `-x` does not override `.yc` detection.
3. Clears `option_r`, `gen_deps`, `just_deps`, `syntax_only`, `run_test`, and `dflag & 16` so only the interface is built.

**Checked by.**
1. `libtcc.c:3333-3339`.
2. `libtcc.c:3339-3340`.
3. `libtcc.c:3341-3348`.

**Tried.**  Not run under `judge` (single-file C harness); verified directly with `armv8m-tcc -c -fmodule-dir=...` and `-fsyntax-only` on a 2-module yasc build (`mod_a.yc` + `main_mod.yc`, rc 0).

**Open.**  Nothing (`-o /dev/null` is already tracked in `module-interface-written-next-to-dev-null.md`).

## `args_parser_add_group_marker`

- hash: ca13f3d2d9
- status: draft
- report: args-parser-group-marker-breaks-compile-only.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Appends a zero-name `struct filespec` with `type = marker_type` (`AFF_GROUP_START` or `AFF_GROUP_END`) to `s->files`.

**Needs.**
1. Allocates `sizeof *f + 1`, sets `f->type = marker_type` and `f->name[0] = '\0'`, and appends to `s->files`.
2. Group markers in `s->files` must not be counted as input files by compile-only (`-c -o`) checks or alter `-c` compilation.

**Checked by.**
1. `libtcc.c:3353-3356`.
2. NOTHING (`source/driver/tcc.c:558` checks `s->nb_files > 1 && s->outfile` without excluding group markers, rejecting `-c -o` with `cannot specify output file with -c many files`).

**Tried.**  `p1_clean.c` (6 of 6 lines ran, `same`); `p7_group_c.c` (`// flags: -Wl,--start-group,--end-group`, judged `error` on `tcc -O0`; `gcc`/`clang` succeed with rc 0).

**Open.**  `args-parser-group-marker-breaks-compile-only.md`.

## `warn_user_test`

- hash: 5b19143cbe
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns `1` if `options_W` entry `i` was explicitly set by the command line or diagnostic pragma in `s->warn_user`, else `0`.

**Needs.**  none beyond the types (`0 <= i < 128`, enforced by `options_W_fit_warn_user` at `libtcc.c:3946`).

**Checked by.**  `libtcc.c:3752, 3946`.

**Tried.**  `p1_clean.c` and `p9_warn_user_diag.c` (2 of 2 lines ran, `same`).

**Open.**  Nothing.

## `options_W_count`

- hash: c6be39f87a
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns the count of entries in `options_W` before the `NULL` sentinel.

**Needs.**  none beyond the types.

**Checked by.**  `libtcc.c:3924-3927`.

**Tried.**  Not run under `judge` (`yasc_file_enter`/`yasc_file_leave` require `(filetype & AFF_YASC) && s1->ccompat`, and `judge` rejects `-xyc`); verified directly with `armv8m-tcc -ccompat -c test_yc.yc` (rc 0).

**Open.**  Nothing.

## `tcc_enter_state`

- hash: 757f61c266
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Enters `s1` as the active `tcc_state` under `tcc_compile_sem` unless `s1->error_set_jmp_enabled` is already set.

**Needs.**
1. `s1 != NULL`.
2. When `!s1->error_set_jmp_enabled`, `tcc_compile_sem` is not already held by this thread (no re-entrant call before `tcc_exit_state(s1)`).

**Checked by.**
1. NOTHING in `tcc_enter_state` (callers `libtcc.c: tcc_add_file_internal`, `taint.c: link_report`, and `TCC_SET_STATE` pass non-NULL `s1`).
2. `libtcc.c:2509` sets `s1->error_set_jmp_enabled = 1` right after entering in `tcc_add_file_internal`; `libtcc.c:1840` calls `tcc_exit_state(s1)` at the top of `error1` for diagnostics outside `tcc_add_file_internal`.

**Tried.**  `out/t05_diag_enter_state.c` (`#pragma GCC diagnostic pop` inside compile state, 5/5 lines) and `out/t02_nested.c` (`same`).

**Open.**  Caller bug `stack-usage-unwritable-su-file-segfault.md` omits `tcc_enter_state(s1)` around `su_open` outside compile state.

## `tcc_exit_state`

- hash: 20d9ef5e86
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Clears `tcc_state` to `NULL` and releases `tcc_compile_sem` unless `s1->error_set_jmp_enabled` is set.

**Needs.**
1. `s1 != NULL`.
2. When `!s1->error_set_jmp_enabled`, `tcc_compile_sem` is currently held from a matching `tcc_enter_state(s1)`.

**Checked by.**
1. NOTHING in `tcc_exit_state` (`libtcc.c:1837` dereferences `s1->diag_any_header` before `1840`; `tcc_add_file_internal` passes valid `s1`).
2. `libtcc.c:2589` clears `error_set_jmp_enabled` right before `2600` in `tcc_add_file_internal`; `error1` (`libtcc.c:1840`) only runs after `TCC_SET_STATE` or `taint.c: link_report` called `tcc_enter_state(s1)` (except the open `stack_usage.c` bug).

**Tried.**  `out/t05_diag_enter_state.c` and `out/t02_nested.c` (`same`, 5/5 lines).

**Open.**  Nothing beyond `stack-usage-unwritable-su-file-segfault.md` (`su_open` calling `error1` with `tcc_state == NULL`).

## `pstrcpy`

- hash: 33b3e79cec
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Copies `s` into `buf` up to `buf_size - 1` characters, NUL-terminates when `buf_size > 0`, and returns `buf`.

**Needs.**
1. If `buf_size > 0`, `buf` has at least `buf_size` writable bytes and `s` is NUL-terminated (or readable up to `buf_size - 1` bytes) without aliasing `buf`.

**Checked by.**
1. `libtcc.c:60` checks `buf_size > 0`; pointer bounds and non-aliasing are left to callers.

**Tried.**  `out/t02_nested.c`, `out/t04_yasc_pstrcat.c`, `out/t05_diag_enter_state.c` (`same`, 11/11 lines).

**Open.**  Caller-side fixed-buffer truncation issues are tracked in `tir-save-truncates-long-decl-params.md`; `pstrcpy` itself truncates as specified.

## `pstrcat`

- hash: 4a95f8546a
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Appends `s` to the NUL-terminated string in `buf` without writing past `buf_size` bytes and returns `buf`.

**Needs.**
1. `buf` already holds a NUL-terminated string (read by `strlen(buf)` even if `buf_size == 0`) and has `buf_size` writable bytes; `s` is NUL-terminated and does not overlap `buf + len`.

**Checked by.**
1. `libtcc.c:81` checks `len < buf_size` before calling `pstrcpy`; `buf` validity and non-aliasing are left to callers.

**Tried.**  `out/t04_yasc_pstrcat.c` and `out/t02_nested.c` (`same`, 5/5 lines).

**Open.**  Caller-side fixed-buffer truncation is tracked in `typesig-shape-truncated.md` and `tir-save-truncates-long-decl-params.md`; `pstrcat` itself behaves as specified.

## `pstrncpy`

- hash: f61d2d1658
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Copies exactly `num` bytes from `in` to `out`, writes `out[num] = '\0'`, and returns `out`.

**Needs.**
1. `out` has at least `num + 1` writable bytes.
2. `in` has at least `num` readable bytes and does not overlap `out`.

**Checked by.**
1. NOTHING (`libtcc.c:3316` allocates `q - s + l + 1` bytes, satisfying `num + 1`; `decl.c:2231` passes `sizeof(nf->filename)` = 256).

**Tried.**  `out/t02_nested.c` (nested function with `#line` filename > 256 bytes and captured local, `same`, 4/4 lines).

**Open.**  `source/frontend/gen/decl/decl.c:2231` (`nested_func_slot`) calls `pstrncpy(nf->filename, file->filename, sizeof(nf->filename))`, writing `nf->filename[256] = '\0'` one byte past `nf->filename[256]` (into `captured_offsets` before it is allocated on 32-bit; `nf->filename` is never read).

## `tcc_basename`

- hash: 18f06c42c5
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns a pointer into `name` right after the last directory separator, or `name` if there is none.

**Needs.**  None beyond `name` being a valid NUL-terminated string.

**Tried.**  `out/t02_nested.c` (`same`, 5/5 lines).

**Open.**  Nothing (caller bug `module-interface-path-for-output-in-root-dir-is-object-path.md` is in `module.c`).

## `tcc_fileextension`

- hash: 4a54005bb2
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns a pointer to the last `'.'` in `tcc_basename(name)`, or to the terminating NUL if none exists.

**Needs.**  None beyond `name` being a valid NUL-terminated string.

**Tried.**  `out/t02_nested.c` (`same`, 4/4 lines).

**Open.**  Nothing.

## `default_reallocator`

- hash: fc292921f6
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Frees `ptr` and returns `NULL` when `size == 0`, or calls `realloc(ptr, size)` and exits with `"memory full\n"` on OOM.

**Needs.**
1. `ptr` is `NULL` or a pointer owned by libc `malloc`/`realloc` (never a `hot_arena` pointer).

**Checked by.**
1. `tcc_hot_free` / `tcc_hot_realloc_at` check `hot_arena_contains` before calling `tcc_free` / `tcc_realloc_at`; other callers pass libc-heap pointers.

**Tried.**  `out/t02_nested.c`, `out/t06_large.c` (`same`, 7/9 lines; lines 319-320 OOM exit not reached).

**Open.**  Lines 319-320 (OOM path) unexercised under `judge`.

## `libc_free`

- hash: 3be7429767
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Frees `ptr` directly with libc `free`, bypassing `reallocator` and `prof_free`.

**Needs.**  None beyond `ptr` being `NULL` or allocated by libc `malloc`/`calloc`/`realloc` (such as `realpath(..., NULL)`).

**Open.**  Did not run under `judge` (reachable only via `#pragma once` path-normalization collision in `normalized_PATHCMP` or `TCC_ALLOC_PROFILE`).

## `tcc_set_realloc`

- hash: a1f8250e3a
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Sets the active `reallocator` function pointer to `realloc`, or restores `default_reallocator` when `realloc` is `NULL`.

**Needs.**  None beyond the type (when non-NULL, `realloc` must uphold the same `size == 0` free / OOM semantics).

**Tried.**  `out/t02_nested.c` (`same`, 3/3 lines).

**Open.**  Nothing.

## `tcc_free`

- hash: c3a934bb52
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Notifies `prof_free(ptr)` and releases `ptr` via `reallocator(ptr, 0)`.

**Needs.**  None beyond `ptr` being `NULL` or allocated by the current `reallocator` (not `hot_arena`).

**Tried.**  `out/t02_nested.c` (`same`, 3/3 lines).

**Open.**  Nothing.

## `tcc_record_alloc`

- hash: af8ccefee8
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Accumulates count and byte totals for allocations of at least 2048 bytes in `tcc_alloc_sites` up to `TCC_ALLOC_SITES`.

**Needs.**
1. `file` is a pointer to a string literal whose address stays valid across the process and is unique per site (used by pointer equality `==`).

**Checked by.**
1. `tcc.h:3761-3763` and `libtcc.c:1127-1129` pass `__FILE__`; `libtcc.c:916,921` pass `"<unattributed>"`.

**Tried.**  `out/t04_yasc_pstrcat.c` and `out/t06_large.c` (`same`, 17/17 lines).

**Open.**  Nothing.

## `tcc_malloc_at`

- hash: da12dad992
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Records `(size, file, line)`, allocates `size` bytes via `reallocator(0, size)`, and notifies `prof_alloc`.

**Needs.**  None beyond `file` being a valid static string literal (note `size == 0` returns `NULL` under `default_reallocator`).

**Tried.**  `out/t02_nested.c` (`same`, 4/4 lines).

**Open.**  Nothing.

## `tcc_realloc_at`

- hash: 3d9c214952
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Records `(size, file, line)`, calls `prof_free(ptr)`, resizes via `reallocator(ptr, size)`, and notifies `prof_alloc`.

**Needs.**
1. `ptr` is `NULL` or allocated by `reallocator` (not `hot_arena`), and `file` is a valid static string literal.

**Checked by.**
1. `tcc_hot_realloc_at` / `tcc_hot_settle_at` (`libtcc.c:780,810`) check `hot_arena_contains` first; other callers pass `reallocator` pointers.

**Tried.**  `out/t02_nested.c` (`same`, 4/4 lines).

**Open.**  Nothing.

## `tcc_mallocz_at`

- hash: 8fe72b0a5b
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Allocates `size` bytes via `tcc_malloc_at(size, file, line)` and zero-initializes them when `size != 0`.

**Needs.**  None beyond `file` being a valid static string literal (`libtcc.c:909` guards `memset` against `size == 0` / `NULL`).

**Tried.**  `out/t02_nested.c` (`same`, 5/5 lines).

**Open.**  Nothing.

## `tcc_malloc`

- hash: 07fec7ce35
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Allocates `size` bytes via `tcc_malloc_at(size, "<unattributed>", 0)`.

**Needs.**  None beyond the types.

**Tried.**  `out/t02_nested.c` (`same`, 2/2 lines).

**Open.**  Nothing.

## `tcc_strdup`

- hash: 63c45d71d3
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Allocates and returns a `tcc_malloc` copy of `str`.

**Needs.**
1. `str` is a non-NULL NUL-terminated string.

**Checked by.**
1. Callers (`libtcc.c: tcc_filename_intern`, `stack_usage.c`, `tcc.c`, etc.).

**Tried.**  4/4 lines covered across `out/t4_diag_show_color.c`, `out/t5_diag_set_color.c`.

**Open.**  Nothing.

## `normalized_PATHCMP`

- hash: 2bc612959f
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Compares the `realpath`-canonicalized paths of `f1` and `f2` using `PATHCMP`, returning `1` if either `realpath` fails.

**Needs.**
1. `f1` and `f2` are non-NULL path strings resolvable by `realpath`.
2. Any `#pragma once` basename pre-filter in callers agrees with symlink target basenames.

**Checked by.**
1. `source/frontend/tccpp.c:4503` (passes cached include filenames).
2. NOTHING in `normalized_PATHCMP` or `tccpp.c:4503` when a symlink changes the basename (`PATHCMP(basename, tcc_basename(e->filename))` skips `normalized_PATHCMP`).

**Tried.**  Not runnable through `DIR/judge` (`#include "..."` is forbidden by the judge harness); checked by inspection.

**Open.**  Symlinked `#pragma once` headers with differing basenames are gated out by `tccpp.c:4503` before `normalized_PATHCMP` runs.

## `dynarray_add`

- hash: beb4b0dacf
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Appends `data` to the dynamic pointer array `*ptab` of length `*nb_ptr`, doubling capacity via `tcc_realloc` at powers of two.

**Needs.**  None beyond the types (`*(void ***)ptab` is NULL when `*nb_ptr == 0` or `tcc_realloc`-owned with power-of-two capacity, `*nb_ptr >= 0` and `< INT_MAX / 2`).

**Checked by.**  Callers (`libtcc.c`, `stack_usage.c`, `decl.c`, etc.).

**Tried.**  12/12 lines covered across `out/t4_diag_show_color.c`, `out/t5_diag_set_color.c`.

**Open.**  Nothing.

## `tcc_filename_intern`

- hash: 27097bfbed
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns a canonical `tcc_strdup` pointer for `name` stored in `tcc_state->interned_files`.

**Needs.**
1. `tcc_state` is non-NULL and `name` is a non-NULL NUL-terminated string.
2. Lexical equality (`strcmp`) suffices for callers (no path canonicalization).

**Checked by.**
1. Callers (`tcc_open_bf`, `tcc_diag_file`, `diag_state_at_ex`, etc. run with active `tcc_state`).
2. `libtcc.c:1182` (`strcmp`).

**Tried.**  7/7 lines covered across `out/t4_diag_show_color.c`, `out/t5_diag_set_color.c`.

**Open.**  Nothing.

## `tcc_yasc_file`

- hash: 31a9df1eb3
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 iff the interned pointer for `filename` is present in `s1->yasc_files`.

**Needs.**
1. `s1 == tcc_state` so `tcc_filename_intern(filename)` interns into the same table used by `tcc_yasc_mark_file`.
2. Replayed/deferred function bodies that cross `#line` renames carry their dialect explicitly instead of relying only on `tcc_yasc_file(s1, filename)`.

**Checked by.**
1. Callers (`tcc_open_bf`, `tccpp.c`, `call.c:3096`, `decl.c:1077`) run with `s1 == tcc_state`.
2. `source/frontend/gen/decl/decl.c:1076-1078` (`tok_str_lead_yasc` when `dialect != tcc_yasc_file(s1, body_file)`).

**Tried.**  6/6 lines covered by `out/t2_diag_unsafe_pragma.c`, `out/t7_yasc_split_path.c`, `out/t8_diag_unsafe_nested.c`, `out/t9b_diag_unsafe_lifetime.c` (all `same` when valid yasc).

**Open.**  Nothing.

## `tcc_yasc_mark_file`

- hash: 9ade63e4c6
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Adds the interned `filename` to `s1->yasc_files` if `tcc_yasc_file(s1, filename)` is not already true.

**Needs.**  None beyond `tcc_yasc_file`'s conditions (`s1 == tcc_state`, non-NULL `filename`).

**Checked by.**  `libtcc.c:1203-1204`.

**Tried.**  4/4 lines covered by `out/t2_diag_unsafe_pragma.c`, `out/t7_yasc_split_path.c`, `out/t8_diag_unsafe_nested.c`, `out/t9b_diag_unsafe_lifetime.c`.

**Open.**  Nothing.

## `dynarray_reset`

- hash: fc3aa6f2b4
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Frees each non-NULL entry in `*(void ***)pp` (`*n` elements), frees the array buffer, sets `*pp = NULL` and `*n = 0`.

**Needs.**  None beyond the types (`*(void ***)pp` elements and array are `tcc_free`-able or NULL, `*n >= 0`).

**Checked by.**  `libtcc.c:1225-1229`.

**Tried.**  7/7 lines covered across `out/t4_diag_show_color.c`, `out/t5_diag_set_color.c`.

**Open.**  Nothing.

## `tcc_split_path`

- hash: fc6ebbbdd8
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Splits `in` on `PATHSEP[0]`, expands `{B}`, `{R}`, and (when `file != NULL`) `{f}` to the current file's directory, and appends each non-empty result to `p_ary`/`p_nb_ary`.

**Needs.**
1. `s->tcc_lib_path` is non-NULL when `{B}` appears.
2. When `{f}` is expanded with `file->true_filename` directly in the root directory (`/foo.c`, so `b - f == 1` and `b - f - 1 == 0`), the empty directory prefix must not pass `len = 0` to `cstr_cat`.

**Checked by.**
1. `libtcc.c:2749` (`tcc_new` calls `tcc_set_lib_path(s, CONFIG_TCCDIR)`).
2. NOTHING at `libtcc.c:1255-1256` (`if (b > f) cstr_cat(&str, f, b - f - 1);` passes `0` to `cstr_cat` for `"/foo.c"`, which `tccpp.c:1130-1131` treats as `strlen(f) + 1`, appending `"/foo.c\0"`).

**Tried.**  22/23 lines covered by `out/t5_diag_set_color.c` (`#pragma comment(option, "-I{f}/nonexistent")`, `-I{B}/nonexistent`, `-I{R}/nonexistent`, `same`); root-directory `true_filename` (`/foo.c`) cannot be constructed under `DIR/judge`.

**Open.**  `{f}` with `file->true_filename` in `/` (`b - f == 1`) is unverified via `DIR/judge`.

## `diag_on_terminal`

- hash: 085c054b29
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 if `stderr` (`fd 2`) is a TTY and `TERM` is not `"dumb"`.

**Needs.**  None beyond the types.

**Checked by.**  `libtcc.c:1312-1315`.

**Tried.**  4/5 lines covered across `out/t4_diag_show_color.c`, `out/t6b_line_pragma_diag.c`, `out/t12_diag_file_paste.c`.

**Open.**  Nothing.

## `diag_color_on`

- hash: 66f0f5c53b
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 when diagnostic ANSI coloring is enabled (no `error_func`, not `DIAG_COLOR_NEVER`, and either `DIAG_COLOR_ALWAYS` or non-empty `NO_COLOR` absent on a terminal).

**Needs.**  None beyond the types.

**Checked by.**  `libtcc.c:1322-1329`.

**Tried.**  6/9 lines covered in `out/t4_diag_show_color.c`, `out/t6b_line_pragma_diag.c`, `out/t12_diag_file_paste.c`.

**Open.**  Nothing.

## `diag_show`

- hash: 12e46a42f3
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 when a `DIAG_SHOW_*` diagnostic display feature should be printed (explicit `ON`, or `AUTO` without `error_func` when color is forced or stderr is a terminal).

**Needs.**  None beyond the types.

**Checked by.**  `libtcc.c:1339-1343`.

**Tried.**  4/6 lines covered in `out/t4_diag_show_color.c`, `out/t6b_line_pragma_diag.c`, `out/t12_diag_file_paste.c`.

**Open.**  Nothing.

## `set_diag_color`

- hash: 39c1580bc3
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Parses `-f` diagnostic formatting options (`diagnostics-color*`, `[no-]color-diagnostics`, `[no-]diagnostics-show-{caret,option,line-numbers}`, `diagnostics-plain-output`) into `TCCState`, returning 0 if matched or -1 otherwise.

**Needs.**
1. `diagnostics-plain-output` suppresses color, caret (and thereby line numbers), and `[-Wname]` option tags.

**Checked by.**
1. `libtcc.c:1376-1380` (`diag_color = DIAG_COLOR_NEVER; diag_show_caret = diag_show_option = DIAG_SHOW_OFF;`, and `diag_line_numbers` is only used inside `diag_excerpt` gated by `diag_show(s1, s1->diag_show_caret)` at line 1992).

**Tried.**  19/19 lines covered by `out/t5_diag_set_color.c` (`same`) and 11/19 lines by `out/t7_yasc_split_path.c` (`same`).

**Open.**  Nothing.

## `diag_state_at`

- hash: a902495ec3
- status: draft
- report: error1-diag-state-at-called-before-line-resolved.md, diag-state-at-misses-pragma-after-backward-line-directive.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns the warning/error option array in effect at `(fname, line)` by calling `diag_state_at_ex(s1, fname, line, 0)`.

**Needs.**
1. Callers pass a resolved non-zero `line` when a diagnostic is inside a file, not `0` before resolving `f->line_num`.
2. `diag_state_at_ex` conditions hold.

**Checked by.**
1. NOTHING in `libtcc.c:error1` (line 1891 calls `diag_state_at(s1, fname, line)` with `line == 0` for warnings without `%i:`, before line 1916-1917 resolves `line` from `f->line_num`).

**Tried.**  `out/t1_diag_pragma_deferred.c` (`hit`: false `-Woverride-init` warning at `-O1/-O2/-Os`), `out/t1c_diag_pragma_warning_on.c` (`hit`: missing `-Woverride-init` warning at `-O1/-O2/-Os`), `out/t6c_line_num_diag.c` (`o0`).

**Open.**  Nothing.

## `diag_state_at_ex`

- hash: 8bc0d1d9bd
- status: draft
- report: error1-diag-state-at-called-before-line-resolved.md, diag-state-at-misses-pragma-after-backward-line-directive.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Finds the latest recorded `DiagSnap` in `s1->diag_snaps` for `(fname, line)` (falling back to the command-line record or `&s1->warn_none`), optionally skipping `unsafe` records and clearing `WD_STRICT` flags when inside an `unsafe` region.

**Needs.**
1. Callers pass the effective non-zero source `line` when inside a file (`!line` returns live `&s1->warn_none`).
2. Active `#pragma GCC diagnostic` snapshots remain reachable across `#line N` / `#line N "name"` directives (logical `(file, line)` cannot be assumed monotonic).
3. A `#pragma GCC diagnostic` inside a yasc `unsafe` region keeps `WD_STRICT` options off until `DIAG_UNSAFE_ON`.

**Checked by.**
1. NOTHING in `libtcc.c:error1:1891` (passes `line == 0` before line 1916 resolves `f->line_num` for `tcc_warning_c` calls without `%i:`).
2. NOTHING at `libtcc.c:1439-1444` (`d->file == name && d->line <= line` misses earlier active pragmas after `#line 1` or `#line N "other"`).
3. `libtcc.c:1452-1458` (`diag_w_strict_off(w)`).

**Tried.**  21/22 lines covered by `out/t8_diag_unsafe_nested.c` and `out/t9b_diag_unsafe_lifetime.c` (`same`); `out/t1_diag_pragma_deferred.c` (`hit`), `out/t1c_diag_pragma_warning_on.c` (`hit`), `out/t6c_line_num_diag.c` (`o0`).

**Open.**  Nothing.

## `tcc_diag_file`

- hash: c5d272a967
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns the interned filename for diagnostics at the current parse position (skipping `:asm:`/`:paste:` buffers and preferring `diag_replay_file`), and stores the underlying `BufferedFile *` in `*pf`.

**Needs.**
1. If `file` is non-NULL, walking past `:`-prefixed internal buffers reaches a real `BufferedFile` when one exists.
2. `tcc_state` is non-NULL when `f != NULL`.

**Checked by.**
1. `libtcc.c:1554-1555` (`while (f && f->filename[0] == ':' && f->prev) f = f->prev;`).
2. Callers (`assign_check.c`, `block.c`, `libtcc.c`, `taint.c`, etc.) execute inside `tcc_compile`.

**Tried.**  7/9 lines covered across `out/t2_diag_unsafe_pragma.c`, `out/t8_diag_unsafe_nested.c`, `out/t9b_diag_unsafe_lifetime.c`, `out/t12_diag_file_paste.c`.

**Open.**  Nothing.

## `tcc_diag_reset`

- hash: 5061047808
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  Frees per-unit diagnostic tracking tables (`err_seen`, `undecl_toks`, `diag_snaps`, `diag_stack`, `diag_once`, `sys_files`, `diag_stash`) and restores `s1->warn_none`..`warn_num` from `diag_snaps[0]` when snapshots were recorded.

**Needs.**
1. `s1->diag_snaps[0].w` holds the pre-pragma/pre-unsafe command-line warning options whenever `nb_diag_snaps > 0`.
2. Per-unit diagnostic state (`diag_replay_file`, `diag_parse*`, `diag_spec_recheck`, `nb_diag_pragmas`, `diag_snaps_or`) is cleared before the next unit.

**Checked by.**
1. `libtcc.c:4243-4244` (`tcc_pragma_diagnostic`) and `libtcc.c:4373-4374` (`tcc_unsafe_begin`) both record `diag_snaps[0]` before modifying warning flags; `libtcc.c:1590-1591` restores from it.
2. `libtcc.c:1583-1606` clears the per-unit fields (`preprocess_end` calls `tcc_diag_reset(s1)` after each unit).

**Tried.**  26/26 lines covered across `out/t2_diag_unsafe_pragma.c`, `out/t6b_line_pragma_diag.c`, `out/t8_diag_unsafe_nested.c`, `out/t9b_diag_unsafe_lifetime.c`.

**Open.**  Multi-unit compilation via `tcc_compile` after a fatal error inside `unsafe { }` leaves `s1->unsafe_depth` non-zero (CLI stops on error, `libtcc` reuse could inherit it).
