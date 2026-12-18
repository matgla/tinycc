# Plan: Diagnostic String Compression (LZSS) for `tinycc`

**Goal:** Shrink `.rodata` (and ARMv8-M call-site code size) by replacing raw diagnostic format literals (`tcc_error`, `tcc_warning`, `tcc_ice`, `expect`, etc.) with an **MSB-tagged LZSS** compressed table and a small decoder invoked solely on the cold diagnostic-emission path.

---

## 1. Corpus Census (`armv8m-tcc` Source Tree & Binary)

Measured across `source/` (excluding `source/backend/arch/x86_64`) and the compiled `armv8m-tcc` binary (`.rodata = 306,176 B` with `--gc-sections` enabled):

| Metric | Measured Value |
|---|---:|
| Total diagnostic call sites | `1,612` |
| Call sites with string-literal `fmt` | `1,583` (`98.2%`) |
| Call sites with non-literal / dynamic `fmt` | `29` (`1.8%`) |
| Unique literal `fmt` strings (NUL-terminated) | `1,360` (`70,980 B`) |
| Literal+NUL strings found verbatim in `armv8m-tcc` `.rodata` | `1,328` (`69,793 B`, i.e. **22.8% of `.rodata`**) |
| Messages with leading line-number prefix `"%i:"` | `145` (`9,487 B` raw) |
| Messages containing non-ASCII bytes (`>= 0x80`) | `3` unique strings (`—` / `…` in `arm-thumb-alu.c`, `arm-thumb-mem.c`, `thumb.c`) |

Breakdown by macro:
- `tcc_error`: 794 literal / 14 dynamic
- `expect`: 189 literal / 4 dynamic
- `tcc_warning_c`: 180 literal / 3 dynamic
- `tcc_error_noabort`: 170 literal / 0 dynamic
- `tcc_ice`: 107 literal / 1 dynamic
- `tcc_warning_once` / `_at` / `_always`: 98 literal / 6 dynamic
- `tcc_warning`: 51 literal / 0 dynamic
- `tcc_note`: 36 literal / 0 dynamic
- `tcc_yasc_rule`: 14 literal / 1 dynamic

> **Takeaway:** Nearly 70 KB of `.rodata` is occupied by cold diagnostic strings that are never touched during a clean compilation.

---

## 2. LZSS Wire Format Design (Why **MSB-tagged LZSS** Beats Classic Flag-Byte LZSS)

### 2.1. Why classic 8-tokens-per-flag-byte LZSS underperforms
Measured on the same `1,360` strings (`70,980 B`):
- Classic flag-byte LZSS pays `1.125 B` per literal and `2.125 B` per 3-byte match.
- Even with `1,024 B` blocks and a `1,024 B` dictionary, classic LZSS totaled `39,403 B` (~`44%` reduction).

### 2.2. Design: **MSB-tagged LZSS + `1 KiB` Static Dictionary + `<= 1 KiB` Blocks**
Because diagnostic strings are 99.8% 7-bit ASCII (`0x00..0x7F`, including `\0` string terminators), bit 7 is always `0` on ASCII bytes and acts as a **zero-overhead token tag**:

- **`0x00..0x7F`** *(1 byte)*: literal ASCII byte (including `\0` separators). Zero flag-byte tax.
- **`0x80..0xDF`** *(2 bytes: `b0`, `b1`)*: back-reference `(offset, length)` inside a `2,048 B` window (`11` offset bits = `1..2048`, lengths `3..14` via `L = 0..11`: `b0 = 0x80 | (L << 3) | (off_val >> 8)`, `b1 = off_val & 0xFF`).
  - The lower `1,024 B` of the virtual window (`pos < 0` relative to block start) reads **directly from `.rodata` `tcc_diag_dict[1024]`** (top frequent substrings such as `"expected"`, `"invalid "`, `"unknown "`, `"%i:"`, `"cannot "`) — **no need to copy the dictionary to RAM/stack**.
  - The upper `<= 1,024 B` reads from the already-decoded portion of the active block in `win[1024]`.
- **`0xFF <raw>`** *(2 bytes)*: literal escape for rare UTF-8 bytes `>= 0x80` (only 3 strings in the whole compiler — `< 15 B` overhead while remaining fully lossless for UTF-8).

### 2.3. Measured Indexing & Random-Access Options

To decode a single `id` without decompressing all `70 KB`:

1. **Option A (Fixed `K = 8` strings/block — zero binary search, zero per-string offset table):**
   - `blk = id >> 3`, target string index inside block `skip = id & 7`.
   - Block count: `170` (measured max uncompressed block size on the corpus: **`845 B`** `<= 1024 B`).
   - Measured footprint with `dict = 1,021 B`:
     - compressed stream: `34,846 B`
     - static dictionary: `1,021 B`
     - block offset table (`uint16_t[171]`): `342 B`
     - **TOTAL: `36,209 B`** (**-49.0%** vs `70,980 B`, saving **`34.8 KB`** in `.rodata`).

2. **Option B (Greedy `<= 1,024 B` blocks + binary search over ~72 blocks):**
   - Packing blocks up to `1,024 B` cuts block count from `170` to **`72`**, increasing local intra-block LZSS match density.
   - Measured footprint with `dict = 1,021 B`:
     - compressed stream: `32,577 B`
     - static dictionary: `1,021 B`
     - block index (`blk_stream_off[73]` + `blk_first_id[73]`): `292 B`
     - **TOTAL: `33,890 B`** (**-52.3%** vs `70,980 B`, saving **`37.1 KB`** in `.rodata`).

**Recommendation:** **Option B** with lexicographically sorted strings: binary search on the 72-entry `uint16_t blk_first_id[]` array takes at most 7 comparisons and saves an extra **2.3 KB** over Option A with the exact same decoder. (Lexicographic sorting also clusters shared prefixes such as `"invalid ..."`, `"unknown ..."`, `"%i:..."` inside the same block).

### 2.4. Bonus `.text` Savings on ARMv8-M
Every `_tcc_error(const char *fmt, ...)` call currently loads a 32-bit pointer to `.rodata` (`MOVW`+`MOVT` or literal-pool `LDR` + relocation, typically `6–8 B` per site). Passing a `uint16_t diag_id` (`MOVW r1, #id` or `MOVS r1, #id`) saves an estimated **3–6 KB of `.text`** across ~1,580 call sites.

---

## 3. Build-Time Generator (Pure C, Self-Host Compatible)

As documented in `Makefile` (`gen_predef_table.c`, `gen_kw_index.c`, `conftest.c -DC2STR`), **self-hosting on YasOS has no Python runtime**, so the compressor must be pure C11 built with `$(HOSTCC)`:

1. **Tool `gen_errstr.c`** (paralleling `gen_predef_table.c` / `gen_kw_index.c`):
   - Reads the configured source list, parses diagnostic macro invocations, resolves C string-literal concatenation and escapes (`\n`, `\"`, `\\`, `\x..`).
   - Deduplicates and lexicographically sorts strings.
   - Builds the deterministic `1,024 B` dictionary `tcc_diag_dict[]` greedily by `(freq - 1) * (len - 2)` gain and encodes `<= 1,024 B` blocks into `$(GEN_DIR)/tcc_diag_table_.h` (`tcc_diag_dict[]`, `tcc_diag_blob[]`, `tcc_diag_blk_off[]`, `tcc_diag_blk_first_id[]`) plus ID mappings in `$(GEN_DIR)/tcc_diag_ids_.h`.

---

## 4. Runtime Integration (`error1` & Call-Site Dispatch)

### 4.1. Dispatch & Preserving `-Wformat` Checking

Use a two-mode switch `CONFIG_compress_diag` (`yes` for device/release builds, `no` optionally for CI/dev format checking):

1. **Compressed entry points (`CONFIG_TCC_COMPRESS_DIAG=1`):**
   - Add ID-based companions in `source/driver/libtcc.c`:
     - `_tcc_error_noabort_id(uint32_t id_and_flags, ...)`
     - `_tcc_error_id(uint32_t id_and_flags, ...)`
     - `_tcc_ice_id(uint32_t id_and_flags, ...)`
     - `_tcc_warning_id(uint32_t id_and_flags, ...)`
     - `_tcc_warning_once_id(int woff, int line, uint32_t id_and_flags, ...)`
     - `_tcc_note_id(uint32_t id_and_flags, ...)`
   - Retain existing `const char *fmt` entry points as fallback for the 29 dynamic-format call sites.
   - Under `CONFIG_compress_diag=no`, diagnostic macros expand straight to `_tcc_error(fmt, ...)` so `PRINTF_LIKE(1, 2)` and `-Werror=format` continue verifying `va_list` argument types in CI. Under `CONFIG_compress_diag=yes`, literal call sites expand via generated IDs so zero raw format strings remain in `.rodata`.

### 4.2. Safe Decompression Inside `error1` (`source/driver/libtcc.c:1832–2000`)

Inspection of `error1()` in `source/driver/libtcc.c` identifies four load-bearing integration details:

1. **Leading `"%i:"` prefix (`libtcc.c:1855`):**
   - `error1` reads `if (fmt[0] == '%' && fmt[1] == 'i' && fmt[2] == ':') line = va_arg(ap, int), fmt += 3;` **before** `diag_in_sys_header` / `-W...` warning suppression (`L1875–1913`) and before `cstr_vprintf`.
   - Encoding `HAS_PCT_I` in the top bit of `id_and_flags` (`DIAG_FLAG_LINE = 0x8000u`) lets suppressed warnings consume `line` and return at `L1878 / L1886 / L1901` **without running the LZSS decoder at all**.
2. **Leak-free cleanup before `longjmp` (`goto raise;` at `libtcc.c:1981 / 2015`):**
   - Once `cstr_vprintf(&msg, fmt, ap)` (`L1925`) returns, `fmt` is never read again.
   - Decompressing `fmt` into `char *dec_fmt = diag_decompress_str(id)` and calling `tcc_free(dec_fmt)` right after `L1925` guarantees zero leaks across `save_body_error` (`L1937`), JSON/SARIF output, and `longjmp`, with no changes needed downstream.
3. **Stack-budget discipline on Cortex-M33 (`-Wstack-usage`):**
   - Keep `diag_decompress_str(uint16_t id)` `noinline` and allocate the `1,024 B` decode window dynamically (`tcc_malloc(1024)` / `tcc_free`), so `error1`'s stack frame grows by `0 B`.
4. **Compact decoder sketch (~30 lines of C, ~220–280 B Thumb-2 `.text`):**
```c
static char *diag_decompress_str(uint16_t id)
{
  int lo = 0, hi = TCC_DIAG_NB_BLKS - 1;
  while (lo < hi) {
    int mid = (lo + hi + 1) >> 1;
    if (tcc_diag_blk_first_id[mid] <= id) lo = mid;
    else hi = mid - 1;
  }
  const uint8_t *p = &tcc_diag_blob[tcc_diag_blk_off[lo]];
  uint8_t *win = tcc_malloc(1024);
  int wpos = 0, str_start = 0, cur_id = tcc_diag_blk_first_id[lo];

  for (;;) {
    uint8_t b0 = *p++;
    if (b0 < 0x80 || b0 == 0xFF) {
      uint8_t ch = (b0 == 0xFF) ? *p++ : b0;
      win[wpos++] = ch;
      if (ch == '\0') {
        if (cur_id == id) {
          int slen = wpos - str_start;
          char *res = tcc_malloc(slen);
          memcpy(res, &win[str_start], slen);
          tcc_free(win);
          return res;
        }
        cur_id++;
        str_start = wpos;
      }
    } else {
      int len = 3 + ((b0 - 0x80) >> 3);
      int off = (((b0 & 7) << 8) | *p++) + 1;
      for (int k = 0; k < len; k++) {
        int src = wpos - off;
        uint8_t ch = (src < 0)
          ? tcc_diag_dict[sizeof(tcc_diag_dict) + src]
          : win[src];
        win[wpos++] = ch;
        if (ch == '\0') {
          if (cur_id == id) {
            int slen = wpos - str_start;
            char *res = tcc_malloc(slen);
            memcpy(res, &win[str_start], slen);
            tcc_free(win);
            return res;
          }
          cur_id++;
          str_start = wpos;
        }
      }
    }
  }
}
```
*(Implementation note: forbidding LZSS matches from crossing a `\0` boundary in `gen_errstr.c` eliminates the `ch == '\0'` check inside the match copy loop and shrinks the decoder further).*

---

## 5. Size, Performance, and Risks

| Dimension | Expected Impact |
|---|---|
| `.rodata` (diagnostic strings) | `~69.8 KB` → `~33.9 KB` (**-35.9 KB / ~-51%**) |
| `.text` (call sites vs decoder) | Est. **`-3` to `-6 KB`** net win on ARMv8-M (`+~250 B` decoder) |
| Runtime cost (clean compile) | **Zero** (decoder never called; suppressed warnings also skip decode) |
| Runtime cost (per emitted diagnostic) | Decompressing `<= 1,024 B` on Cortex-M33 is `< 0.05 ms` (negligible vs I/O) |
| Cross-compile & self-host | Pure C11 `gen_errstr.c` via `$(HOSTCC)`; no Python dependency on device |

### Risks & Mitigations
1. **Stale ID mismatch between tables and objects:** place generated headers in `$(GEN_DIR)/` with `cmp -s $@.tmp $@` replacement (matching `tccdefs_table_.h` / `tcckw_index_.h` at `Makefile:563–620`) plus `_Static_assert` table-version checks.
2. **Format-string type safety:** keep one CI configuration building with `CONFIG_compress_diag=no` (`PRINTF_LIKE`) and run `make test-frontend` (201 lexer/parser/diagnostic tests).
3. **Incremental rollout:**
   - Step 1: implement `gen_errstr.c` (`stop-at-NUL` matches) with an exhaustive round-trip self-test over all 1,360 strings.
   - Step 2: add `diag_decompress_str` + `_id` entry points in `libtcc.c` behind `CONFIG_compress_diag`, starting with `expect(...)` (`tccpp.c:598` — 189 sites via one helper).
   - Step 3: extend to `tcc_error*`, `tcc_warning*`, `tcc_ice`, `tcc_note`, `tcc_yasc_rule`; measure `.rodata`/`.text` and validate `test-frontend`, `test-ir`, and `test-selfhost`.
