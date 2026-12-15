# source/driver/diag_out.c

## `dq_on`

- hash: 05a2898607
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Returns 1 when diagnostics should be buffered into the queue (`diag_queue_on` active, not currently flushing, and not inside speculative parsing `fe_speculative`).

**Needs.**
1. Does not re-enter queue while `dq.writing` is active during `tcc_diag_queue_flush`.

**Checked by.**
1. diag_out.c:113 checks `s1->diag_queue_on && !dq.writing && !s1->fe_speculative`.

**Tried.** Inspected callers; queueing path was not triggered in default `probe.c` `eval` run (`did not run`).

**Open.** Nothing.

## `dq_dup`

- hash: 65969c27ef
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Duplicates string `s` using `tcc_strdup` or returns NULL when `s == NULL`.

**Needs.**
1. Null-safe duplication matching `tcc_free` cleanup in `tcc_diag_queue_flush`.

**Checked by.**
1. diag_out.c:118 checks `s ? tcc_strdup(s) : NULL`.

**Tried.** Inspected callers; did not run in `probe.c` `eval`.

**Open.** Nothing.

## `dq_add`

- hash: c82e01c57e
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: rewrites

**Says.** Appends a zero-initialized `DiagQueued` record with current `diag_anchor`, monotonic `seq`, `op`, and consumed `dq.head_next` flag, growing `dq.q` when full.

**Needs.**
1. Resets `dq.head_next = 0` after storing it on the new entry so only the first item of a diagnostic group carries `head`.

**Checked by.**
1. diag_out.c:124-136 reallocate when `dq.n == dq.cap`, zero-fill entry, copy anchor/seq/op/head, and clear `dq.head_next = 0`.

**Tried.** Inspected callers; did not run in `probe.c` `eval`.

**Open.** Nothing.

## `tcc_diag_queue_begin`

- hash: 0241b55ab8
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Enables queued diagnostics when `error_set_jmp_enabled` is active and not already enabled, snapshotting `nb_errors` into `diag_queue_base_errors`.

**Needs.**
1. Does not re-enable or overwrite `diag_queue_base_errors` if already active or outside setjmp-guarded compilation.

**Checked by.**
1. diag_out.c:142-145 return early when `s1->diag_queue_on || !s1->error_set_jmp_enabled`.

**Tried.** `probe.c` (`review_pipeline.py eval` same): 5 of 5 lines of `tcc_diag_queue_begin` ran.

**Open.** Nothing.

## `dq_cmp`

- hash: a9970e53a3
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Compares two `DiagQueued` records first by `anchor`, then by submission `seq` to sort buffered diagnostics in source/anchor order.

**Needs.**
1. Subtraction avoided (`<` / `>`) so large `anchor`/`seq` differences cannot signed-overflow.

**Checked by.**
1. diag_out.c:151-153 use `<` and `>` relational comparisons only.

**Tried.** Inspected callers; did not run when `dq.n <= 1` in `probe.c` `eval`.

**Open.** Nothing.

## `tcc_diag_queue_flush`

- hash: 26310aefa9
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Disables queuing, sorts buffered diagnostic events by `(anchor, seq)`, replays text/structured results/fixits respecting `diag_stop` and `max_errors`, and frees all queued strings and resets queue state.

**Needs.**
1. Checks `s1->diag_stop == 1` against `(diag_stop_anchor, diag_stop_seq)` and `s1->max_errors > 0` before head items.
2. Emits `diag_terminated(s1)` when truncated at `max_errors` and clears `dq.writing`, strings, `dq.n`, `dq.seq`, `dq.head_next`.

**Checked by.**
1. diag_out.c:177-186 enforce `diag_stop` and `max_errors`.
2. diag_out.c:201-212 call `diag_terminated` if cut/capped, restore `dq.writing = 0`, free `a/b/c`, and reset counters.

**Tried.** `probe.c` (`review_pipeline.py eval` same): 14 of 36 lines of `tcc_diag_queue_flush` ran; not: 172, 176-193, 197-198, 202, 206-208.

**Open.** Nothing.

## `diag_cat`

- hash: 8742fc09d6
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Appends the contents of non-empty `CString *src` onto `CString *cs`.

**Needs.**
1. Guards `src->size > 0` so empty `CString` (with `data == NULL`) is never passed to `cstr_cat`.

**Checked by.**
1. diag_out.c:218 checks `if (src->size > 0)`.

**Tried.** Exercised indirectly via `armv8m-tcc -ccompat -fdiagnostics-format=json` and `sarif` tests; did not run in plain `probe.c` `eval`.

**Open.** Nothing.

## `diag_json_str`

- hash: 7e010f4f2d
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Encodes NUL-terminated string `s` as a JSON string literal in `cs`, escaping `"`, `\`, `\n`, `\t`, and control bytes `< 0x20` or `0x7f`.

**Needs.**
1. `cs != NULL` and `s != NULL`.
2. Control bytes use `(unsigned char)` cast before `< 0x20` comparison so UTF-8 high bytes (`>= 0x80`) pass through unescaped instead of turning negative.

**Checked by.**
1. diag_out.c:227-237 cast `unsigned char c = *s` and escape `"`, `\`, `\n`, `\t`, `< 0x20 || 0x7f`.

**Tried.** Exercised via `armv8m-tcc -ccompat -fdiagnostics-format=json` and `sarif` error emission (valid JSON confirmed with Python `json.loads`).

**Open.** Nothing.

## `diag_uri`

- hash: 9459891c3c
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Percent-encodes path `s` as a quoted JSON URI string in `cs`, keeping unreserved URI characters and `'/'` verbatim.

**Needs.**
1. Uses `(unsigned char)*s` so `hex[c >> 4]` never indexes out of range on high-bit bytes.

**Checked by.**
1. diag_out.c:250-255 extract `unsigned char c = *s` and index `hex[c >> 4]` / `hex[c & 15]`.

**Tried.** Exercised via `armv8m-tcc -ccompat -fdiagnostics-format=sarif` error emission (`json.loads` valid).

**Open.** Nothing.

## `diag_sarif_loc`

- hash: 2c5e6f0bd6
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Appends a SARIF `physicalLocation` object for `(file, line, col, end)` to `cs`, omitting `region` when `line <= 0` and column bounds when `col <= 0`.

**Needs.**
1. Valid JSON comma placement regardless of whether `line > 0` or `col > 0`.

**Checked by.**
1. diag_out.c:262-272 close `artifactLocation` cleanly and conditionally attach `region` (`startLine` and optional `startColumn`/`endColumn`).

**Tried.** Exercised via `armv8m-tcc -ccompat -fdiagnostics-format=sarif` error emission (`json.loads` valid).

**Open.** Nothing.

## `diag_json_loc`

- hash: a49ceacf03
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Appends a GCC-JSON location field (`"key":{"file":...,"line":...}`) with optional `"column"` when `col > 0`.

**Needs.**
1. Escapes `file` via `diag_json_str` and checks `col > 0` before printing `"column"`.

**Checked by.**
1. diag_out.c:277-282 delegate string escaping and guard `col > 0`.

**Tried.** Exercised via `armv8m-tcc -ccompat -fdiagnostics-format=json` error emission (`json.loads` valid).

**Open.** Nothing.

## `diag_out_head`

- hash: cde9e157bb
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Writes the opening JSON array `[` or SARIF v2.1.0 envelope header once to `stderr` (`dout.started`).

**Needs.**
1. Idempotent across multiple calls via `dout.started`.

**Checked by.**
1. diag_out.c:287-289 check and set `dout.started = 1` before writing header.

**Tried.** Exercised via `armv8m-tcc -ccompat -fdiagnostics-format=json` and `sarif`.

**Open.** Nothing.

## `diag_out_flush`

- hash: 4c022d85a7
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** If a structured diagnostic is pending in `dout`, attaches its accumulated children (`relatedLocations`/`children`) and fixits (`fixes`/`fixits`), emits the result object to `stderr` with proper comma separation, and flushes.

**Needs.**
1. Emits opening envelope (`diag_out_head`) before first result and appends `,` only when `dout.nb_results++ != 0`.
2. In SARIF mode, NUL-terminates `dout.fix_desc` before reading `dout.fix_desc.data`.

**Checked by.**
1. diag_out.c:305-306,336-339 order `diag_out_head` and comma separation.
2. diag_out.c:318-319 append `0` to `dout.fix_desc` before calling `diag_json_str`.

**Tried.** `probe.c` (`review_pipeline.py eval` same): 4 of 31 lines of `diag_out_flush` ran; also exercised JSON & SARIF flush paths in direct CLI tests.

**Open.** Nothing.

## `diag_out_close`

- hash: 4971213982
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** `atexit` handler that flushes any pending structured diagnostic, ensures the header was opened (for 0-diagnostic runs), and writes the closing JSON/SARIF bracket footer.

**Needs.**
1. Returns immediately when `dout.format == DIAG_FMT_TEXT`.

**Checked by.**
1. diag_out.c:346-351 guard format and call `diag_out_flush`, `diag_out_head`, `fputs`, `fflush`.

**Tried.** Exercised via `armv8m-tcc -ccompat -fdiagnostics-format=json` and `sarif`.

**Open.** Nothing.

## `diag_out_state_end`

- hash: b1602fcb1d
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Flushes any pending structured diagnostic and frees and re-initializes `dout`'s `CString` buffers when a `TCCState` finishes.

**Needs.**
1. Flushes pending output before freeing `res`, `children`, `fixits`, `fix_desc`, then calls `cstr_new` on each.

**Checked by.**
1. diag_out.c:357-365 flush then free and reset all 4 `CString` fields.

**Tried.** `probe.c` (`review_pipeline.py eval` same): 11 of 11 lines of `diag_out_state_end` ran.

**Open.** Nothing.

## `set_diag_format`

- hash: 8b21d9403c
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Parses `-f[no-]diagnostics-parseable-fixits` and `-fdiagnostics-format={text,json,json-stderr,sarif,sarif-stderr}` flags, freezing `dout.format` once output has started and registering `diag_out_close` via `atexit` once.

**Needs.**
1. Rejects unknown options (`return -1`) and prevents changing `dout.format` after `dout.started != 0`.
2. Hooks `atexit(diag_out_close)` at most once via `dout.exit_hooked`.

**Checked by.**
1. diag_out.c:371-396 validate option strings and check `dout.started`.
2. diag_out.c:397-401 check `!dout.exit_hooked`.

**Tried.** Exercised `-fdiagnostics-format=json`, `-fdiagnostics-format=sarif`, and `-fdiagnostics-parseable-fixits` directly via CLI.

**Open.** Nothing.

## `diag_out_on`

- hash: a0c0f2fba0
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Returns 1 when structured JSON/SARIF output is enabled and no custom `s1->error_func` callback overrides stderr output.

**Needs.**
1. Suppressed whenever custom `s1->error_func != NULL`.

**Checked by.**
1. diag_out.c:407 checks `dout.format != DIAG_FMT_TEXT && !s1->error_func`.

**Tried.** Exercised via `-fdiagnostics-format=json`/`sarif` and normal text mode.

**Open.** Nothing.

## `diag_out_place`

- hash: 8fb23edbfb
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Updates `dout.file` and `dout.line` with the location of the active diagnostic (`""` / `0` when `file == NULL`).

**Needs.**
1. Uses bounded `pstrcpy` into fixed `dout.file` buffer and handles `file == NULL`.

**Checked by.**
1. diag_out.c:413-414 guard `file ? file : ""` and `file ? line : 0`.

**Tried.** Exercised via diagnostic emissions with file/line in JSON/SARIF/text runs.

**Open.** Nothing.

## `diag_out_result`

- hash: 4c2556c8ce
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Either buffers a diagnostic/note into the replay queue (when `dq_on`), attaches a `note` (`kind == 2`) to the pending JSON/SARIF result, or flushes the previous result and begins a new warning/error record.

**Needs.**
1. Note (`kind == 2`) silently returns if `!dout.pending` (orphan note without parent diagnostic).
2. Copies all string arguments (`dq_dup`) if deferred onto `dq.q` because caller buffers may be stack-allocated.

**Checked by.**
1. diag_out.c:434-435 guard `if (!dout.pending) return;`.
2. diag_out.c:427-429 call `dq_dup` on `option`, `file`, and `msg`.

**Tried.** Exercised via `armv8m-tcc -ccompat -fdiagnostics-format=json` and `sarif` (verified `kind == 0`/`1` + child `kind == 2` `"previous declaration of 'f' was here"`).

**Open.** Nothing.

## `fixit_line`

- hash: 8262b0987e
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Opens `fname` and reads 1-based line `line` (without newline) into NUL-terminated `CString *text`, returning 1 if reached or 0 otherwise.

**Needs.**
1. Rejects empty `fname[0]`, non-positive `line`, or unreadable files cleanly.
2. Closes `fp` and NUL-terminates `text` on every success/EOF path after `fopen`.

**Checked by.**
1. diag_out.c:529 checks `!fname[0] || line <= 0 || !(fp = fopen(fname, "rb"))`.
2. diag_out.c:536-538 call `fclose(fp)`, append `0`, and return `n == line`.

**Tried.** Exercised via `-fdiagnostics-format=json` / `-fdiagnostics-parseable-fixits` runs.

**Open.** Assumes `fname != NULL` (all callers guard `dout.file[0]` where `dout.file` is a char array).

## `fixit_skip_lit`

- hash: e0e1761147
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Returns a pointer to the closing delimiter of a string/char literal or `/* ... */` comment starting at `p`, `NULL` for `//` or unterminated literals/comments, or `p` unchanged otherwise.

**Needs.**
1. Skips backslash-escaped quotes inside `"`/`'` literals without reading past NUL (`p[1]` guarded).

**Checked by.**
1. diag_out.c:549-552 advance past `\` only when `p[1] != 0`, and check `*p ? p : NULL` at loop end.

**Tried.** Inspected callers (`fixit_find_in`, `tcc_fixit_call`).

**Open.** Nothing.

## `fixit_find_in`

- hash: 7fa421a836
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Finds a unique whole-token occurrence of `word` outside strings and comments in `text`, returning its 1-based column or 0 if absent or ambiguous (found more than once).

**Needs.**
1. Identifier-boundary checks (`isid`/`isnum`) avoid out-of-bounds read `p[-1]` when `p == text` and avoid matching prefixes/suffixes of longer identifiers.
2. Returns 0 if `word` is empty (`!wlen`) or occurs >= 2 times (`found++`).

**Checked by.**
1. diag_out.c:586-589 guard `p > text` before `p[-1]` and verify identifier boundaries.
2. diag_out.c:573-574,590-591 handle empty `word` and multiple matches cleanly.

**Tried.** Exercised indirectly via fixit calls (`tcc_fixit`, `tcc_fixit_drop`, `tcc_fixit_call`).

**Open.** Nothing.

## `fixit_find`

- hash: 34e2ea03b4
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Reads source line `line` of `fname`, searches for unique `word` via `fixit_find_in`, and rejects matches preceded by a comma when `first != 0` (`FIXIT_REPLACE_FIRST`), freeing `text`.

**Needs.**
1. Always frees `text` before returning `col`.
2. Guards comma scan (`i >= 0`) backwards over spaces/tabs.

**Checked by.**
1. diag_out.c:614 always calls `cstr_free(&text)`.
2. diag_out.c:608-612 bound `i >= 0`.

**Tried.** Inspected callers (`tcc_fixit`).

**Open.** Nothing.

## `fixit_emit`

- hash: 5b23ce2af5
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Buffers a fix-it hint when queueing (`dq_on`), appends it to `dout.fixits` when structured JSON/SARIF output is active (and `dout.pending`), or prints a `fix-it:...` line when `-fdiagnostics-parseable-fixits` is enabled.

**Needs.**
1. Guards `!dout.pending` in structured output so orphaned fixits never emit malformed JSON/SARIF fragments.
2. Escapes `dout.file` and replacement `text` via `diag_json_str`.

**Checked by.**
1. diag_out.c:636-637 return if `!dout.pending`.
2. diag_out.c:644,650-654,663-665 quote paths and replacement strings via `diag_json_str`.

**Tried.** Verified code paths for JSON, SARIF, and parseable fixits.

**Open.** Nothing.

## `tcc_fixit`

- hash: 84be9a5117
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Locates unique `word` on `line` (default `dout.line`) of `dout.file` and emits a replacement, first-arg replacement, insertion before (`col == end`), or insertion after (`col = end = col + strlen(word)`), returning 1 if emitted.

**Needs.**
1. Requires `s1->diag_last_shown != 0` and non-empty `dout.file[0]`.

**Checked by.**
1. diag_out.c:677-688 check `diag_last_shown`, `dout.file[0]`, and `fixit_find` result before `fixit_emit`.

**Tried.** Inspected callers (`diag_out_next`).

**Open.** Nothing.

## `fixit_group_drop`

- hash: 8dc9493040
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Detects when deleted word `[s, s + len)` sits inside a pointer/null modifier group `*@(...)` or `?@(...)` and formats the simplified `@(...)` or bare remaining modifier into `repl`, setting 1-based `*col`/`*end` around `@(...)`.

**Needs.**
1. Enforces balanced parens around `@(...)` with `@` preceded by `*` or `?`, `s + len <= close`, and at most 8 items each `< 64` chars.
2. Formats `repl` safely into caller's `replsz` using `pstrcat`.

**Checked by.**
1. diag_out.c:702-728 verify enclosing `(` preceded by `@` + `*`/`?` and closing `)` after `s + len`.
2. diag_out.c:745-762 check `n == 8 || e - b >= 64` and compute `*col = open`, `*end = close + 2`.

**Tried.** Inspected code directly against `tcc_fixit_col`.

**Open.** Nothing.

## `tcc_fixit_col`

- hash: 3b02a9a2bf
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Verifies `word` matches at 1-based column `col` on `line`, applies `fixit_group_drop` if removing from an `@(...)` modifier group, otherwise spans past trailing horizontal whitespace and emits the replacement `text`.

**Needs.**
1. Validates `s1->diag_last_shown`, `dout.file[0]`, `col > 0`, and `col - 1 + len <= src.size - 1` before `memcmp`.
2. Frees `src` on both early-return (`fixit_group_drop`) and regular paths.

**Checked by.**
1. diag_out.c:772-777 validate preconditions and slice length.
2. diag_out.c:782,790 call `cstr_free(&src)` on both paths.

**Tried.** Inspected code and callers (`tcc_fixit_drop`).

**Open.** Nothing.

## `tcc_fixit_drop`

- hash: 63c4768f0f
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Finds a unique occurrence of `word` on `line` of `dout.file` and deletes it (plus trailing spaces or enclosing `@(...)` group) via `tcc_fixit_col(..., "")`.

**Needs.**
1. Checks `s1->diag_last_shown && dout.file[0]` and frees temporary `src` before delegating to `tcc_fixit_col`.

**Checked by.**
1. diag_out.c:803-811 validate flags, read/search line, free `src`, and delegate when `col != 0`.

**Tried.** Inspected code directly.

**Open.** Nothing.

## `tcc_fixit_call`

- hash: ba6fbcc857
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Parses the first argument (while validating through argument index `arg`) of unique call `name(...)` on a single source line into `buf`, recording call-site span in `dout.call_*` for `tcc_fixit_call_emit`.

**Needs.**
1. Resets `dout.call_line = 0` at entry and returns 0 when `dout.file[0]` is empty, `bufsz <= 0`, `name(...)` is absent/multiline, or fewer than `arg + 1` non-empty arguments exist.
2. Respects bracket nesting depth (`()[]{}`) and quotes/comments (`fixit_skip_lit`) and bounds-checks `end - a >= bufsz` before `memcpy`.

**Checked by.**
1. diag_out.c:820-874 guard preconditions, track `depth` and `fixit_skip_lit`, check `end - a >= bufsz`, and record `dout.call_line` only at `ok = 1`.

**Tried.** Inspected code and paired `tcc_fixit_call_emit`.

**Open.** Note: `if (!k)` copies argument 0 into `buf` even when `arg > 0` (by design when relocating/using arg 0 while appending after argument `arg`).

## `tcc_fixit_call_emit`

- hash: 20862c35b9
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Consumes `dout.call_line` armed by `tcc_fixit_call` and emits optional callee `rename` and/or post-argument `append` fix-its when `diag_last_shown` holds.

**Needs.**
1. Resets `dout.call_line = 0` so a single `tcc_fixit_call` never emits fix-its twice.

**Checked by.**
1. diag_out.c:886-892 check `line && s1->diag_last_shown`, clear `dout.call_line = 0`, and emit non-NULL edits.

**Tried.** Inspected code directly.

**Open.** Nothing.

## `tcc_fixit_next`

- hash: cc9b5e4225
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Arms a deferred note (`note`) and optional primary fix-it `(line, word, where, text)` in `dout` to be emitted immediately after the next diagnostic by `diag_out_next`, clearing any stale secondary note/alts.

**Needs.**
1. Clears `next_file`, `next_note2`, and `alt_nb` so prior unconsumed armed notes/alternates never leak onto a later diagnostic.

**Checked by.**
1. diag_out.c:898-905 set primary fields and zero `next_file`, `next_note2`, `alt_nb`.

**Tried.** Exercised via `-fdiagnostics-format=json` / `sarif` on incompatible redefinition of `f` (`tcc_note_prev_decl` arms `tcc_fixit_next`).

**Open.** Nothing.

## `tcc_note_next`

- hash: eb73e4ec92
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.** Attaches a secondary follow-up note (`next_note2`, with optional file/line) alongside an armed `tcc_fixit_next` note.

**Needs.**
1. Strings `file` and `note` remain alive until immediately following diagnostic triggers `diag_out_next`.

**Checked by.**
1. Callers (e.g. `yasc_c_param_note` using static buffer) invoke right before `tcc_error`/`tcc_warning`.

**Tried.** Inspected code and callers (`attr_merge.c: yasc_c_param_note`).

**Open.** Nothing.

## `tcc_fixit_next_at`

- hash: 4cf6f6303b
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Overrides the filename (`dout.next_file`) reported by the armed `tcc_fixit_next` note.

**Needs.**
1. Called after `tcc_fixit_next` (which clears `next_file = NULL`).

**Checked by.**
1. Caller `tcc_note_prev_decl` calls `tcc_fixit_next` then `tcc_fixit_next_at`.

**Tried.** Exercised on cross/same-file redefinition path (`tcc_note_prev_decl` emits `"previous declaration of 'f' was here"` with correct file/line).

**Open.** Nothing.

## `tcc_fixit_next_alt`

- hash: 3c68ecec6f
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Appends up to 2 fallback fix-it word patterns `(word, where, text)` to try if the primary `tcc_fixit_next` word is not found on the source line.

**Needs.**
1. Ignores NULL `word` and caps at `alt_nb == 2` matching the fixed 2-slot array in `dout`.

**Checked by.**
1. diag_out.c:926 checks `if (!word || dout.alt_nb == 2) return;`.

**Tried.** Inspected code directly.

**Open.** Nothing.

## `diag_out_next`

- hash: c1f94baffe
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.** Emits and clears any armed primary `dout.next_note` (temporarily swapping `s1->diag_replay_file` to `dout.next_file`), applies its primary or alternate fix-it, and emits/clears any secondary `dout.next_note2`.

**Needs.**
1. Consumes and clears `dout.next_note`, `dout.next_file`, `dout.alt_nb`, `dout.next_note2`, and `dout.next_file2` even if nested paths run, and always restores `s1->diag_replay_file`.

**Checked by.**
1. diag_out.c:937-959 check `!note`, clear all armed pointers/counts, emit via `_tcc_note`, restore `saved`, and attempt `tcc_fixit` then fallback `alt_word[0..alt_nb-1]`.

**Tried.** Exercised via incompatible redefinition diagnostic in JSON/SARIF CLI tests (`children` emitted `"previous declaration of 'f' was here"`).

**Open.** Nothing.
