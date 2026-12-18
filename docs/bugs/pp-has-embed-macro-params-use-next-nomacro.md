# `embed_params` bypasses active macro expansion (`next_nomacro`) when `__has_embed` expands from a macro

**Status:** open · **Severity:** correctness (rejects valid C23 at every level) · **Found:** 2026-12-16 (group review of `tccpp.c`) · **Reported by:** Antigravity, 2026-12-16

## Summary
When `__has_embed(...)` with any parameter (`limit`, `prefix`, `suffix`, `if_empty`, or a vendor parameter) is produced by expanding a macro inside `#if`, `macro_ptr` points into the expanded macro token buffer while `file->buf_ptr` points to the newline after the macro invocation. `embed_params` reads parameter tokens with `next_nomacro()`, which ignores `macro_ptr` and reads `TOK_LINEFEED` from the file, rejecting valid C23 code.

## Reproducer
`out/t14_embed_macro_file.c`:
```c
#include <stdio.h>

#define M __has_embed(__FILE__ limit(1))

__attribute__((noinline)) int f(void) {
#if M
    return 1;
#else
    return 0;
#endif
}

int main(void) {
    printf("%d\n", f());
    return 0;
}
```

| | result |
|---|---|
| gcc -std=c23 -Wall -Wextra -pedantic, clang -std=c23 -Wall -Wextra -pedantic | compiles cleanly, prints `1` |
| tcc -O0 (judge `error`) | `error: '(' expected after #embed parameter 'limit'` |

## Root cause
Pass: none (preprocessor).
- `source/frontend/tccpp.c:3908-3982` (`embed_params`): calls `next_nomacro()` at lines 3923, 3927, 3930, 3935, 3956, and 3980 instead of reading from `macro_ptr` when `macro_ptr != NULL` (compare `pp_next_nosubst()` at `tccpp.c:4184`).
- Related: `source/frontend/tccpp.c:3676` (`pp_header_name`) calls `skip_spaces()` on `file->buf_ptr` rather than checking `macro_ptr`, causing `__has_embed` / `__has_include` from a macro to enter the computed header-name branch.

Missing condition: `embed_params` must consume parameter names, `::`, and closing `)` tokens from `macro_ptr` when `macro_ptr != NULL` instead of bypassing the active macro buffer via `next_nomacro()`.

## Regression lock
none

## Likely fix
Replace `next_nomacro()` calls in `embed_params` (`source/frontend/tccpp.c:3923, 3927, 3930, 3935, 3956, 3980`) with `pp_next_nosubst()` (or a helper that reads from `macro_ptr` when active without expanding file macros), and check `macro_ptr` in `pp_header_name` (`tccpp.c:3676`).

**Fix complexity:** S
