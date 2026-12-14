# yasc modules

Status: design agreed 2026-11-20; export section, cycles between bodies and
interfaces built on demand 2026-11-30 (test_yasc_module_build.py). Steps 1 (keywords, linkage, export checks), 2
(interface writer), 3 (`import`), 4 (`-fmodule-deps`), 5 (`-fmodule-header=`) and 6
(unchecked pointers from regular C) done; modules in `source/frontend/gen/decl/module.c`;
tests `tests/ir_tests/test_yasc_modules.py` (diagnostics, interface contents) and
`test_qemu.py::test_yasc_modules_run` (two modules and an importer, run on QEMU at
every -O level).
Branch `feat/yasc-modules`.

Tutorial: `examples/yasc/README.md` (the whole dialect, a runnable program per
chapter; `test_qemu.py::test_yasc_tutorial`).

Usage: `examples/yasc_modules` (two modules, a yasc program, a plain C program, a
Makefile; built and run by `test_qemu.py::test_yasc_modules_example`), the man page
`docs/man/yasc-modules.txt` (`man yasc-modules` on YasOS: yasos's
`scripts/man/build_man.py` takes `docs/man/*.txt`), and the "yasc modules" section
and options in `tcc-doc.texi` (`man tcc`).

yasc is safe by default, so it needs a clean boundary with legacy C. `#include`
stays textual C. Modules are a **language** feature (keywords, parsed after
preprocessing), so macros never cross a module boundary in either direction.

## Decisions

| Question | Decision |
|---|---|
| How imported names are seen | **Through the module's name** (2026-11-27, replacing the first version's flat names): `import net.socket;` names the exports `net.socket.sock_open`, `import net.socket as s;` `s.sock_open`, `import net.socket *;` plain `sock_open`. Object symbols keep their plain C names (no mangling), so C code links against a yasc module directly -- and two modules exporting one function name still clash at link time. |
| What a module exports | **Explicit `export`.** Private by default: a declaration without `export` gets internal linkage (as if `static`), so private helpers of two modules never clash at link time. Types, typedefs and enums need `export` too. |
| Which names an import may bring plainly | **`import M: x, y;`** (2026-11-29, spelled `import M only x, y;` until 2026-11-30): a narrower `*` — the listed names come plain, everything else stays `M.x`. An unknown name is an error at the import, not at some later use. Not with `as` or `*`. In the export block it re-exports those names only (below, "Umbrella modules"). |
| Which C header an export goes to | **Its export block says** (2026-11-30, replacing `module public/private NAME;` of the same day, now an error): `export public { ... }` holds the installed C header's declarations (`DIR/a/b.h`), `export private { ... }` -- or plain `export { ... }`, the default -- the internal one's. A module may have both blocks, one after the other: then it writes both headers, and the internal one includes the installed one and adds the private block. Without a public block the module's only header is internal: tcc writes that header into the `private/` subdirectory of the `-fmodule-header=DIR` tree, with `__` on the file name (`a.b` -> `DIR/private/a/__b.h`), and an importer's header says `<private/a/__b.h>` — one `-I DIR` reaches both kinds. `-fmodule-header-private=DIR2` only moves those files elsewhere. The levels place C declarations only: a yasc importer sees both blocks. A public export may not name a type, typedef or enum of the private block (the installed header could not say it). |
| Where the interface comes from | **A binary interface file** (`.ymi`) written when the module is compiled and read by importers. A missing or out-of-date one is built by the importing compile itself from the module's source (2026-11-30, below "Interfaces built on demand"): no build order to keep. |
| Where the exports are written | **One export section at the top** (2026-11-30): `export public { ... }` and/or `export private { ... }` (`export { ... }` = private) after the module's imports (`module M export public { ... }` when there are none), the two blocks next to each other, the functions defined below them. No forward declarations elsewhere and no extra pass: the section declares what the bodies below use. |
| Modules that import each other | **Allowed between bodies** (2026-11-30): an import below the export section is the bodies' own -- not in the interface -- so libc's `stdlib` and `unistd` may call each other. Export sections that import each other stay an error (one of them has to be compiled first). |

## Syntax

```c
module net.socket;                 /* first declaration of the file */

#include <stdint.h>                /* legacy C: unchecked pointers, see below */
import net.addr;                   /* the exports use it: an interface import */

export {                           /* the interface: everything exported */
  typedef struct sock sock_t;      /* opaque to importers */
  sock_t *?owned sock_open(addr_t addr);
  void sock_close(sock_t *owned drop s);
}

import net.log;                    /* below the block: the bodies' own */

struct sock { int fd; };           /* private: importers never see the body */
static int parse_port(const char *s) { ... }  /* private: internal linkage */
sock_t *?owned sock_open(addr_t addr) { ... } /* exported by the block */
```

A module without imports its exports need joins the two lines:
`module lib.vec export { ... }`.

```c
import net.socket;          /* net.socket.NAME */
import net.addr as addr;    /* addr.NAME */

int main(void)
{
    net.socket.sock_t *?owned s = net.socket.sock_open(addr.any());
    ...
}
```

`import net.socket *;` would give the plain names instead (`sock_t`, `sock_open`);
`import net.socket: sock_open;` gives only `sock_open` plainly, the rest
still as `net.socket.x`.

- `module`, `import` and `export` are keywords only in yasc (`-std=yasc`, `#pragma yasc`,
  or safe mode without `-ccompat`), and even there only where a file-scope declaration
  starts, in the main file, with no typedef of that name in scope. `int module;` or a
  parameter named `import` still compile, and headers are never affected.
- `module NAME;` makes the file a **module unit**. Only module units have the
  private-by-default rule. A yasc file without `module` (a program's `main.yc`) keeps
  C linkage rules and can `import` but not `export`.
- `import NAME;` is allowed at file scope only. Importing a module twice in one unit
  loads it once (identity = module name); each import adds its own way of naming it.
  A module's imports are loaded before it, so importing `shapes` (which imports
  `geom`) loads `geom` too -- shapes' declarations need its types -- but the importer
  names geom's exports only after its own `import geom;` (otherwise `geom.x` says
  "module 'geom' is not imported here"). Modules whose export sections import each
  other are an error, naming the chain; an import below the export section may
  close a cycle (see "Cycles").
- See "Namespaces" below for the four forms of `import`.
- The export block holds file-scope declarations: function prototypes, globals,
  `typedef`, `struct`/`union`/`enum` definitions and tags, `enum` constants (via
  their enum), `constexpr` values. Each is exported as if `export` stood in front
  of it (`export DECL;` lines before the block's place are the same thing).
  `static` in it is an error. An `inline` (or `static inline`) function keeps its
  body there: the body is the interface, importers inline it. Any other function
  is declared there and defined below the section -- a body in it is an error.
  See "The export section" below.
- One file is one module. Dotted names map to paths: `net.socket` is `net/socket.ymi`.
  Any part may be a keyword (`module net.if;`, POSIX's <net/if.h>; `module float;`,
  C's <float.h>). A module whose first part is a keyword cannot qualify its names
  (`float.FLT_MAX` reads as the type): `import float;` is an error, `import float *;`,
  `import float: NAME, ...;` and `import float as ID;` are not.

## The export section

A module unit starts with its **export section**: `module NAME;`, its imports and
`#include`s, private prototypes and types the exports name, and the export block.
The section ends at the block's closing `}` -- or, in a module without a block,
at its first function body.

```c
module stdio;
#include <stddef.h>
import stdio.file *;               /* FILE: the exports need it */
int fclose(drop FILE *?owned f);   /* a private prototype the exports name */

export {
  FILE *?owned(fclose) fopen(const char *path, const char *mode);
  int fputs(const char *s, FILE *f);
  inline int putchar(int c) { return fputc(c, stdout); }
}

import unistd: rmdir;              /* remove()'s body needs it, no export does */

int remove(const char *path) { ... }
```

- **Everything exported is in the section.** `export` after it is an error ("a
  module declares all its exports at the top"); a function the block declares is
  defined below it without the word, and stays exported. No other forward
  declarations are needed: tcc reads the file once, top to bottom, and the block
  declares what the bodies below call -- private helpers that call each other
  still need a prototype, as in C.
- **No bodies in it**, except an inline function's (that body is the interface)
  and a struct's methods (decl/method.c). A function definition there is "an
  exported function's body in the export section".
- **The interface is complete at its end.** `tcc -fmodule-interface FILE` reads the
  module only that far, writes the `.ymi` (and the `-fmodule-header=` header) and
  stops: no object, no function bodies parsed -- milliseconds even for libc's
  `stdio`. Its bytes are those of the whole compile's interface
  (test_yasc_module_build.py), so a build may write it either way.
- **Imports above its end are the interface's**: the `.ymi` lists them, and every
  importer loads them first (the exports name their types). **Imports below it are
  the bodies' own**: not in the `.ymi`, invisible to importers.
- A `#pragma yasc c_header` block is part of the interface: below the section it is
  an error (an interface built from the section alone would miss it).
- `scripts/yasc_export_block.py [-i] FILE...` rewrites a module of the older form
  (`export` on each declaration, anywhere): the prototypes go into an export block
  where its first export was (or before its first body), the definitions stay.

## Cycles

Two modules may import each other when at least one of the two imports is below
its export section:

```c
module stdlib export {             /* stdlib's interface needs nothing */
  void *?owned malloc(size_t n);
  _Noreturn void abort(void);
}
import unistd *;                   /* bodies: getpid() for abort() */
```
```c
module unistd;
import stdlib *;                   /* interface: an export names stdlib's type */
export { pid_t getpid(void); ... }
```

- unistd's interface needs stdlib's; stdlib's needs nothing. So stdlib's interface
  builds first, then unistd's, and both objects compile in either order.
- Compiling `stdlib` itself loads unistd's interface (a body import), which imports
  stdlib back: its declarations name `stdlib.malloc`. That import is satisfied by the
  unit being compiled -- its export section is over, every export is declared -- and
  `stdlib.x` reads as the unit's own `x` (`yasc_self_ns`, a `sym_find` fallback like
  `import M *`'s). Before the end of the section the same import is still an error.
- Export sections that import each other (`a` imports `b` above its block, `b`
  imports `a` above its block) cannot be built: "the export sections of these
  modules import each other: 'b' imports 'a' (b.yc:2), 'a' imports 'b' (a.yc:2)
  ...". Move the import that only bodies need below its block.

## Interfaces built on demand

A compile that imports a module needs its interface. When the `.ymi` is missing --
or from another compiler, ABI or format, or made from a source that changed since
-- and the module's source is at hand, the compile builds it:

1. `import a.b;` (or a `#pragma yasc import a.b` of a C header) looks for the source
   `a/b.yc`: in the **module root** of the file being compiled (its directory, one
   level up per `.` of its own module name -- `stdio/scanf.yc` of module
   `stdio.scanf` finds `stdlib.yc` and `lib/x.yc` next to `stdio/`), then in each
   `-fmodule-src=DIR`, then in the include directories (`-I`, `-isystem`, the system
   ones): a module shipped next to its header, as tcc's own (below). A root goes
   up by dropping a directory (`internal/m.yc` of `internal.m` has its root in `.`,
   so its modules are `sys/b.yc`, not `internal/../sys/b.yc`), except a symbolic
   link's, whose `..` is its target's parent.
2. The interface found (`yasc_ymi_find`) is up to date when its header matches: the
   format, the compiler id, the module name, the source's **stamp** (mtime with
   nanoseconds and size, recorded in the `.ymi`), and -- with `-fmodule-header=` --
   that it holds the C text an umbrella's header copies.
3. If not, the compile stops (`yasc_need_build`, no diagnostic), and the driver
   (tcc.c `yasc_jobs_next`) runs `-fmodule-interface` on that source in a **fresh
   compiler state** with the same options (another file, no object, no `-MD`). That
   compile may need other interfaces first: the jobs stack, and a module already on
   the stack is the export-section cycle above. Then the stopped compile runs again
   from its start. The aborted work is the preprocessing up to the import, which
   sits at the top of the file.
4. The interface is written where a module's compile writes it (the first
   `-fmodule-dir=`, else the object's directory), through a temporary and a rename:
   parallel compiles that build the same interface do not see half a file.

- **Unchanged bytes keep the file's time.** An edited body changes only the stamp;
  the writer then replaces the file and puts its old time back, so make (which
  rebuilds importers from `-MD`'s `.ymi` lines) rebuilds no importer.
- **Without the source** (an installed library: `/usr/include/stdint.ymi`) the
  interface is used as found, as before.
- **`#include <a/b.h>` of a header not written yet**: when the include finds no file
  and `a/b.yc` (or, for `<private/a/__b.h>`, module `a.b`) is a module source, a yasc
  unit does what that header would -- `import a.b *` -- after building the interface
  if needed. Regular C needs the header itself: with `-fmodule-header=DIR` the build
  writes it there (put `-I DIR` on the command line too), without it the error says so.
- `-fno-module-build` turns it off (a missing interface is "not found: compile it
  first"). An editor's `-fsyntax-only` builds interfaces only with `-fmodule-dir=`:
  never into its working directory.
- A build therefore needs no module order: compile every source in any order, `-j`
  as wide as it likes (`test_parallel_make_without_an_order`). The `-fmodule-deps`
  recipe below still gives make exact dependencies.

## Namespaces

| Import | The importer writes | |
|---|---|---|
| `import lib.vec;` | `lib.vec.vec2_t`, `lib.vec.vec_add(a, b)`, `struct lib.vec.vec2`, `lib.vec.AXIS_X` | the module's name, dotted as written |
| `import lib.vec as v;` | `v.vec2_t`, `v.vec_add(a, b)` | an alias (one identifier) |
| `import lib.vec *;` | `vec2_t`, `vec_add(a, b)` | the plain names |
| `import lib.vec: vec_add;` | `vec_add(a, b)` **and** `lib.vec.vec2_t` | only the listed names plainly; the rest stays qualified |

**Tags between modules (C 6.2.7).** Modules are translation units of their
own, so two struct (or union) types with the same tag -- from different
modules, or one of them plain C -- are one type when at least one was never
completed.  A module that only points at `struct stat` declares it without a
body; its importers see the type <sys/stat.h>'s module defines, also behind
that module's pointers (`p->st_size`, `p[i]`, `sizeof *p`).  Two complete
ones stay two types (`struct a.pt` is not `struct b.pt`).  Under `import *`
a tag both modules export names the complete one (and a module that exports
`stat()` and `struct stat` wins over one that only declares the tag).
`yasc_tags_one_type`, `yasc_star_merge` (module.c);
`test_yasc_module_umbrella.py::test_a_tag_one_module_only_declares_*`.

A module can be imported in several of these ways at once. The importer's own
names never collide with a module's: it may declare its own `vec2_t`, `struct
vec2`, or a local `count` next to `lib.vec.count`.

- **What a name is.** An export of module `M` is declared in its importers as the one
  identifier `M.name` -- a '.' no source identifier contains. The interface writer
  spells the module's own file-scope names (and tags, enumerators, a method's
  `TAG__NAME`) that way in the `.ymi` (format version 2); members, parameters,
  locals and regular-C names (`size_t`) stay as they are. A name the module itself
  reached through another module (`g.pt_t`, or plain under `import geom *`) is
  written as that module's `geom.pt_t`, so an interface never depends on how its
  importer names the modules.
- **The C symbol** of an exported function or object is the plain name: the importer
  gives `M.name` the asm label `name` (decl.c). `-fmodule-header=` writes plain
  names too.
- **Reading `alias.name`.** With aliases registered, `next()` hands each identifier
  that starts one to `yasc_ns_next` (module.c), which reads `alias . name` (a dotted
  alias part by part, the longest alias winning) and makes it the token `M.name`,
  so every part of the parser -- types, tags (`struct v.vec2`), expressions, yasc
  static method calls (`v.vec2.make()`) -- sees one name. Not after `.` or `->` (a
  member), not while an interface is replayed, and not when a variable or type of
  that name is in scope (it hides the alias, as a local hides a global). An
  unknown `alias.nosuch` is "module 'lib.vec' has no export 'nosuch'".
- **A `constexpr` by its module's name.** An exported constant reaches the importer
  as its macro (plain `NAME`, for C readers too), so it is no `M.name` symbol: the
  loader keeps the names of a module's `#pragma tcc yasc_constexpr` lines
  (`YascLoaded.cx`), `yasc_ns_lookup` counts them as exports, and `M.NAME` reads
  `NAME` unexpanded and then its macro (`pp_subst_constexpr`, tccpp.c) -- also in
  `import M: NAME;`, in `case` labels and `_Static_assert`. In a C macro's argument
  or body (`LOG_UPTO(syslog.LOG_ERR)`) `macro_subst` leaves a constexpr after
  `IDENT .` for the parser, the same rule.
- **`import M *`**: `sym_find` and `struct_find` fall back, for a name that is not
  declared, to the `*` modules' `M.name` (`yasc_star_sym`). The file's own
  declarations hide them; a name two `*` modules export is "exported by more than
  one module imported with '*'" where it is used.
- **`import M: x, y;`** fills the same map, for the listed names only: `yasc_only_add`
  looks each up as M does (`yasc_ns_lookup`, so a name M re-exports counts) and an
  unknown one is "module 'M' has no export 'x'" at the import itself, not at the use.
  The alias is registered as for a plain `import`, so the unlisted names stay reachable
  as `M.x`; a name two listing/`*` imports share keeps the ambiguity error. A list and a
  plain `import M;` of the same module in one file: the wider rule wins. With `export
  import` it is an error — a re-export is the module's whole interface (the `.ymi` has
  no per-name form).
- **Diagnostics.** A plain use of an export that is not imported plainly is
  "'count' undeclared: module lib.vec exports it, write lib.vec.count" (or the
  alias); under an `import M:` that does not list it, the note says so and offers
  the qualified spelling. A file-scope function or object of the importer's main file whose name is
  an export's C symbol is an error ("rename it or make it static"); a header's
  declaration of the same function is regular C's business and is left alone.
- Tests: `test_yasc_modules.py` (`test_namespace_*`), `test_qemu.py`
  (`test_yasc_modules_run`, `test_yasc_methods_module_run`,
  `test_yasc_modules_example` use all three forms).

## File names

yasc sources are `.yc` files: modules and plain yasc files (a program's `main.yc`)
alike. A `.yc` file is yasc **whatever the command line says**: under `-ccompat` (or an
explicit `-std=c..`) it is compiled as without it -- the safe defaults, the dialect from
its first line -- and the options come back for the files after it. A build hands every
file the same flags (YasOS's `build_rootfs.sh` gives libc's compiles `-ccompat`), so
the extension is what tells the yasc sources apart; gcc, clang and their build files
never pick one up by accident. `-x yc` says the same of the files after it (an editor
checking its buffer on stdin); `-x c` goes back to regular C.

There is no separate extension for modules: one file is one module, interface and
body together, and `module NAME;` says which files are modules (`-fmodule-deps`
finds them). C++ needs one (`.ixx`, `.cppm`) because it splits a module into an
interface unit and implementation units. The interface tcc writes is the `.ymi`
(C++'s `.ifc` / `.pcm` / `.gcm`).

A `.c` file is still yasc where it was before (no `-ccompat`, `-std=yasc`, `#pragma
yasc`); `.yc` adds a way that does not depend on the flags.
`tests/ir_tests/test_yasc_extension.py`.

## Checks at module compile time

- An exported declaration may only name exported types (or types from legacy
  headers / other modules):
  - a private struct/union by value, or a private enum: error (checked when the
    export is parsed, and again at the end of the unit, for a body defined later);
  - a private typedef name, or an enumerator of a private enum (e.g. an array
    size): error, checked on the interface tokens.
  Through a pointer a struct may stay opaque. Opaque handles are written as
  `export typedef struct sock sock_t;` with the struct body private.
- An `export inline` body may only use exported names (it is compiled in the
  importer): a private function or object, or `struct s` whose body is private, is
  an error. Names are looked up at file scope, so a local that shadows a private
  global in an inline body is reported too (rename it).
- A file-scope `static` in a module says nothing (no `export` is private already):
  `-Wredundant-static` (in the safe default) says to drop it -- not for a `static`
  from a macro, a block-scope `static` (storage duration), `[static n]`, or a name a
  header declared extern (there `static` keeps C's warning, dropping it is the error
  below).
- `export static` is an error, except `export static inline` (no symbol; the body
  goes to importers). A plain `export inline` is also defined in the module (a global
  symbol, for C callers); yasc importers get its body, both are written to the
  interface as `static inline`.
- `extern` in a module names something outside it: not private, so an exported
  inline function may call it.
- A name a header (or an `extern` line) declared with external linkage is a public
  interface: the module's own declaration of it without `export` would be private,
  which contradicts it, so it is an error that says to write `export` (C would only
  warn "static storage ignored" for a function, and quietly make an object static).
  An explicit `static` keeps C's warning.
- `export` under `#pragma pack` is an error for now (the importer would need the
  same pack state); `__attribute__((packed))`, or a `#pragma pack` inside the
  struct body, travels with the tokens.
- Export sections may not import each other: the error prints the whole chain
  (`'a' imports 'b', 'b' imports 'c', 'c' imports 'a' ('a' is the module being
  compiled)`), so the place to break one is visible. Imports below the section may
  (see "Cycles"). An import that comes from a
  header's `#pragma yasc import` is named as such: only the imports a file asks
  for itself order a build (see `-fmodule-deps` below), so a chain of those is
  what the build has to fix.
- Not yet: a private function that is declared but never defined.

## The interface file (`.ymi`)

The interface is a **token stream, not a serialised symbol table**: the exported
declarations after preprocessing, function bodies removed (except `export inline`),
`export` dropped. The importer replays it through the ordinary parser, the same way
`defer` replays its saved body. One parser, so an interface cannot mean something
different from the source, and there is no Sym/CType graph to serialise.

What it buys over parsing the source: no preprocessing, no `#include` searches (the
failed header opens that cost the board a lot of compile time), no function bodies,
and nothing that depends on the importer's macros.

Layout (little-endian):

```
magic "YMI1"
u32 format version (7 = the source stamp and has-C-text word; 6 = the
    private word; 5 = the c_header blocks below carry their lines; 4 = one
    c_header string, the C text and its headers; 3 = "+NAME" re-exports;
    2 = the module's names written M.name)
str compiler id: "tcc VERSION ptrN longN ldN ucN fabiN" -- version and the ABI
    facts that change layout; a mismatch makes the reader say "rebuild it"
str module name
str module source file (for diagnostics: line markers refer to it)
5 x u32 the source's stamp: mtime seconds (low, high), nanoseconds, size (low,
    high) -- an importer that finds the source builds the interface again when
    they differ; the writer ignores them when it compares the bytes
u32 1 when the C text below is there (compiled with -fmodule-header=)
u32 count, str each: includes -- the legacy headers the main file included:
    `<h>` as written (the importer searches its own paths), "h" as the absolute
    path found
u32 count, str each: the imports of the export section ("+NAME": the module
    re-exports NAME); those below it are the bodies' and not written.
    "~NAME": a module a main-file #include brought in the export section (its
    C header's `#pragma yasc import`): the interface may name its exports, so an
    importer loads its declarations even where the same #include finds another
    library's header -- but not its c_header text, which that header gives
    its own way; an `import NAME` later in the unit replays it.  The C header
    writes no #include for it (the module's own #include is there).
u32 count, then per `#pragma yasc c_header` block: u32 the line its first text
    line is on, str the block's lines as written -- an importer replays them in
    its own buffer under those numbers, so an error in that text names the
    module's line (a #line the block itself carries would move them: such a
    block is not stored)
u32 0 or 1: are the declarations kept as C text? then str that text, and u32
    count, str each: the headers they need
u32 count, str each: strings -- the spellings of identifiers and keywords
u32 count, then that many u32 words: tokens
```

`str` is a u32 length and the bytes, no terminator. Token words:
- a punctuator or other token without a value: its code (< 256);
- an identifier or keyword: `256 + index into strings` (a unit numbers its
  identifiers in the order it meets them, so codes are not portable; keyword codes
  change with tcctok.h);
- a value token (0xc0..0xd4): its code, then its value: one word for int, char,
  float, line number and pack-replay tokens; two (low first) for long long and
  double -- long double is written as a double, which the target's is; strings
  and pp-numbers: the size with the NUL, then the bytes padded to a word.

Each export's piece of the interface is its tokens as written, after macro
expansion: an object gets `extern` and loses its initializer, a function
definition becomes its prototype, an inline definition keeps its body as
`static inline`. `tests/ir_tests/test_yasc_modules.py` has a decoder (`_load_ymi`).

- The writer replaces the file only when the bytes change, so editing a function body
  does not touch the `.ymi` and `make` does not rebuild every importer.
- `-MD` lists every `.ymi` read, so importers rebuild when an interface changes.

### Where it goes and how it is found

- Writing: `-fmodule-dir=DIR` (default: the directory of the `-o` object). Module
  `net.socket` writes `DIR/net/socket.ymi`. `-fsyntax-only` writes no interface (nor a
  `-fmodule-header=` header): an editor checking an unsaved buffer would leave one in
  its working directory for later imports to find.
- Reading: each `-fmodule-dir=` in order, then the object's directory, then the `-I`
  paths, then the system include directories (`-isystem`, the sysroot's `usr/include`):
  an installed library puts its interfaces next to its headers (YasOS libc installs
  `/usr/include/stdint.ymi`), so `import stdint;` finds them as `<stdint.h>` is found.
  Not found: "module 'a.b' not found: compile it first". Another compiler or
  ABI (the id differs), another format version, another module's file under that
  name, or a damaged file: an error saying which, with "rebuild module 'a.b'".
- Build order is no longer needed (interfaces are built on demand, above); for
  exact make dependencies, `tcc -fmodule-deps FILE...`
  prints what each file is and imports, without compiling or importing anything (no
  interface needs to exist yet): a `module NAME` line, an `import NAME` line per
  import the file itself asks for, and a `header-import NAME` line per import some
  #include'd module C header asks for with `#pragma yasc import` — the same
  dependency, but not this file's will, so a build orders by the `import` lines and
  takes `header-import` as dependencies only (two modules whose headers reach each
  other still build, in either order, once one interface exists). With several files,
  a `file PATH` line comes before each file's lines; `-o FILE` writes them to FILE.
  It runs the preprocessor, so `#if` and macros count, and looks only at file-scope
  declarations of the main file in yasc (a struct member or local named `import` is
  not one; plain C prints nothing). Pass the include flags: the scan stops at an
  `#include` it cannot find, and the import behind it would be missing.

### With make

Each object depends on the interfaces it imports; an interface comes with its
module's object. `-MD` adds every `.ymi` an object read (imports of imports too),
so later builds rebuild importers when an interface changes -- and only then: the
writer keeps an unchanged `.ymi` as it was.

```make
TCC = tcc
SRCS = main.c shapes.c geom.c
all: $(SRCS:.c=.o)
%.o: %.c
	$(TCC) -c $< -o $@ -MD -MF $*.d
# module a.b -> "a/b.ymi: x.o ;"   import a.b -> "x.o: a/b.ymi"
%.mdep: %.c
	$(TCC) -fmodule-deps $< | awk -v o=$*.o '{ i = $$2; gsub(/\./, "/", i); i = i ".ymi" } \
	  $$1 == "module" { print i ": " o " ;" } \
	  $$1 == "import" || $$1 == "header-import" { print o ": " i }' > $@
include $(SRCS:.c=.mdep)
-include $(SRCS:.c=.d)
```

With `make -j` this builds geom, shapes, main in that order; a function body edited
in geom rebuilds geom.o only, a changed signature rebuilds its importers
(`test_yasc_modules.py::test_module_deps_orders_a_parallel_make`).

## Legacy C

- `#include` is unchanged: textual, C rules.
- **Which files are yasc** (`BufferedFile.yasc`): the main file of a yasc unit
  (`-std=yasc`, or safe mode without `-ccompat`), any file that says
  `#pragma yasc` (from the pragma on), a header found through `-iyasc DIR` (or
  `YASC_INCLUDE_PATH`; searched as `-I`, and a `"..."` header next to one is
  yasc too -- as if it began with the pragma), and an imported interface. An
  `#include`d file starts in regular C. `TCCState.yasc` follows the file and the macro
  being read (combined's per-file dialect: a macro defined in regular C,
  `MACRO_YASC` clear, expands as regular C between "yasc off/on" markers).
- A pointer written in regular C is **unchecked** when seen from yasc (like
  Kotlin platform types): its pointer node carries `YASC_UNCHECKED`, and it
  converts to and from `owned` and `view` pointers without a diagnostic; the
  flow checks (-Wlifetime) take it as neither maybe nor null -- checks start at
  the yasc variable it lands in. So `char *owned p = c_name();` and handing an
  owned result to a C function (`c_take(make())`) are silent, while the same
  with a pointer declared in yasc still warns. An owned variable passed to a
  C function's parameter says what happens to it (2026-11-23):
  `c_use(borrow(p))` lends it (p is still owned), `c_keep(move(p))` hands it
  over (p is moved there); a plain `c_use(p)` is -Wimplicit-move's "'p' is
  owned and goes to a regular-C parameter: write borrow(p) or move(p)" (a
  fix-it adds borrow). A call's owned result needs neither. Replaces the
  earlier "reads as `?view`" rule, which would have flagged every C call.
- The arguments written inside a regular-C macro are regular C too, and so is
  a yasc macro used inside one (its expansion is inside the markers): with
  tcc's function-like `va_arg`, `va_arg(ap, char *)`. A regular-C macro inside
  a yasc macro (its body or an argument) is regular C. A `*` is in the dialect
  it was written in: `PTR(char) p` with a regular-C `PTR` is an unchecked
  pointer, though `p` is yasc again; `PTR(char) view p` qualifies it.
- `tcc -E` keeps the dialects for the compile of its output: the line markers'
  flags 1/2 say where a header starts (regular C) and returns (the dialect of
  the file it returns to), and an `-iyasc` header gets its `#pragma yasc`. A
  regular-C macro's expansion in yasc code is written between
  `_Pragma("tcc c_begin")` and `_Pragma("tcc c_end")`, inline (the lines
  stay); compiling the output, `#pragma tcc c_begin` / `c_end` (also through
  `_Pragma`) turn the dialect off and on as the markers do, kept in a saved
  body as those markers, so the output compiles to the source's object with
  its diagnostics (test_yasc_c_macros.py).
- The pointers a regular-C macro writes inside yasc code (`NULL`, `offsetof`, a
  header's `((char *)p)`) are unchecked too. `pp_in_c()` (tccpp.c) answers "is
  the token just read regular C, in a unit with yasc in it?"
  (`tcc_yasc_unit`).
- Only units that are yasc mark anything: a regular C unit (`-ccompat`, the
  self-host build) gets the same pointer nodes and code as before. In a unit
  that turns yasc with a `#pragma yasc` after its `#include`s, the headers read
  before the pragma are not marked: put the pragma first, or use `-std=yasc`.
- Bodies saved and compiled later (static inline functions of a header,
  deferred bodies) are replayed from the main file, so their locals count as
  yasc; it does not matter today, since C code has no owned pointers to check.
- **GCC attributes refine it** (`attr_apply_pointer_facts`, attribute.c): a C
  header that says what it means is believed over "unchecked".
  - `malloc` (or `malloc(dealloc, n)`): the result is `?owned` -- `owned`
    with `returns_nonnull`. Storing it in a view or discarding it warns, and so
    does a pointer that is not `?` (the flow checks); `char *?owned p =
    malloc(n);` is the yasc spelling.
  - `malloc(dealloc, n)`: the deallocator's n-th parameter is
    `?owned drop`, so freeing a pointer yasc code does not own warns.
  - `nonnull(i, ...)` / `nonnull`: those parameters are marked
    (`SymAttr.nonnull`) and a null constant for one is a `-Wnonnull` warning, in
    every unit (in `-Wall`, so in safe mode). As with GCC, every declaration's
    `nonnull` counts: a redeclaration or the definition adds its marks to the
    earlier ones (`patch_type`, attr_merge.c). "Not `?`" means more once the
    flow checks exist.
  - yasos libc (branch feat/yasc-attributes, `sys/_attrs.h`) puts them on its
    allocators (`malloc`..`strdup` with `free`, `fopen` with `fclose`, `opendir`
    with `closedir`, `popen` with `pclose`) and `nonnull` on the functions that
    read a whole string. `__has_attribute` reports the three.
  - `yasc_view` / `yasc_maybe` on a struct member (`attr_apply_member_facts`,
    tcc only): its pointer is `view`, with `yasc_maybe` `?view`, so yasc
    code dereferences it without `unsafe` and the flow checks see what is stored
    in it.  A struct has one definition, so a yasc copy of it in a side header
    (as `sys/yasc/*.h` redeclares functions) is not possible; the attribute
    keeps it in the C header.  The outer pointer only, after the member's
    declarator (or in the specifiers, for every declarator); on a member that is
    not a pointer, or `yasc_maybe` alone, a warning.  yasos libc spells them
    `__yl_view` / `__yl_view_maybe` (empty where `__has_attribute` says no), on
    the syscall contexts (`sys/syscall.h`): `view` where libc points the member
    at its own object, `?view` where it passes on its caller's pointer.
    test_yasc_member_view.py.
- Not yet: `access(write_only, n)` as `out`, `warn_unused_result`, and side
  files of annotations for C libraries we cannot edit.
- **Headers a module includes**: their declarations are needed by the exported
  signatures (`size_t`, `FILE *`), so the `.ymi` records the legacy headers the
  module's file scope included, and the importer includes them before replaying
  the tokens (include-once applies). Their macros therefore do reach the
  importer: legacy headers are legacy. The module's own `#define`s never do.
- **C code calling a module**: compiling the module with `-fmodule-header=DIR` also
  writes `DIR/a/b.h`, a C99 header (gcc `-std=c99 -Wall -Wextra -pedantic` clean):
  - an include guard `YASC_MODULE_A_B_H`, the module's `#include`s, and
    `#include <c/d.h>` for each module it imports (so C callers use `-I DIR`, and
    generate the imported modules' headers into the same DIR);
  - `#ifdef __YASC__` / `#pragma yasc import a.b` / `#else` around the
    declarations: yasc code including the header imports the module instead
    (below, "C headers that import");
  - the exported declarations, with the yasc qualifiers (`owned ?view out
    drop`) left out -- C has no use for them, and defining them as empty macros
    would break C code that uses `out` or `view` as names;
  - a plain `export inline` as its prototype (the module defines it), an
    `export static inline` with its body; a body that uses `defer` cannot be C: an
    error, only with `-fmodule-header=`;
  - numbers keep their type (`4000000000ul`, `0xff...ull` as decimal with its
    suffix), floating constants are written back with enough digits;
  - the module's `#pragma yasc c_header begin` .. `#pragma yasc c_header end`
    blocks, after the `#include`s and before the declarations (below).
  Written only when its bytes change, like the interface.
- **Installed and internal headers**: the declarations of `export public { ... }` go to
  the installed header, those of `export private { ... }` (or `export { ... }`, or an
  `export DECL;` line) to the internal one. tcc writes them where the blocks say —
  the build never reads the sources. With both blocks, `a.b` writes `DIR/a/b.h` (the
  public block, its `#pragma yasc c_header` text and the imports above the section and
  in the public block) and `DIR/private/a/__b.h` (`#include <a/b.h>`, then the private
  block and its re-exports); C code inside the library includes the internal one and
  gets both. An importer's internal header includes the internal header of a module
  that has one, an installed header the installed one. The `.ymi` (format 8) records
  both C texts and which headers exist. The internal header of a module `a.b` goes to
  `DIR/private/a/__b.h`: the `private/` subdirectory of the same `-fmodule-header=DIR`
  tree, with `__` on the file name (the underscores and the subdirectory are what an
  internal header is made of, so nothing else has to know the word). An importer's
  header then writes it as `#include <private/a/__b.h>`, which the one `-I DIR` every
  C consumer already has resolves. `-fmodule-header-private=DIR2` overrides where those
  files go: when DIR2 is under DIR (say `DIR/private`, the default) the include text
  keeps that prefix; when it is elsewhere, the include stays plain (`<a/__b.h>`) and
  the build adds `-I DIR2` for what includes it. The module is still importable by
  yasc code, and an umbrella may re-export it: privacy moves the header, it does not
  hide the module.

### `nonnull` in the C header

A module's C header derives C's `nonnull` from `?`: each pointer parameter
without `?` (a view or owned pointer, a function pointer) is in the function's
`__attribute__((__nonnull__(...)))`. Do not write `__yl_nonnull` in yasc; write
`?` where null is allowed. A regular-C declaration (`#pragma tcc c_begin`) keeps
its own `__yl_nonnull`. docs/yasc_c_headers.md, "`nonnull`: derived from `?`".

### Text for the C header only: `#pragma yasc c_header`

A module cannot export a macro, and its C header is written after
preprocessing, for one target. What C callers need beyond the declarations --
the header's macros, an `#ifdef __x86_64__` arm for another compiler -- goes
between two pragmas in the module's own file:

```c
module mntent;
#include <stdio.h>

#pragma yasc c_header begin
#define MNTTAB "/etc/fstab"
#define MNTOPT_RO "ro"
#pragma yasc c_header end

export char *?borrows(mnt) hasmntopt(struct mntent *mnt, char *opt);
```

- The lines in between are compiled as any others: the module itself uses
  `MNTTAB`.
- `-fmodule-header=` copies them into the header as they are written, not
  preprocessed: macros stay macros, `#ifdef`s stay, an `#include` stays. Several
  blocks are copied in their order, together, before the declarations.
- The interface (`.ymi`) carries them too: an importer of the module compiles the
  blocks, so `MNTTAB` means the same there (module.c yasc_import). Its buffer is
  its own, but each block is read under a `#line` for the line it starts on in
  the module's file, so an error in that text names the module's line.
- Only in the module's own file (an `#include`d file: an error); `begin` inside a
  block, an `end` without one, a block left open at the end of the file: errors.
  Outside a module the lines are compiled and a warning says no header comes of
  them (with `-fmodule-header=`).
- The text is read back from the file at `end` (the preprocessor keeps no source
  text), by line number: a `#line` that moves the lines is an error; stdin has no
  file to read, so `-fmodule-header=` of stdin with a block is one too.
  `-fsyntax-only` and `-E` read nothing (`-E` writes the lines in between,
  preprocessed, without the two pragmas).
- `#pragma yasc` alone still makes a C file yasc; `#pragma yasc c_header` does not.
- A function defined in a block is the C header's text (arm_acle.h's `static inline`
  intrinsics): its body does not end the export section and its `static` is not
  reported. A module's own C header holds its blocks, so the `#pragma yasc import`
  in it does not replay them a second time (a function would be defined twice).
- **Where it goes:** `#pragma yasc c_header begin after` puts the block after
  the declarations, inside the include guard -- macros that rename what is
  declared (libc's const-keeping `strtol` `_Generic`s); `begin unguarded` after
  the include guard's `#endif`, read at every `#include` (C text that must
  follow the macros in force at each; <assert.h>'s `assert` is an alias of
  `@assert` now, see "Aliases").  Importers replay every block
  alike.  Only the module's own blocks are placed: an umbrella's header holds
  its parts' blocks before the declarations.

Tests: `tests/ir_tests/test_yasc_c_header_block.py`,
`test_yasc_module_umbrella.py::test_c_header_blocks_after_and_unguarded`.

### Constants: yasc `constexpr`

A module cannot export a macro, and its C header is written after preprocessing
-- so the constants a C caller needs (`EPERM`, `SIGINT`, `O_RDONLY` ...) used to
go in a `#pragma yasc c_header` block of `#define`s. yasc `constexpr` replaces
that for plain integer constants:

```c
module errno;
export constexpr int EPERM = 1;
constexpr int INTERNAL = 2;      /* private: stays in the module */
```

- Checked at the declaration: an integer scalar type at file scope, the
  initializer a constant expression (other `constexpr` names may be used -
  they are macros by then), the value within the declared type. No symbol, no
  storage: the compiler defines an object-like macro of the name whose body is
  the value spelled with the declared type's suffix, so every reader sees it
  exactly like the `#define` it replaces - in expressions, `case` labels,
  array bounds, `#if`, include guards. A `#undef` or a redefinition with
  another value is an error (the name means one thing).
- **An exported one crosses the boundary as that `#define` line**: the module's
  C header carries it (where its c_header blocks sit, before the declarations),
  followed by `#pragma tcc yasc_constexpr NAME`, which marks the macro in
  whoever re-reads this text - an importer replays the same line through the
  interface, so the imported name behaves the same there. Other compilers
  ignore the pragma; a value conflict between two modules' constants is then
  an error at the second import, naming both declarations.
- **A typedef of a compiler type macro keeps the macro:** `typedef __SIZE_TYPE__
  size_t;` is written so, not as this target's `unsigned int`, when the source says
  one `__X__` object-like macro and the declaration is that plain name. Another
  macro (the module's own, which the header would not see) is written expanded.
- **`bool`, `true`, `false`** are yasc words; a C header whose text uses them
  includes <stdbool.h> (once), so it reads as C11 too.
- **The header keeps the source's spelling** (`0040000`, `(1 << 0)`,
  `200112L`, `SIGCLD = SIGCHLD` writes `SIGCHLD`) when it is numbers, operators
  and other constants' names (not `M.X`) and C gives it the declared type;
  otherwise the value in decimal with the type's suffix. An expression that is not one operand gets
  parentheses, in the macro and in the header (`SHIFT + 1` writes
  `(SHIFT + 1)`; `-1`, `~X` and `(1 << 0)` stay), floating ones too. The module's own macro is the same tokens, so a C header that
  `#define`s the same text (POSIX repeats `SEEK_SET`, `RENAME_NOREPLACE`) is the
  same macro.
- **The same constant again** - another module's, a C header's (marked or a
  plain `#define`, before or after), a second declaration - is fine when it is
  the same macro: the same spelling, as C's `#define` rule says (`1` and `(1)`
  are not). `constexpr int NAME` reads NAME as the name even when it already
  is a macro (a plain macro counts as the name when `=` or `[` follows it, so
  `constexpr MYT X` with a macro type still expands MYT). Another body is an
  error.
- **Strings:** `constexpr char MNTTAB[] = "/etc/fstab";` makes
  `#define MNTTAB "/etc/fstab"` (a sized array must hold the text and its 0).
  Literals and other constexpr strings join as C joins adjacent strings:
  `constexpr char PRId64[] = __PRI64 "d";`, `constexpr char Q[] = m.A "-";`.
  When it names a constant, the macro and the C header keep the spelling
  (`#define PRId64 __PRI64 "d"`, `m.A` as `A`: C names are plain), so a name
  whose value is a `constexpr if` arm's stays right on every target; only
  literals give the joined bytes (`"x" "y"` -> `"xy"`). The spelling is read
  from the declaration's source text (an exported declaration is replayed with
  its names expanded already), so one declaration's initializer is what it
  writes up to its `,` or `;`, comments and line breaks allowed.
- **Pointers made of an integer:** `constexpr sighandler_t SIG_ERR =
  unsafe_cast<fn(sighandler_t)>(-1);` (`addr(T *)` for data pointers). The
  module's macro is the initializer as written; the header, which importers
  compile too, gets the C cast `((void (*)(int))-1)` - a C-header macro
  expands as regular C in yasc code, so the cast is fine there. `constexpr`
  puts no `const` on the pointee: `constexpr void *X` is `((void *)...)`.
- **Addresses:** `constexpr const fenv_t *FE_DFL_ENV = &__fe_dfl_env;` (an
  object's or a function's address). The header writes it as written, in
  parentheses: `#define FE_DFL_ENV (&__fe_dfl_env)`.
- **Aggregates:** `constexpr pthread_mutex_t PTHREAD_MUTEX_INITIALIZER = {{0}};`
  (a struct, union or array). The macro and the header are the braced
  initializer as written; the declaration that uses it checks it.
- **Floating and complex constants:** `constexpr double HALF = 0.5;`,
  `constexpr float _Complex _Complex_I = (0.0f + 1.0fi);`,
  `constexpr float _Complex I = _Complex_I;` (libc's complex.yc). The value is
  worked out and checked here, and its type must be the declared one as C reads
  the spelling (`constexpr double X = 1.0f;` is an error: write the suffix).
  The macro and the C header keep the spelling as written: numbers,
  `+ - * / ( )` and other constexpr names (`m.X` as `X`), so `I` is
  `#define I _Complex_I`, as C 7.3.1 has it.

Tests: `tests/ir_tests/test_yasc_constexpr.py`, `tests/ir_tests/test_yasc_header_forms.py`.

### Constants for each target: file-scope `constexpr if`

A constant whose value is the target's (fcntl's `O_DIRECTORY`: `0040000` on
ARM, `0200000` on x86_64, where the host build runs):

```c
export public {
  constexpr if (__arm__) {
    constexpr int O_DIRECTORY = 0040000;
  } else if (__x86_64__) {
    constexpr int O_DIRECTORY = 0200000;
  } else {
    constexpr int O_DIRECTORY = 1;
  }
}
```

- The condition is a constant expression, read with this target's macros:
  this target's arm is compiled. Its text is kept as written, and the header
  (and importers, which compile that text) gets every arm:
  `#if __arm__` / `#elif __x86_64__` / `#else` / `#endif`, each constant a
  `#define`. The condition reads as C's `#if` does: `defined(X)` (or
  `defined X`) is 1 or 0, and a name left over that names nothing is 0
  (`__cplusplus`, a `-D` the build did not give).
- **Another target's arm** is not compiled: its constants and constexpr
  functions only write their text (the names in it may be that target's:
  `__WCHAR_MAX__`), and its word aliases too, read from the source (the lexer
  may make C23's `thread_local` a keyword).
- **Target words:** `__arm__`, `__thumb__`, `__thumb2__`, `__aarch64__`,
  `__x86_64__`, `__i386__`, `__riscv`, `__linux__`, `__YasOS__`, `__APPLE__`,
  `_WIN32` are this target's macros where it has them and constants 0
  elsewhere, in all yasc code (not macros: C's `#ifdef __x86_64__` keeps its
  meaning). In C, `#if __x86_64__` is 0 where it is not defined: the same.
- An arm holds constexpr declarations (constexpr functions too), typedefs and
  word aliases (`alias thread_local = _Thread_local;`); one level, at file
  scope. A word alias or constexpr function there is C-only in the header
  (`#ifndef __YASC__`): yasc importers get it from the interface, where the arm
  is this target's.
  This target's constants are defined when the group closes, so they cannot use
  each other inside an arm.
- **A typedef in an arm**: a type that is the target's (stdint's `int64_t`,
  `long` on x86_64 and `long long` on ARM).  This target's arm is declared and
  exported; the C header gets every arm's text under the same `#if`, and the
  C declarations do not repeat it.

### Constexpr functions: `constexpr T NAME(PARAMS) { return EXPR; }`

The function-like macros that compute a constant -- `WEXITSTATUS`, `S_ISDIR`,
`LOG_UPTO`, `ELF32_ST_INFO`, `UINT64_C` -- usable in `case` labels, array
bounds and static initializers, and by C in `#if`:

```c
export public {
  constexpr int WEXITSTATUS(int s) { return (s & 0xff00) >> 8; }
  constexpr int WIFEXITED(int s) { return WTERMSIG(s) == 0; }
  constexpr unsigned long long UINT64_C(unsigned long long c) { return c; }
}
```

- The body is exactly one `return EXPR;`. A call reads as EXPR, each
  parameter the argument converted to its type as a call converts it, the
  whole converted to the result type: a constant when the arguments are.
- **Each argument once, or no side effects:** an argument whose parameter
  EXPR uses more than once may not assign, `++`/`--` or call anything but a
  constexpr function ("argument 1 of 'TWICE' is evaluated 2 times").
- Only a call: no address, no value of the name. It follows the namespace like
  an alias (`w.WEXITSTATUS(s)`, `import w *`), and its body is the interface.
- **The C header** gets a macro, the body as written, every parameter use
  converted: `#define WEXITSTATUS(s) (((s) & 0xff00) >> 8)`. An integer of
  int's rank or more converts by C's own rules -- `((c) + 0ULL)`, no cast, no
  typedef name -- so `#if UINT64_C(1) << 40` reads; anything narrower or not
  an integer by a cast (`((unsigned char)(val))`). A name in the body must be
  one the macro can read: a parameter, a constant, another constexpr
  function, a member after `.` or `->`, a keyword such as `sizeof`.
- In a `constexpr if` arm, a type that differs by target: stdint's
  `UINT64_C` (`unsigned long` on x86_64).
- **`literal` parameters** (C23 7.22.4's integer-constant macros):
  `constexpr unsigned long long UINT64_C(literal unsigned long long c) { return c; }`.
  The argument is an unsuffixed integer literal, maybe after a sign, read as a
  literal of the parameter's type: `UINT64_C(18446744073709551615)` fits
  without a warning; a suffix (`UINT64_C(5u)`), a value the type cannot hold or
  anything but a literal (`UINT64_C(x)`, `UINT64_C((5))`) is an error. The C
  header pastes the suffix, as C's macro does: `#define UINT64_C(c) c ## ULL`
  (`long` is `L` on every target; `int` pastes nothing). The type is int's
  rank or more (`int`, `unsigned`, `long`, `long long`), and only a constexpr
  function's parameter may say it; elsewhere `literal` is a name. The lexer
  reads the literal (a body saved for later keeps its tokens as read).
- **In `#if`:** yasc code's `#if` calls a constexpr function as code does
  (`#if UINT64_C(1) << 40`), where C's `#if` expands its macro; a name that
  is neither stays C's 0.

libc: sys/wait.yc, sys/stat.yc, syslog.yc, elf.yc, linux/fb.yc, stdint.yc.
Tests: `tests/ir_tests/test_yasc_constexpr_functions.py`.

### Headers the module passes on: `#include` in an export block

```c
export public {
#include <sys/wait.h> /* POSIX: <stdlib.h> gives WEXITSTATUS .. */
  @noreturn void exit(int status);
}
```

An `#include` inside an export block is part of the interface, as an `import`
there re-exports a module: importers include it, and that level's C header
includes it (the private block's: the private header), whether a declaration
needs it or not. An `#include` above the block stays the module's own: in the
header only when an export needs it.

### Aliases: `alias T NAME(PARAMS) = TARGET;`

Another name of a function or a compiler builtin, with a type of its own.
It replaces the `#pragma yasc c_header` blocks that only renamed something
(`#define alloca(sz) __builtin_alloca(sz)`):

```c
module m;
export public {
  void *?owned(m_free) m_alloc(size_t n);
  void m_free(drop void *?owned p);
  alias void *?owned(m_free) m_new(size_t count) = m_alloc;
  alias int m_print(char *fmt, ...) = m_printf;   /* m_printf declared above it */
}
```

- `alias` is a declaration word at file scope only (a name everywhere else,
  `int alias;` included); one alias per declaration, a function declarator
  with every parameter named, then `= NAME;`. The target is declared above it.
- **A function target**: the alias is declared as written and its symbol is
  the target's, so a call of it is a call of the target, checked against the
  alias's own type (its result owned, its parameters in/out) -- both types
  must agree, as a redeclaration's must. A private (static) target: the uses
  read as the target. An exported alias of a private function is an error:
  importers and C callers call the target.
- **A compiler builtin** (`__builtin_*`, `alloca`): every use of the alias reads
  as the builtin, which types the call itself; a builtin that tcc declares
  (include/tccdecls.h) is still compared with the alias's type. libc's
  `alias void *borrows(frame) alloca(size_t size) = __builtin_alloca;`
  (stdlib/alloc.yc): `borrows(frame)` is the caller's frame (docs/checks.md).
- **It follows the namespace** like any export: `import m;` gives `m.m_new`,
  `as c` gives `c.m_new`, `import m *;` gives `m_new`; a local of the name
  hides it. The interface keeps the declaration as written.
- **The C header** gets a function-like macro in its place, among the C
  declarations: `#define m_new(count) m_alloc(count)`; a variadic one
  `#define m_print(...) m_printf(__VA_ARGS__)` (a call with no variable
  arguments still holds). C cannot take the address of a macro.
- **An argument list** puts the arguments in the target's order, and `auto`
  parameters take any type (the target checks them):

  ```c
  alias bool ckd_add(auto *r, auto a, auto b) = __builtin_add_overflow(a, b, r);
  ```

  A call `ckd_add(&r, x, y)` reads as `__builtin_add_overflow((x), (y), (&r))`;
  the header gets `#define ckd_add(r, a, b) __builtin_add_overflow(a, b, r)`.
  Every parameter is passed exactly once (each argument is evaluated once, as
  in a call); such an alias can only be called. Without `auto`, each parameter's
  type is compared with the target's argument it goes to.
- **`@assert`**: `alias void assert(bool e) = @assert;` (one parameter, void)
  makes a call of `assert` read as `@assert(...)` (yasc_cheatsheet.md
  "Builtins"): the operand's text and the NDEBUG where the call is written.
  The C header doesn't get a macro among the declarations. It gets C's
  assert after the include guard, read at every `#include` (C 7.2), for C
  only (`#ifndef __YASC__`):

  ```c
  #undef assert
  #ifdef NDEBUG
  #define assert(...) ((void)0)
  #else
  #define assert(...) ((__VA_ARGS__) ? (void)0 : __assert_fail(#__VA_ARGS__, __FILE__, __LINE__, __func__))
  #endif
  ```

  libc's assert.yc. `@assert` calls `__assert_fail` whatever the importer's
  namespace says (`import assert;` names it `assert.__assert_fail`).
- **A builtin with no declaration** (`__builtin_complex`, which takes any real
  floating type) cannot convert its arguments, so the alias does: each argument
  becomes its parameter's type, as in a call. The header writes the casts:

  ```c
  alias double _Complex CMPLX(double x, double y) = __builtin_complex(x, y);
  /* C header: #define CMPLX(x, y) __builtin_complex((double)(x), (double)(y)) */
  ```

  `CMPLX(1, INFINITY)` is then a constant (a static initializer may use it,
  C23 7.3.9.3), and the infinite imaginary part stays where it is. An alias
  with `auto` parameters converts nothing.
- **A word alias**, `alias complex = _Complex;`: another spelling of a C
  keyword (a type word or a qualifier), with no type and no parameters. Where a
  type is read, the word reads as its keyword (`double complex z;`). It
  follows the namespace like the other aliases (`double cx.complex z;`,
  `import cx *;`, `import cx: complex;`), and the C header gets
  `#define complex _Complex`.
- **An attribute alias**: the target is declaration words -- keywords and
  `__attribute__((...))` lists, or nothing -- optionally with parameters:

  ```c
  alias __packed = __attribute__((__packed__));
  alias __always_inline = __inline__ __attribute__((__always_inline__));
  alias __yl_nonnull(...) = __attribute__((__nonnull__(__VA_ARGS__)));
  alias __yl_c_api(auto n, ...) = __attribute__((__yasc_c_api__(n, __VA_ARGS__)));
  alias __THROW = ;
  ```

  It is a macro of those words, one that cannot be defined again with another
  body (as a constant's). Importers and the C header get its `#define` (plain,
  as a constant's macro is). Only the parameters' names count: `auto n` is what
  lets C's declarator have `...` after a name. In a `constexpr if`, with
  `__has_attribute(X)` in the condition, each arm is its own text: libc's
  sys/_attrs.yc, sys/cdefs.yc, stdalign.yc.
- Not: aliases of objects or types (a typedef is one), or of an expression.

### The caller's const: `const?` parameters

C23 keeps the caller's const through `strchr` and its kin (QChar). A yasc
parameter says it with `const?` at its target's base type:

```c
long strtol(char *s, out const? char *borrows(s) *?endptr, int base);
```

- A call may pass `char **` or `const char **`: the levels must be the same
  but for the base type's const. The function sees `const char **` (it may
  store a pointer into `s`, which is read-only to it, without a cast).
- One per function, and not with variable arguments.
- **The C header** declares the standard prototype (no const there) and, for
  C23 (`#if __STDC_VERSION__ >= 202311L && !defined(__cplusplus)`), a twin with
  the const -- the same symbol, an asm label -- and a macro that picks one by the
  argument's type:

  ```c
  long strtol(char const * s, char * * endptr, int base);
  #if __STDC_VERSION__ >= 202311L && !defined(__cplusplus)
  long __yasc_cg_strtol(const char *, const char **, int) __asm__("strtol");
  #define strtol(s, endptr, base) _Generic((endptr), const char **: __yasc_cg_strtol, default: strtol)(s, endptr, base)
  #endif
  ```

libc: stdlib/conv.yc (strtol .. strtold). Tests: `test_yasc_attr_alias_qconst.py`.

### `<iso646.h>`: tcc's own

`and`, `or`, `not`, `bitand`, `bitor`, `compl`, `xor`, `and_eq`, `or_eq`,
`xor_eq`, `not_eq`: tcc ships the header (a freestanding header is the
compiler's). In yasc it says `#pragma tcc iso646`, and from there on the words
are operators of the unit -- words, as C++ has them, not macros; without it
they are names. C gets the macros.

Tests: `tests/ir_tests/test_yasc_alias.py`, `test_yasc_assert.py` (and `yasc_assert.c` in test_qemu.py),
`test_yasc_word_alias_float_constexpr.py` (and `builtin_complex.c` in test_qemu.py).

### Umbrella modules: an import in the export block

An `import M;` inside the export block (also `import M as c;`, `import M *;`
-- the form only changes how the module itself names M) imports M and
re-exports it (2026-11-30; until then `export import M;` above the block): an
importer of the module finds M's exports as the module's own -- `import U *;`
by their plain names, `import U;` as `U.x`, transitively through an umbrella
of umbrellas. The export block is the module's whole interface, its own
declarations and the modules it passes on, so a re-export is written one way
only: `export import M;` is an error that says where it goes. An import above the block (what the
exports use) or below it (what the bodies use) stays private: above, its module
is loaded for the importer but not named there; below, the importer never sees
it. `-fmodule-deps` lists the block's imports like the others.

**A name list re-exports those names only** (`import locale: locale_t;` in
langinfo's block): importers find just them, as `U.x`, by `import U: x;` or
`import U *;`, constants too (2026-12-01; until then a module's constants came
with any name of it). The C header holds the listed declarations rather than
including M's header, plus what C needs to read them: the constants, typedefs
of `constexpr if` arms and hand-written c_header blocks a kept declaration
names (`int f(char b[LEN]);` brings `LEN`). A constant is a macro to whoever
loads its module, so the plain name stays readable as for any import (above,
"Constants"); a name list does not hide it, `U.LEN` and `import U: LEN;` do.
A listed declaration that names an unlisted type of M is an error: list it
too. `.ymi` format 9 records the lists.

The interface lists a re-exported module as `+M` among its imports (`.ymi`
format 3). The C header includes the headers of all its imports, so C code
including the umbrella's header gets every part's declarations. Naming parts
`U.part` puts their headers in `U/part.h`, out of the way:

```c
module stdlib;
export public {
  import stdlib.malloc;         // a part's declarations land in stdlib.h
  import stdlib.mkstemp;
  int atoi(char *s);
}
export private {
  import stdlib.internal;       // in include/private/__stdlib.h only
  int __env_lock(void);
}
```

### C headers that import: `#pragma yasc import`

The C header of module `a.b` declares its exports under `#else` of
`#ifdef __YASC__`; the yasc arm says `#pragma yasc import a.b`. So an
`#include` of the header in yasc code is `import a.b *;`: the declarations with
their yasc qualifiers (owned results, view and inout parameters), by their plain
names, as the C header promises. C (`-ccompat`, gcc, clang) gets the plain
declarations. The `#pragma yasc c_header` text sits outside the `#ifdef`: the
macros reach both.

- The pragma works in any file of a yasc unit, the header itself being regular
  C; in a regular-C unit it is an error. The interface must be found (it is
  installed next to the header): a missing one is an error, never a silent
  fall-back to the unqualified declarations.
- `-E` keeps the line; `-fmodule-deps` prints an `import` line for it, so a
  build orders the compile after the module.
- `-Wimplicit-module-import` (off by default, for code that wants its imports
  written): a warning at each `#include` of the main file whose header imported
  a module the file does not import itself (before or after the `#include`) --
  for the header the file wrote, not for the headers inside it.
- Cycles: a part of an umbrella cannot import the umbrella, nor #include its
  header. tcc says which: "module 'U' re-exports 'U.p', the module being
  compiled", "the C header 'U.h' #included here brings its own header", or --
  when the umbrella's interface does not exist yet -- "if it re-exports 'U.p'";
  a module #including its own header "imports itself"; a header #included
  above `module NAME;` that imported NAME: "put 'module NAME;' first".

Tests: `tests/ir_tests/test_yasc_module_umbrella.py`.

### tcc's own headers

tcc's `include/` has its headers as modules: `stddef.yc`, `stdarg.yc`, `float.yc`,
`stdnoreturn.yc`, `stdatomic.yc`, `tgmath.yc`, `arm_acle.yc`, `yasc.yc`,
`yasc_src.yc`, each writing the `.h` beside it (committed; `make headers` after an
edit). `<stddef.h>` is C23's alone (`ssize_t` and `intptr_t` are `<sys/types.h>`'s
and `<stdint.h>`'s), plus newlib's `wint_t`. `make cross` builds the interfaces of
the ones that need no libc header next to them; the others (`<stdint.h>`,
`<errno.h>`, `<math.h>`) are built where they are imported, from the source in
the include directory. `make install` puts sources and interfaces beside the
headers. A libc's own `limits`, `stdalign`, `stdbool` and `stdint` modules come
first on the include path; tcc keeps its C `limits.h` (`include_next` for
newlib) and `stdalign.h`.

Tests: `tests/ir_tests/test_yasc_compiler_modules.py`,
`test_yasc_module_cheader_typedef_spelling.py`, `test_yasc_module_cheader_bool.py`.

## Not in the first version

- Several files per module, module partitions.
- Function-like macros to yasc importers. Object-like integer constants cross as
  yasc `constexpr` (above, "Constants"); other macro text still goes in a
  `#pragma yasc c_header` block, and shims as `export inline`.
- Mangled symbols (two modules exporting one function name in one program): the
  C symbol is the plain name, for C callers.

## Implementation steps

1. **Done.** Keywords `module`, `import`, `export` in yasc; `module NAME;` sets the unit's
   module name; private-by-default linkage in module units; `export` checks (private type
   in an exported signature, `export static`, private-then-export). Until the dialect is
   per file, "the module" means the main file: declarations from an `#include` keep C
   linkage. Sym bits `YASC_MODULE_OWN` / `YASC_EXPORT` (tcc.h) mark what the module
   declared and exported.
2. **Done.** Interface writer. `export` saves the declaration's tokens (up to its
   ';', or to a function body's '{', which stays in the file) and replays them into
   decl(); the saved tokens become the export's piece. The main file's `#include`s
   are recorded (`pp_note_main_include`, tccpp.c). At the end of the unit every
   export is checked again and the `.ymi` written (tmp + rename, only when the
   bytes change) to the first `-fmodule-dir=` or the object's directory.
3. **Done.** Reader. `import NAME;` finds the `.ymi`, checks its header, imports its
   imports, interns its strings, then pushes a small buffer of the recorded
   `#include` lines ending in `__yasc_import_end`, pushed like an included file and
   parsed by a nested decl() that stops at that marker, and replays the tokens
   into another nested decl() up to TOK_EOF. Both sit above the importer's file on
   the include stack, so nothing they declare counts as the importer's own (a
   module importing another does not make its declarations private). Tokens
   replayed from a string are never macro-expanded, so the importer's macros
   cannot change an interface. Diagnostics inside an interface name the module's
   source file and line, "In file included from" the import's line. `-MD` lists
   every `.ymi` read.
4. **Done.** `-fmodule-deps` (`yasc_module_scan`): runs as `-E` (no object, output to
   `-o` or stdout) but reads the file as a compile would (no `#pragma` passthrough)
   and prints the module/import lines. `-fmodule-dir=` came with step 2, `-MD` with
   step 3. Both options are in `tcc -hh`.
5. **Done.** `-fmodule-header=DIR`: the C header is built next to the interface, one
   export at a time (`yasc_cheader` in `yasc_export_finish`), and written by
   `yasc_header_write`. Run test: `test_qemu.py::test_yasc_modules_c_caller` (a plain
   C main through the generated headers).
6. **Done.** Unchecked pointers from regular C: the per-file dialect flag, the
   `YASC_UNCHECKED` pointer qualifier (set in `declarator.c` when `pp_in_c()`),
   `yasc_verify_assign` skipping a pointer unchecked on either side, and
   `MACRO_C` on macros defined in regular C (their expansion counted in
   `pp_c_macro` while it is read). Tests: `test_yasc_ownership.py` (the legacy C
   section), `test_yasc_modules.py::test_import_brings_unchecked_c`. Then GCC
   attributes refining it (`malloc`, `malloc(dealloc, n)`, `nonnull`,
   `returns_nonnull`) and `-Wnonnull`: `test_yasc_ownership.py` (attributes).

7. **Done (2026-11-29).** `import M: x, y;` (then `import M only x, y;`) (`yasc_only_add`: the same plain-name
   map as `*`, filled for the listed names; the alias is registered as for a plain
   `import`, and `YascAlias.restricted` makes the "undeclared" note say which import
   had the list) and `-fmodule-header-private=DIR2` for a private (no `export public` block) unit's
   header (`yasc_header_write` picks the directory from `s1->yasc_module_private`; the
   flag is parsed in `libtcc.c`, reset per TU in `state.c`). Tests:
   `test_yasc_modules.py::test_import_only_*`, `test_header_private_dir*`.

8. **Done (2026-11-30).** Privacy names the file, not only its directory: a private
   module `a.b` writes `DIR/private/a/__b.h` (`yasc_header_relname`, `yasc_header_private_
   dir`) and an importer writes `<private/a/__b.h>` (`yasc_header_module_include` asks
   the loaded module, whose interface now carries the flag — format version 6). The
   option stays as a base override. Tests: `test_yasc_modules.py::test_module_header_private_*`.

Tests: `tests/ir_tests` module pairs (module + importer, compiled in order, run on
QEMU) and error tests in `yasc_errors.c` style for each check above.
