# `##` that makes `//` never ends and takes all memory

Found when a run of `scripts/ir_check.py` over gcc.dg used up the machine's memory (`gcc.dg/cpp/paste13.c`). Invalid code,
but the compiler must report it, not hang. Every -O level, and `-E`.

## Reproducer

```c
#define a /##/=
a
```

`tcc -c` grows by about 0.5 GiB a second until it is killed; `tcc -E` prints `pasting "" and "\/=" does not give a valid
preprocessing token` without end. `/##/` alone does the same. `/##*` ends with "unexpected end of file in comment".

## What happens

`macro_twosharps` (`source/frontend/tccpp.c`) puts the pasted spelling into a `:paste:` buffer and calls `next_nomacro`
until `*file->buf_ptr == 0`. `//=` is read there as a line comment. The loop then never reaches the end of the buffer
and adds a token and a space to `macro_str1` on every turn.

## Direction of a fix

The result of a paste is never a comment (C11 5.1.1.2: comments are gone in phase 3, pasting is phase 4). Comments must not
be recognised in the `:paste:` buffer; and the loop has to stop when `next_nomacro` made no progress or returned TOK_EOF.

**Fix complexity:** M (estimate by GLM-5.4 from the report and the code it names: macro_twosharps in frontend/tccpp.c must not recognise comments in the :paste: buffer and its re-lexing loop must stop on no progress/EOF, which touches the lexer's comment handling for that buffer, not just one condition.)
