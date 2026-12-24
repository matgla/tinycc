# lib/yasc.c

## `__yasc_error_name`

- hash: 537ce4e083
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Scans the `yasc_errname` section from `__start_yasc_errname` to `__stop_yasc_errname` for error code `e`, returning an `ERRNAME_ERRNO` (`flags == 2`) name first, else the first matching alias, else `"(unknown error)"` or `"(no error)"`.

**Needs.**
1. `__start_yasc_errname` and `__stop_yasc_errname` are either both NULL (when no `yasc_errname` section exists) or delimit valid 4-byte-aligned records.
2. Each record has `p[3]` = string length `1..255`, total record size `(4 + p[3] + 1 + 3) & ~3u`, and NUL terminator at `p[4 + p[3]]`.
3. Zero-length padding records (`p[3] == 0`), if any exist, are stepped over by their actual padding size (4 bytes).
4. Error code `e` matches `p[0] | (p[1] << 8)` without sign-extension of `p[1]` and without truncating `e` (`e < 0` or `e > 65535` must not match).
5. No record has value `0`, and `ERRNAME_ERRNO` (`p[2] == 2`) takes precedence over earlier alias records (`p[2] == 0` or `1`).

**Checked by.**
1. `lib/yasc.c:27` (`if (p && end)`), linker `__start_`/`__stop_` symbols (`tccelf_reloc.c`, `tccelf_output.c:1210`).
2. `source/frontend/gen/expr/yasc_errors.c:870-880` (`len` clamped to 255, `memset` zero-pads including NUL).
3. NOTHING in `lib/yasc.c:28,30` (`p += (4 + p[3] + 1 + 3) & ~3u` steps 8 bytes instead of 4 when `p[3] == 0`; prevented for TCC-emitted objects because `yasc_errors.c:867` sets `sh_addralign = 4` and every record is 4-byte padded with `len >= 1`).
4. `lib/yasc.c:24,30` (`p` is `const unsigned char *`, compared against `int e`).
5. `source/frontend/gen/expr/yasc_errors.c:197` (`1 <= v <= 0xffff`), `source/frontend/tccpp.c:8596` (`1 <= n <= 255`), and `lib/yasc.c:32-35`.

**Tried.**  `out/p04_yasc_err.c`, `out/p05_yasc_empty.c`, `out/p07_yasc_edge.c`, `out/p11_yasc_edges.c`, `out/p13_yasc_more.c` (`#pragma yasc` + `// expect:`, all `same` under `DIR/judge`).

**Open.**  Nothing (all ARM-reachable paths tested; `yaff_merge_yasc_errname` is YAFF-specific and not exercised by `DIR/judge`'s ELF link).
