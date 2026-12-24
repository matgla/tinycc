# Reading yasc in an editor: `-fdump-decls`

An editor cannot answer "where is this defined" for yasc with a plain-C
language server: the C/C++ extension's engine reads C, and anything yasc adds
that is not a word it can macro away — `*?endptr`, `cast<int(T)>(x)`, slices,
`!T`, `error Set`, `@discard` — is a syntax error to it, and the whole
declaration is dropped. No semantic info means no jump: Ctrl+click in VSCode
finds nothing, in every function that speaks yasc.

tcc reads yasc, so tcc answers the question instead (`source/frontend/gen/decl/decl_dump.c`):

```
tcc -fsyntax-only -fdump-decls f.yc      # one line per declared name, on stdout
```

Each line is `path:line:col:KIND:name`:

| KIND | what |
| ---- | ---- |
| `f`  | a function with a body — its definition |
| `d`  | a prototype or an `extern` declaration, no body |
| `v`  | a variable: at file scope, in a block, a parameter's own is not listed |
| `t`  | a `typedef` |
| `m`  | a struct/union member |
| `s`  | a struct/union/enum tag |
| `e`  | an enumerator |

`line` is 1-based. `col` is 1-based at the name's first byte, and `0` when the
name did not come straight from the file — a macro expansion or a replayed body:
the editor looks for the name on that line itself rather than guess. A path is
absolute for anything reached through `#include`, so a jump lands in the header
that declares it, and `-` for an unsaved buffer read from stdin.

The lines go to stdout, where the run's other machine-readable output goes
(`-fmodule-deps`, `-dM`); diagnostics stay on stderr, so a check of a buffer
with errors still lists what it could parse. `-fno-dump-decls` turns it off.

## What VSCode does with it

The yasc extension (`tools/vscode-yasc`) runs this flag over the project's yasc
files — the ones `scripts/safe_mode_ratchet.json` names, plus its own globs —
and keeps their declaration sites as an index. That feeds VSCode's
go-to-definition and document-outline providers for those files, so Ctrl+click
works on names inside yasc bodies, next to whatever the C/C++ extension answers
for the plain-C parts (a libc function's declaration in a header still comes
from its `#ifdef __YASC__` else-branch). Nothing is asked of the compiler at
save time: the index is built once per file and redone when the file changes.

The same flag works for any editor that can run a command: the lines are
ctags-free by design, since what is being indexed is yasc.
