# An error in an inline asm statement's text is reported at the function's closing brace, not at the asm statement

**Status:** open · **Severity:** diagnostics (wrong line) · **Found:** 2026-12-10 (Sonnet review of `asm_inline_recover`, rework) · **Reported by:** Sonnet 5.5 (Claude Code) (review), claude-opus-5-5 (program, verification, judged in diag mode)

## Summary
With the IR back end the text of an asm statement is assembled during code generation
(source/ir/codegen.c:1373 `tcc_asm_emit_inline` -> tccasm.c:1867 `tcc_assemble_inline`), after the whole function
body was parsed. An error in the text (an unknown mnemonic) takes its line from the C file's current position, which
is then the function's closing `}`: the error names that line, not the asm statement's. gcc and clang name the asm
statement's line. The assembler also prints `asm_opcode: unknown token frobnicate` to stdout
(arm-thumb-asm.c:4419), a debug line.

## Reproducer
```c
// diag:
int f(int x)
{
  __asm__ volatile("frobnicate r0, r1"); // expect-error: known instruction expected
  x++;
  x *= 3;
  return x;
}
int k(int x) { return x * 2; }
```

| | diagnostics |
|---|---|
| expected (clang: `3:20: error: invalid instruction` on the asm statement's line, here line 4) | `4: error: known instruction expected` |
| tcc -O0, -O1, -O2, -Os | `8: error: known instruction expected` (the closing brace) |

Judge verdict: `o0` (out/rw_asmline.c). Without the `// diag:` line and the comment, the same function compiled
alone gives `b.c:7: error: known instruction expected` for an asm on line 3 of a 7-line function.

## Root cause
Pass: none (code generation of TCCIR_OP_INLINE_ASM). source/ir/codegen.c:1373 calls `tcc_asm_emit_inline` with the
lexer's `file->line_num` still at the end of the function; the IR instruction's own `line_num` (used for the debug
line table at codegen.c:5207) is not put into the position the diagnostics read. `TCCIRInlineAsm` (tccir.h:349) has no
line of its own.

Missing condition: during codegen-time assembly of an asm statement the diagnostic position is the statement's line
(the instruction's `line_num`), not the parser's current line.

## Regression lock
none

## Likely fix
Around the `tcc_asm_emit_inline` call (or in `tcc_assemble_inline`, for the outermost real file) save
`file->line_num`, set it to the INLINE_ASM instruction's `line_num`, restore it after; drop the `printf` at
arm-thumb-asm.c:4419 (the error already says it).

**Fix complexity:** S
