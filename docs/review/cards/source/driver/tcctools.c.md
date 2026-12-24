# source/driver/tcctools.c

## `le2belong`

- hash: fe67d3efc1
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Byte-swaps the low 32 bits of `ul` from little-endian to big-endian (or vice versa) and returns the result as `unsigned long`.

**Needs.**
1. Only the low 32 bits of `ul` are significant (`ar` symbol-table entries are 32-bit integers).
2. `unsigned long` is at least 32 bits wide.

**Checked by.**
1. Callers (`tcctools.c:388, 390`) pass 32-bit symbol counts/offsets (`funccnt`, `afpos[i] + hofs`).
2. Target/host ABI guarantees `sizeof(unsigned long) >= 4`; note L51 `((ul & 0xFF) << 24)` shifts into bit 31 of `unsigned long` (well-defined because `ul` is unsigned).

**Tried.**  Inspected callers at `tcctools.c:388-390`; pure bit manipulation on `unsigned long`.

**Open.**  On LP64 hosts, `((ul & 0xFF) << 24)` stays zero in bits 32–63, matching 32-bit big-endian output written via `(funccnt + 1) * sizeof(int)` — wait: `afpos` in `tcc_tool_ar` is `unsigned long *` while `fwrite` writes `sizeof(int)` per element if `sizeof(long) != sizeof(int)`, which is outside `le2belong` itself (`le2belong` only swaps 32 bits).

## `ar_usage`

- hash: fcef9b857b
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Prints the `tcc -ar` usage message to `stderr` and returns `ret`.

**Needs.**
1. `stderr` is writable (or ignored) and `ret` is returned unchanged.

**Checked by.**
1. L56–58.

**Tried.**  Inspected; two constant `fprintf(stderr, ...)` calls and `return ret`.

**Open.**  nothing

## `ar_in_file`

- hash: 08c9fd3f20
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 when `[offset, offset + size)` fits within `[0, fsize]` without unsigned overflow, or 0 otherwise.

**Needs.**
1. `fsize >= 0`; if `fsize < 0`, casting `(uint64_t)fsize` would wrap to a huge unsigned value.
2. No `offset + size` overflow when checking bounds.

**Checked by.**
1. Callers (`tcc_tool_ar`: `fsize` comes from `ftell` after `fseek(..., SEEK_END)`, checked `>= 0` before calling); explicit `if (fsize < 0)` is NOTHING here.
2. L64 (`offset <= (uint64_t)fsize && size <= (uint64_t)fsize - offset` avoids `offset + size` overflow).

**Tried.**  Inspected L62–65 and callers at `tcctools.c:270, 281`.

**Open.**  If a future caller passes a negative `fsize`, `(uint64_t)fsize` wraps.

## `tcc_tool_cross`

- hash: 63141382bc
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Emits a non-aborting error `"-m%d not implemented."` for `option` and returns 1.

**Needs.**
1. `s1` is valid and `option` is the numeric flag (`32` or `64`, matching `OPT_M32`/`OPT_M64`).

**Checked by.**
1. Caller (`tcc.c:497-499`) calls only when `opt == OPT_M32 || opt == OPT_M64`.

**Tried.**  Inspected L459–463 and caller `tcc.c:497-500`.

**Open.**  nothing

## `escape_target_dep`

- hash: 56531e4274
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Allocates and returns a newly `tcc_malloc`-allocated copy of `s` with spaces escaped by a preceding `\`.

**Needs.**
1. `s` is a valid non-NULL NUL-terminated string.
2. Output buffer size `strlen(s) * 2 + 1` never overflows or under-allocates (at most 2 bytes per input byte).
3. Caller frees the returned buffer.

**Checked by.**
1. Caller (`gen_makedeps`: `s1->target_deps[i]`).
2. L470 (`strlen(s) * 2 + 1`, each input char writes at most 2 chars `\c`).
3. Caller `tcctools.c:531-532` frees `escaped_targets[i]`.

**Tried.**  Inspected L468–482 and caller `tcctools.c:515-532`.

**Open.**  Only `is_space(*s)` is escaped (`$` or `#` in Makefile targets are not escaped).

## `gen_makedeps`

- hash: ba069acfa0
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Writes a Makefile dependency file (`.d` or `filename` or `-` for stdout) listing deduplicated `s1->target_deps`, plus optional phony targets when `s1->gen_phony_deps` is set, and returns 0 or reports an error.

**Needs.**
1. `s1` is valid; if `filename` is NULL, `target` is non-NULL and the derived `<stem>.d` path fits in `buf[1024]`.
2. Opening `filename` (or `fdopen(1, "w")` when `"-"`) failure is reported via `tcc_error_noabort` and returns non-zero without leaking.
3. Duplicate entries in `s1->target_deps` are emitted once; all allocated `escaped_targets` are freed.
4. `fclose(depout)` does not close `stdout` unexpectedly when `filename` is `"-"` (note: `fdopen(1, "w")` + `fclose` closes fd 1 at the end of compilation in `tcc.c:729`).

**Checked by.**
1. L491–496 (`snprintf(buf, sizeof buf, ...)` truncates silently if path >= 1024).
2. L503–504.
3. L510–517, 531–532.
4. L498–499, L534 (`tcc.c:729` runs after output emission).

**Tried.**  Inspected L484–536 and caller `tcc.c:729`.

**Open.**  If `target` exceeds 1021 bytes when `filename == NULL`, `snprintf` at L494 silently truncates the `.d` path. `fdopen(1, "w")` + `fclose(depout)` closes stdout fd 1, which is safe only because `gen_makedeps` runs at the end of `tcc.c`.
