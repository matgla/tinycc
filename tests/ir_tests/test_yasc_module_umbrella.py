"""Umbrella modules and C headers that import.

- `import M;` inside the export block re-exports M: an importer of the
  umbrella finds M's exports as the umbrella's (`import U *;` plainly,
  `import U;` as U.x). `export import M;` is an error that says so.
- A module's C header (-fmodule-header=) says `#pragma yasc import NAME` under
  `#ifdef __YASC__` and the plain declarations otherwise: yasc code that
  #includes it gets the module (its qualifiers), C gets C.
- -Wimplicit-module-import (off by default) names an #include of the main file
  that imported a module the file does not import itself.
- A part of an umbrella that imports the umbrella (or #includes its header) is
  a cycle, said as such.

docs/yasc/modules.md, "Umbrella modules".
"""

import shutil
import subprocess

import pytest

from cross_includes import INCLUDE_FLAGS, ROOT

TCC = ROOT / "armv8m-tcc"
GCC = shutil.which("gcc")

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

ALLOC = "module lib.alloc export public {\n  char *?owned lib_alloc(int n);\n  void lib_free(drop char *?owned p);\n}\n\n"
TMP = "module lib.tmp export public {\n  int lib_tmp(int x);\n}\n\nint lib_tmp(int x) { return x + 1; }\n"
UMBRELLA = """module lib;
#pragma yasc c_header begin
#define LIB_MAX 42
#pragma yasc c_header end
export public {
  import lib.alloc;
  import lib.tmp *;
  int lib_own(void);
}

int lib_own(void) { return LIB_MAX + lib_tmp(0); }
"""


def _cc(tmp_path, name, body, *flags, ext=".yc"):
    src = tmp_path / (name + ext)
    src.write_text(body)
    return subprocess.run(
        [str(TCC), *INCLUDE_FLAGS, "-Wno-missing-prototypes", f"-fmodule-dir={tmp_path / 'ifc'}",
         f"-I{tmp_path / 'inc'}", *flags, "-c", str(src), "-o", str(tmp_path / (name + ".o"))],
        capture_output=True,
        text=True,
    )


def _ok(proc):
    assert proc.returncode == 0, proc.stderr
    return proc


def _error(proc):
    assert proc.returncode != 0, "expected a compile error"
    lines = [line.split("error: ", 1)[1] for line in proc.stderr.splitlines() if "error: " in line]
    assert lines, proc.stderr
    return lines[0]


def _lib(tmp_path):
    hdr = f"-fmodule-header={tmp_path / 'inc'}"
    _ok(_cc(tmp_path, "alloc", ALLOC, hdr))
    _ok(_cc(tmp_path, "tmp", TMP, hdr))
    _ok(_cc(tmp_path, "lib", UMBRELLA, hdr))


def test_star_import_reaches_reexported_names(tmp_path):
    _lib(tmp_path)
    proc = _cc(tmp_path, "u", "import lib *;\nint f(void) { char *?owned p = lib_alloc(lib_tmp(1)); "
               "lib_free(move(p)); return lib_own(); }\n")
    assert proc.returncode == 0 and not proc.stderr, proc.stderr


def test_alias_import_reaches_reexported_names(tmp_path):
    _lib(tmp_path)
    _ok(_cc(tmp_path, "u", "import lib;\nint f(void) { return lib.lib_tmp(2) + lib.lib_own(); }\n"))
    _ok(_cc(tmp_path, "v", "import lib as l;\nint f(void) { return l.lib_tmp(2); }\n"))
    assert "module 'lib' has no export 'nope'" in _error(
        _cc(tmp_path, "w", "import lib;\nint f(void) { return lib.nope(2); }\n"))


def test_reexport_is_transitive(tmp_path):
    _lib(tmp_path)
    _ok(_cc(tmp_path, "top", "module top;\nexport public {\n  import lib;\n}\n"))
    _ok(_cc(tmp_path, "u", "import top *;\nint f(void) { return lib_tmp(1) + lib_own(); }\n"))


def test_plain_import_still_hides_the_dependency(tmp_path):
    _lib(tmp_path)
    _ok(_cc(tmp_path, "mid", "module mid;\nimport lib.tmp;\nexport public {\n  int mid_f(void);\n}\n\nint mid_f(void) { return lib.tmp.lib_tmp(0); }\n"))
    msg = _error(_cc(tmp_path, "u", "import mid *;\nint f(void) { return lib_tmp(1); }\n"))
    assert "does not import it" in msg


def test_interface_marks_reexports(tmp_path):
    from test_yasc_modules import _load_ymi

    _lib(tmp_path)
    d = _load_ymi(tmp_path / "ifc" / "lib.ymi")
    assert d["version"] == 10
    assert d["imports"] == ["+lib.alloc", "+lib.tmp"]


def test_header_imports_for_yasc_and_declares_for_c(tmp_path):
    _lib(tmp_path)
    text = (tmp_path / "inc" / "lib.h").read_text()
    # the parts (lib.x) are in the umbrella's header itself: no header of theirs
    assert ("#define LIB_MAX 42\n#endif\n\n#ifdef __YASC__\n#pragma yasc import lib\n#else\n"
            "char * lib_alloc(int n);\nvoid lib_free(char * p);\nint lib_tmp(int x);\nint lib_own(void);\n"
            "#endif\n") in text
    assert "#include <lib/" not in text
    part = (tmp_path / "inc" / "lib" / "alloc.h").read_text()
    assert "#ifdef __YASC__\n#pragma yasc import lib.alloc\n#else\nchar * lib_alloc(int n);\n" in part


def test_include_in_yasc_is_the_import(tmp_path):
    _lib(tmp_path)
    body = "#include <lib.h>\nint f(void) { char *?owned p = lib_alloc(LIB_MAX); lib_free(move(p)); return lib_tmp(1); }\n"
    proc = _cc(tmp_path, "u", body)
    assert proc.returncode == 0 and not proc.stderr, proc.stderr
    # the qualifiers came with it: the owned result must be freed
    leak = "#include <lib.h>\nint f(void) { char *?owned p = lib_alloc(1); return p != nullptr; }\n"
    assert "'p' leaks" in _error(_cc(tmp_path, "l", leak))


def test_include_in_c_is_c(tmp_path):
    _lib(tmp_path)
    body = "#include <lib.h>\nint f(void) { char *p = lib_alloc(LIB_MAX); return p != 0 && lib_tmp(1); }\n"
    proc = _cc(tmp_path, "c", body, "-ccompat", ext=".c")
    assert proc.returncode == 0 and not proc.stderr, proc.stderr


@pytest.mark.skipif(GCC is None, reason="needs gcc")
def test_gcc_reads_the_headers(tmp_path):
    _lib(tmp_path)
    use = tmp_path / "use.c"
    use.write_text("#include <lib.h>\nint main(void) { return lib_tmp(LIB_MAX) + lib_own() + !lib_alloc(1); }\n")
    out = subprocess.run([GCC, "-Wall", "-Wextra", "-pedantic", "-std=c99", f"-I{tmp_path / 'inc'}", "-c", str(use),
                          "-o", str(tmp_path / "use.o")], capture_output=True, text=True)
    assert out.returncode == 0 and not out.stderr, out.stderr


def test_preprocess_keeps_the_pragma(tmp_path):
    _lib(tmp_path)
    src = tmp_path / "u.yc"
    src.write_text("#include <lib.h>\nint f(void) { return lib_tmp(1); }\n")
    out = subprocess.run([str(TCC), *INCLUDE_FLAGS, f"-I{tmp_path / 'inc'}", "-E", str(src)], capture_output=True,
                         text=True)
    assert out.returncode == 0, out.stderr
    assert "#pragma yasc import lib\n" in out.stdout
    # and the output compiles to the same import
    pre = tmp_path / "pre.yc"
    pre.write_text(out.stdout)
    _ok(subprocess.run([str(TCC), *INCLUDE_FLAGS, f"-fmodule-dir={tmp_path / 'ifc'}", "-c", str(pre), "-o",
                        str(tmp_path / "pre.o")], capture_output=True, text=True))


def test_module_deps_lists_header_imports(tmp_path):
    _lib(tmp_path)
    src = tmp_path / "u.yc"
    src.write_text("#include <lib.h>\nimport lib.tmp;\n")
    out = subprocess.run([str(TCC), *INCLUDE_FLAGS, f"-I{tmp_path / 'inc'}", "-fmodule-deps", str(src)],
                         capture_output=True, text=True)
    assert out.returncode == 0, out.stderr
    assert out.stdout.split("\n") == ["header-import lib", "import lib.tmp", ""], out.stdout


def test_module_deps_lists_export_block_imports(tmp_path):
    # the imports inside the export block are re-exports, and imports for the
    # build: after a struct, an inline body and a declaration of the block too;
    # a struct member or local named like a module stays out
    src = tmp_path / "u.yc"
    src.write_text("module u;\nimport a;\nexport public {\n  import b;\n"
                   "  struct s { int import_; };\n  import c *;\n"
                   "  static inline int f(void) { return 0; }\n  import d.e;\n"
                   "  int g(void);\n  import f as x;\n}\nimport g;\nint g(void) { return 0; }\n")
    out = subprocess.run([str(TCC), *INCLUDE_FLAGS, "-fmodule-deps", str(src)], capture_output=True, text=True)
    assert out.returncode == 0, out.stderr
    assert out.stdout.split("\n") == ["module u", "import a", "import b", "import c", "import d.e", "import f",
                                       "import g", ""], out.stdout


def test_module_deps_lists_module_export_block_imports(tmp_path):
    src = tmp_path / "v.yc"
    src.write_text("module v export public {\n  import a;\n  int h(void);\n}\nint h(void) { return 0; }\n")
    out = subprocess.run([str(TCC), *INCLUDE_FLAGS, "-fmodule-deps", str(src)], capture_output=True, text=True)
    assert out.returncode == 0, out.stderr
    assert out.stdout.split("\n") == ["module v", "import a", ""], out.stdout


def test_reexport_in_module_export_block(tmp_path):
    # `module NAME export { import M; ... }` re-exports as the separate block does
    _lib(tmp_path)
    _ok(_cc(tmp_path, "top", "module top export public {\n  import lib.tmp *;\n  int top_f(void);\n}\n"
                             "int top_f(void) { return lib_tmp(0); }\n"))
    _ok(_cc(tmp_path, "u", "import top *;\nint f(void) { return lib_tmp(1) + top_f(); }\n"))


def test_import_above_and_below_the_block_is_not_reexported(tmp_path):
    _lib(tmp_path)
    _ok(_cc(tmp_path, "mid", "module mid;\nimport lib.alloc;\nexport public {\n  int mid_f(void);\n}\n"
                             "import lib.tmp *;\nint mid_f(void) { return lib_tmp(0); }\n"))
    # above the block: loaded for mid's importers, not named there
    assert "does not import it" in _error(_cc(tmp_path, "u", "import mid *;\nvoid f(void) { lib_free(lib_alloc(1)); }\n"))
    # below it: the bodies' own, not in the interface at all
    assert "implicit declaration of function 'lib_tmp'" in _error(
        _cc(tmp_path, "w", "import mid *;\nint f(void) { return lib_tmp(1); }\n"))


def test_warning_is_off_by_default(tmp_path):
    _lib(tmp_path)
    proc = _cc(tmp_path, "u", "#include <lib.h>\nint f(void) { return lib_tmp(1); }\n")
    assert proc.returncode == 0 and not proc.stderr, proc.stderr


def test_warning_names_the_include_line(tmp_path):
    _lib(tmp_path)
    body = "/* lib.h on line 2 */\n#include <lib.h>\nint f(void) { return lib_tmp(1); }\n"
    proc = _cc(tmp_path, "u", body, "-Wimplicit-module-import")
    assert proc.returncode == 0, proc.stderr
    warnings = [line for line in proc.stderr.splitlines() if "warning:" in line]
    # one, for what the file wrote: not for lib.h's own parts
    assert len(warnings) == 1, proc.stderr
    assert "u.yc:2: warning: #include of '" in warnings[0]
    assert "lib.h' imports module lib: write 'import lib *;'" in warnings[0]


@pytest.mark.parametrize("body", [
    "import lib *;\n#include <lib.h>\nint f(void) { return LIB_MAX; }\n",
    "#include <lib.h>\nimport lib *;\nint f(void) { return LIB_MAX; }\n",
    "#include <lib.h>\nimport lib;\nint f(void) { return lib.lib_tmp(LIB_MAX); }\n",
])
def test_explicit_import_silences_the_warning(tmp_path, body):
    _lib(tmp_path)
    proc = _cc(tmp_path, "u", body, "-Wimplicit-module-import")
    assert proc.returncode == 0 and not proc.stderr, proc.stderr


@pytest.mark.parametrize("line,message", [
    ("#pragma yasc import\n", "'#pragma yasc import' takes a module name"),
    ("#pragma yasc import lib extra\n", "'#pragma yasc import lib' takes nothing after the module name"),
])
def test_pragma_errors(tmp_path, line, message):
    _lib(tmp_path)
    assert _error(_cc(tmp_path, "u", line)) == message


def test_pragma_in_regular_c_is_an_error(tmp_path):
    _lib(tmp_path)
    msg = _error(_cc(tmp_path, "c", "#pragma yasc import lib\nint x;\n", "-ccompat", ext=".c"))
    assert msg == "'#pragma yasc import lib' in regular C: only yasc code imports a module"


def test_part_including_its_umbrella_is_a_cycle(tmp_path):
    _lib(tmp_path)
    # lib.alloc again, now #including the umbrella's header (which imports
    # lib, which re-exports lib.alloc)
    msg = _error(_cc(tmp_path, "alloc", ALLOC.replace("module lib.alloc export public {\n", "module lib.alloc;\n#include <lib.h>\nexport public {\n")))
    assert msg.startswith("module 'lib' re-exports 'lib.alloc', the module being compiled: a part of an umbrella "
                          "cannot import it (its C header '")
    assert msg.endswith("lib.h' was #included, which imports it); import the modules it needs instead")
    # through an import of the umbrella
    msg = _error(_cc(tmp_path, "alloc2", "module lib.alloc;\nimport lib;\n"))
    assert msg == ("module 'lib' re-exports 'lib.alloc', the module being compiled: a part of an umbrella "
                   "cannot import it; import the modules it needs instead")


def test_part_before_its_umbrella_says_cycle(tmp_path):
    # no lib.ymi yet: the part's name says what it is
    msg = _error(_cc(tmp_path, "alloc", "module lib.alloc;\nimport lib;\n"))
    assert msg == ("module 'lib' not found: if it re-exports 'lib.alloc', the module being compiled, a part of an "
                   "umbrella cannot import it; import the modules it needs instead")


def test_module_including_its_own_header(tmp_path):
    _lib(tmp_path)
    msg = _error(_cc(tmp_path, "tmp", TMP.replace("module lib.tmp export public {\n", "module lib.tmp;\n#include <lib/tmp.h>\nexport public {\n")))
    assert msg.startswith("module 'lib.tmp' imports itself: '")
    assert msg.endswith("tmp.h' is its own C header, which a module does not #include")


def test_header_above_the_module_declaration(tmp_path):
    _lib(tmp_path)
    msg = _error(_cc(tmp_path, "tmp", "#include <lib.h>\n" + TMP))
    assert msg == ("module 'lib.tmp' was imported above its 'module' declaration (by a C header #included before "
                   "it): put 'module lib.tmp;' first")


# --- re-export by a name list -----------------------------------------------
# `import U.part: x, y;` in an export block re-exports only those names: the
# umbrella's importers see them, its C header declares them, and a listed
# declaration that names an unlisted one of the part is an error.

PART = """module sel.math;
export public {
  typedef struct { int q; int r; } pair_t;
  pair_t split(int a, int b);
  int twice(int a);
  int hidden(int a);
}
export private {
  int internal(int a);
}
pair_t split(int a, int b) { pair_t p = {.q = a / b, .r = a % b}; return p; }
int twice(int a) { return 2 * a; }
int hidden(int a) { return a; }
int internal(int a) { return a; }
"""


def _sel(tmp_path, names):
    hdr = f"-fmodule-header={tmp_path / 'inc'}"
    _ok(_cc(tmp_path, "math", PART, hdr))
    return _cc(tmp_path, "sel", "module sel;\nexport public {\n  import sel.math: %s;\n}\n" % names, hdr)


def test_name_list_reexports_only_those(tmp_path):
    _ok(_sel(tmp_path, "pair_t, split, twice"))
    _ok(_cc(tmp_path, "u", "import sel *;\nint f(void) { pair_t p = split(7, 2); return twice(p.q); }\n"))
    assert "'hidden' undeclared" in _error(_cc(tmp_path, "v", "import sel *;\nint f(void) { return hidden(1); }\n"))
    assert "module 'sel' has no export 'hidden'" in _error(
        _cc(tmp_path, "w", "import sel;\nint f(void) { return sel.hidden(1); }\n"))


def test_name_list_header_declares_only_those(tmp_path):
    _ok(_sel(tmp_path, "pair_t, split, twice"))
    text = (tmp_path / "inc" / "sel.h").read_text()
    assert "pair_t split(int a, int b);\nint twice(int a);\n#endif" in text
    assert "hidden" not in text and "internal" not in text


def test_name_list_needs_what_a_listed_declaration_uses(tmp_path):
    assert "re-exports 'split' of 'sel.math', whose declaration uses 'pair_t': list it too" in _error(
        _sel(tmp_path, "split"))


@pytest.mark.parametrize("mode", [[], ["-fmodule-interface"]])
def test_name_list_needs_error_names_the_import_line_only(tmp_path, mode):
    # the header is written after the export block is read: the error names
    # the name list's own line, and nothing else fails because of it (with
    # -fmodule-interface the bodies are not read: no 'twice' undeclared)
    hdr = f"-fmodule-header={tmp_path / 'inc'}"
    _ok(_cc(tmp_path, "math", PART, hdr))
    proc = _cc(tmp_path, "sel", "module sel;\nexport public {\n  import sel.math: split;\n\n  int keep(int a);\n}\n\n"
               "import sel.math: twice;\n\nint keep(int a) { return twice(a); }\n", hdr, *mode)
    errors = [line for line in proc.stderr.splitlines() if "error: " in line]
    assert proc.returncode != 0
    assert len(errors) == 1, proc.stderr
    assert "sel.yc:3: error: -fmodule-header: the name list re-exports 'split' of 'sel.math'" in errors[0]


def test_name_list_names_must_exist(tmp_path):
    assert "module 'sel.math' has no export 'nope'" in _error(_sel(tmp_path, "twice, nope"))


PART_CX = """module sel.lim;
export public {
  /* lim_get() */
  constexpr int LIM_MAX = 9;
  constexpr int LIM_LEN = 4;
  constexpr int LIM_OTHER = 7;
  int lim_get(void);
  int lim_fill(char b[LIM_LEN]);
  int lim_other(void);
}
int lim_get(void) { return LIM_MAX; }
int lim_fill(char b[LIM_LEN]) { return b[0]; }
int lim_other(void) { return LIM_OTHER; }
"""


def test_name_list_takes_only_the_listed_constants(tmp_path):
    # a name list is the whole of what comes, constants included: in the C
    # header and to yasc importers (<langinfo.h> takes locale_t of <locale.h>,
    # not its LC_* constants)
    hdr = f"-fmodule-header={tmp_path / 'inc'}"
    _ok(_cc(tmp_path, "lim", PART_CX, hdr))
    _ok(_cc(tmp_path, "sel", "module sel;\nexport public {\n  import sel.lim: lim_get;\n}\n", hdr))
    text = (tmp_path / "inc" / "sel.h").read_text()
    assert "LIM_" not in text, text
    assert "module 'sel' has no export 'LIM_MAX'" in _error(
        _cc(tmp_path, "a", "import sel: LIM_MAX;\nint f(void) { return LIM_MAX; }\n"))
    assert "module 'sel' has no export 'LIM_MAX'" in _error(
        _cc(tmp_path, "b", "import sel;\nint f(void) { return sel.LIM_MAX; }\n"))
    # (a constant is a macro to whoever loads its module: the plain LIM_MAX
    # stays readable, as for any import -- docs "Constants")
    assert "module 'sel' has no export 'lim_other'" in _error(
        _cc(tmp_path, "d", "import sel;\nint f(void) { return sel.lim_other(); }\n"))


def test_name_list_takes_a_listed_constant(tmp_path):
    hdr = f"-fmodule-header={tmp_path / 'inc'}"
    _ok(_cc(tmp_path, "lim", PART_CX, hdr))
    _ok(_cc(tmp_path, "sel", "module sel;\nexport public {\n  import sel.lim: LIM_MAX, lim_get;\n}\n", hdr))
    text = (tmp_path / "inc" / "sel.h").read_text()
    assert "#define LIM_MAX 9" in text and "LIM_LEN" not in text and "LIM_OTHER" not in text, text
    _ok(_cc(tmp_path, "a", "import sel: LIM_MAX, lim_get;\nint f(void) { return LIM_MAX + lim_get(); }\n"))
    _ok(_cc(tmp_path, "b", "import sel;\nint f(void) { return sel.LIM_MAX + sel.lim_get(); }\n"))
    _ok(_cc(tmp_path, "c", "import sel *;\nint f(void) { return LIM_MAX + lim_get(); }\n"))
    _ok(_cc(tmp_path, "e", '#include "sel.h"\nint f(void) { return LIM_MAX + lim_get(); }\n', ext=".c"))


def test_name_list_c_header_takes_the_constants_a_declaration_uses(tmp_path):
    # C needs LIM_LEN to read lim_fill's parameter; yasc importers do not
    # name it, so they get only what is listed
    hdr = f"-fmodule-header={tmp_path / 'inc'}"
    _ok(_cc(tmp_path, "lim", PART_CX, hdr))
    _ok(_cc(tmp_path, "sel", "module sel;\nexport public {\n  import sel.lim: lim_fill;\n}\n", hdr))
    text = (tmp_path / "inc" / "sel.h").read_text()
    if "LIM_LEN" in text.split("#ifdef __YASC__")[1]:
        assert "#define LIM_LEN 4" in text, text
    assert "LIM_MAX" not in text and "LIM_OTHER" not in text, text
    _ok(_cc(tmp_path, "e", '#include "sel.h"\nint f(char *b) { return lim_fill(b); }\n', ext=".c"))
    if GCC:
        r = subprocess.run([GCC, "-std=c11", "-Wall", "-Werror", "-fsyntax-only", f"-I{tmp_path / 'inc'}",
                            str(tmp_path / "e.c")], capture_output=True, text=True)
        assert r.returncode == 0, r.stderr
    assert "module 'sel' has no export 'LIM_LEN'" in _error(
        _cc(tmp_path, "a", "import sel;\nint f(void) { return sel.LIM_LEN; }\n"))


PART_BLOCKS = """module blk;
#pragma yasc c_header begin
#define BLK_MACRO 1
#pragma yasc c_header end
export public {
  constexpr int BLK_N = 4;
  typedef int x_t;
  typedef long w_t;
  constexpr if (defined(__STDC_VERSION__)) {
    typedef int y_t;
    typedef unsigned z_t;
    typedef z_t zz_t;
  } else {
    typedef long y_t;
    typedef unsigned long z_t;
    typedef z_t zz_t;
  }
  constexpr if (defined(__BLK_NEVER__)) {
    typedef int never_t;
  }
  zz_t blk_get(x_t a);
}
zz_t blk_get(x_t a) { return a + BLK_N; }
"""


def test_name_list_takes_only_the_listed_c_header_text(tmp_path):
    # `import M: x;`: M's c_header blocks and the typedefs of its `constexpr
    # if` arms and its constants come only when listed or used by what is
    hdr = f"-fmodule-header={tmp_path / 'inc'}"
    _ok(_cc(tmp_path, "blk", PART_BLOCKS, hdr))
    _ok(_cc(tmp_path, "top", "module top;\nexport public {\n  import blk: x_t, blk_get;\n  x_t own(void);\n}\n"
            "x_t own(void) { return 0; }\n", hdr))
    text = (tmp_path / "inc" / "top.h").read_text()
    assert "BLK_MACRO" not in text, text
    assert "y_t" not in text and "never_t" not in text and "w_t" not in text, text
    assert "BLK_N" not in text, text
    # blk_get's zz_t, and the z_t zz_t is, in each arm
    assert "typedef unsigned z_t;\ntypedef z_t zz_t;" in text, text
    assert "typedef unsigned long z_t;\ntypedef z_t zz_t;" in text, text
    assert "zz_t blk_get(x_t a);" in text and "x_t own(void);" in text, text
    _ok(_cc(tmp_path, "c", '#include "top.h"\nunsigned f(void) { return blk_get(own()); }\n', ext=".c"))
    if GCC:
        r = subprocess.run([GCC, "-std=c11", "-Wall", "-Werror", "-fsyntax-only", f"-I{tmp_path / 'inc'}",
                            str(tmp_path / "c.c")], capture_output=True, text=True)
        assert r.returncode == 0, r.stderr
    # the whole module still brings it all: its header
    _ok(_cc(tmp_path, "all", "module all;\nexport public {\n  import blk *;\n}\n", hdr))
    assert "#include <blk.h>" in (tmp_path / "inc" / "all.h").read_text()


def test_name_list_takes_a_listed_arm_typedef(tmp_path):
    # a listed typedef of a `constexpr if`: its arms, nothing else of them
    hdr = f"-fmodule-header={tmp_path / 'inc'}"
    _ok(_cc(tmp_path, "blk", PART_BLOCKS, hdr))
    _ok(_cc(tmp_path, "top", "module top;\nexport public {\n  import blk: y_t;\n}\n", hdr))
    text = (tmp_path / "inc" / "top.h").read_text()
    assert "typedef int y_t;" in text and "typedef long y_t;" in text, text
    assert "z_t" not in text and "BLK_MACRO" not in text and "never_t" not in text, text


def test_name_list_of_another_module_header_declares_only_those(tmp_path):
    # unistd re-exports close/write of syscalls: not a part, but its header
    # still holds only the listed declarations, not #include <syscalls.h>
    hdr = f"-fmodule-header={tmp_path / 'inc'}"
    _ok(_cc(tmp_path, "low", PART.replace("module sel.math;", "module low;"), hdr))
    _ok(_cc(tmp_path, "top", "module top;\nexport public {\n  import low: pair_t, split;\n  int own(int a);\n}\n"
            "int own(int a) { return a; }\n", hdr))
    text = (tmp_path / "inc" / "top.h").read_text()
    assert "pair_t split(int a, int b);\nint own(int a);\n#endif" in text
    assert "#include <low.h>" not in text and "twice" not in text and "hidden" not in text
    _ok(_cc(tmp_path, "c", '#include "top.h"\nint f(void) { pair_t p = split(7, 2); return own(p.q); }\n',
            ext=".c"))


UPART = "module u.p;\nexport public {\n  typedef struct { int x; } st;\n  int f(st *s);\n}\nint f(st *s) { return s->x; }\n"


def test_name_list_of_an_umbrella_takes_the_names_from_its_parts(tmp_path):
    # `import u: st;` where u re-exports st from its part u.p: a guarded copy
    # of st, not #include <u/p.h> (and f with it)
    hdr = f"-fmodule-header={tmp_path / 'inc'}"
    _ok(_cc(tmp_path, "p", UPART, hdr))
    _ok(_cc(tmp_path, "u", "module u;\nexport public {\n  import u.p: st, f;\n}\n", hdr))
    _ok(_cc(tmp_path, "v", "module v;\nexport public {\n  import u: st;\n  int g(st *s);\n}\n"
            "int g(st *s) { return s->x; }\n", hdr))
    text = (tmp_path / "inc" / "v.h").read_text()
    assert "#ifndef __yasc_def_u_p_st\n" in text and "int x;" in text, text
    assert "#include" not in text and "f(" not in text, text
    # v.h and u.h together: st is defined once
    _ok(_cc(tmp_path, "c", '#include "v.h"\n#include "u.h"\nint h(st *s) { return g(s) + f(s); }\n', ext=".c"))
    # the umbrella's own header still holds both
    utext = (tmp_path / "inc" / "u.h").read_text()
    assert "int f(" in utext and "int x;" in utext, utext


def test_name_list_in_a_parts_export_block_takes_only_those(tmp_path):
    # part w.str re-exports st of another module by a name list: w.h holds
    # a guarded copy of st, not #include <u/p.h> (and f with it)
    hdr = f"-fmodule-header={tmp_path / 'inc'}"
    _ok(_cc(tmp_path, "p", UPART, hdr))
    _ok(_cc(tmp_path, "wstr", "module w.str;\nexport public {\n  import u.p: st;\n  int g(st *s);\n}\n"
            "int g(st *s) { return s->x; }\n", hdr))
    _ok(_cc(tmp_path, "w", "module w;\nexport public {\n  import w.str *;\n}\n", hdr))
    text = (tmp_path / "inc" / "w.h").read_text()
    assert "#ifndef __yasc_def_u_p_st\n" in text and "int g(" in text, text
    assert "#include <u" not in text and "f(" not in text, text
    _ok(_cc(tmp_path, "c", '#include "w.h"\n#include "u/p.h"\nint h(st *s) { return g(s) + f(s); }\n', ext=".c"))


def test_whole_reexport_keeps_a_parts_private_block_out(tmp_path):
    hdr = f"-fmodule-header={tmp_path / 'inc'}"
    _ok(_cc(tmp_path, "math", PART, hdr))
    _ok(_cc(tmp_path, "sel", "module sel;\nexport public {\n  import sel.math *;\n}\n", hdr))
    text = (tmp_path / "inc" / "sel.h").read_text()
    assert "int hidden(int a);" in text and "internal" not in text


def test_interface_records_the_name_list(tmp_path):
    from test_yasc_modules import _load_ymi

    _ok(_sel(tmp_path, "pair_t, split, twice"))
    d = _load_ymi(tmp_path / "ifc" / "sel.ymi")
    assert d["reexport_lists"] == [("sel.math", "pair_t,split,twice")]


# --- copyright notices in C headers -----------------------------------------
# The comments above a module's first code that say "Copyright" go to the top
# of its C header; an umbrella's header carries its parts' notices too, each
# once.

NOTICED = """// Copyright (C) 2010 Someone Else
// Please check the README for copying conditions.

// What this part does: not a notice.

module note.part;
export public {
  int note_f(int a);
}
int note_f(int a) { return a; }
"""


def test_header_carries_the_copyright_notice(tmp_path):
    hdr = f"-fmodule-header={tmp_path / 'inc'}"
    _ok(_cc(tmp_path, "part", NOTICED, hdr))
    text = (tmp_path / "inc" / "note" / "part.h").read_text()
    assert text.startswith("// Copyright (C) 2010 Someone Else\n// Please check the README for copying conditions.\n")
    assert "not a notice" not in text


def test_umbrella_header_carries_its_parts_notices(tmp_path):
    hdr = f"-fmodule-header={tmp_path / 'inc'}"
    _ok(_cc(tmp_path, "part", NOTICED, hdr))
    _ok(_cc(tmp_path, "note", "/* Copyright (C) 2026 Umbrella Author */\nmodule note;\nexport public {\n"
            "  import note.part: note_f;\n}\n", hdr))
    text = (tmp_path / "inc" / "note.h").read_text()
    assert text.startswith("/* Copyright (C) 2026 Umbrella Author */\n")
    assert "/* note.part: */\n// Copyright (C) 2010 Someone Else\n" in text
    assert text.count("Someone Else") == 1


def test_no_notice_no_comment(tmp_path):
    hdr = f"-fmodule-header={tmp_path / 'inc'}"
    _ok(_cc(tmp_path, "plain", "module plain;\nexport public {\n  int p(void);\n}\nint p(void) { return 0; }\n", hdr))
    assert (tmp_path / "inc" / "plain.h").read_text().startswith("/* C header of yasc module plain")


def test_name_list_picks_functions_with_yasc_words(tmp_path):
    """`*?owned(free) grab(...)`: the function is grab, not the `owned` before
    its own (...)."""
    hdr = f"-fmodule-header={tmp_path / 'inc'}"
    part = ("module own.mem;\n#include <stddef.h>\nexport public {\n  void drop_it(drop void *?owned p);\n"
            "  void *?owned(drop_it) grab(size_t n);\n  char *borrows(s) first(char *s);\n}\n"
            "void drop_it(drop void *?owned p) { unsafe_suppress(leak, p); }\n"
            "void *?owned(drop_it) grab(size_t n) { unused(n); return nullptr; }\n"
            "char *borrows(s) first(char *s) { return s; }\n")
    _ok(_cc(tmp_path, "mem", part, hdr))
    _ok(_cc(tmp_path, "own", "module own;\nexport public {\n  import own.mem: drop_it, grab, first;\n}\n", hdr))
    text = (tmp_path / "inc" / "own.h").read_text()
    for decl in ("void drop_it(void * p);", "void * grab(size_t n);", "char * first(char const * s) __attribute__((__nonnull__(1)));"):
        assert decl in text, text


def test_interface_keeps_an_include_that_imports(tmp_path):
    """A module #includes another module's C header and its exports use the
    names that brought (in yasc and in a C section): its importers need that
    #include too.  The names came from the header's import, not from its text,
    and the interface used to drop it."""
    hdr = f"-fmodule-header={tmp_path / 'inc'}"
    _ok(_cc(tmp_path, "ty", "module ty;\nexport public {\n  typedef long pos_t;\n"
            "  typedef struct set { int a; } set_t;\n}\n", hdr))
    _ok(_cc(tmp_path, "a", "module a;\n#include <ty.h>\nexport public {\n#pragma tcc c_begin\n"
            "  int get(pos_t *p);\n#pragma tcc c_end\n  int get2(set_t *p);\n}\n"
            "int get2(set_t *p) { return p->a; }\n", hdr))
    _ok(_cc(tmp_path, "b", "import a *;\nint f(void) { return 0; }\n"))


def test_keyword_as_module_name_part(tmp_path):
    """`module net.if;`: <net/if.h> is a POSIX header, and `if` a keyword.  A
    part after the first may be a keyword: its file is net/if.ymi, its C header
    net/if.h, and `import net.if;` and the header's `#pragma yasc import` find it."""
    hdr = f"-fmodule-header={tmp_path / 'inc'}"
    (tmp_path / "net").mkdir()
    src = tmp_path / "net" / "if.yc"
    src.write_text("module net.if;\nexport public {\n  constexpr int IFNAMSIZ = 16;\n"
                   "  unsigned if_nametoindex(char *name);\n}\n"
                   "unsigned if_nametoindex(char *name) { return name[0] ? 1u : 0u; }\n")
    _ok(subprocess.run([str(TCC), *INCLUDE_FLAGS, f"-fmodule-dir={tmp_path / 'ifc'}", hdr,
                        "-c", str(src), "-o", str(tmp_path / "if.o")], capture_output=True, text=True))
    assert (tmp_path / "ifc" / "net" / "if.ymi").exists()
    header = (tmp_path / "inc" / "net" / "if.h").read_text()
    assert "#pragma yasc import net.if" in header
    _ok(_cc(tmp_path, "u", "import net.if *;\nunsigned f(void) { return if_nametoindex(\"x\") + IFNAMSIZ; }\n"))
    _ok(_cc(tmp_path, "h", "#include <net/if.h>\nunsigned f(void) { return if_nametoindex(\"x\") + IFNAMSIZ; }\n"))


PLACED = """module chk;
#pragma yasc c_header begin
#define CHK_BEFORE 1
#pragma yasc c_header end
#pragma yasc c_header begin after
#define chk_twice(x) chk_once(chk_once(x))
#pragma yasc c_header end
#pragma yasc c_header begin unguarded
#undef chk
#ifdef NDEBUG
#define chk(x) ((void)0)
#else
#define chk(x) chk_once(x)
#endif
#pragma yasc c_header end
export public {
  int chk_once(int x);
}
int chk_once(int x) { return x + CHK_BEFORE; }
"""


def test_c_header_blocks_after_and_unguarded(tmp_path):
    """`c_header begin after` goes after the declarations (a macro that renames
    one), `begin unguarded` after the include guard: every #include reads it,
    as <assert.h> asks with NDEBUG."""
    _ok(_cc(tmp_path, "chk", PLACED, f"-fmodule-header={tmp_path / 'inc'}"))
    h = (tmp_path / "inc" / "chk.h").read_text()
    decl, after, guard_end, ung = (h.index("int chk_once(int x);"), h.index("#define chk_twice"),
                                   h.rindex("#endif\n\n#undef chk"), h.index("#undef chk"))
    assert h.index("#define CHK_BEFORE") < decl < after < guard_end < ung, h
    # C: the second #include, with NDEBUG, redefines chk; the guard keeps the rest once
    src = tmp_path / "c.c"
    src.write_text("#include <chk.h>\nint a(void) { return chk(1) + chk_twice(1); }\n"
                   "#define NDEBUG\n#include <chk.h>\nvoid b(void) { chk(1); }\n")
    _ok(subprocess.run([str(TCC), *INCLUDE_FLAGS, "-ccompat", f"-I{tmp_path / 'inc'}", "-c", str(src),
                        "-o", str(tmp_path / "c.o")], capture_output=True, text=True))
    if GCC:
        _ok(subprocess.run([GCC, "-std=c99", "-Wall", "-Werror", "-pedantic", f"-I{tmp_path / 'inc'}",
                            "-fsyntax-only", str(src)], capture_output=True, text=True))
    # yasc importers replay every block
    _ok(_cc(tmp_path, "u", "#include <chk.h>\nint f(void) { return chk_twice(1); }\n"))


def test_c_header_begin_takes_after_or_unguarded(tmp_path):
    msg = _error(_cc(tmp_path, "bad", "module bad;\n#pragma yasc c_header begin later\n#define X 1\n"
                     "#pragma yasc c_header end\nexport public { int f(void); }\n"))
    assert "takes nothing, 'after' or 'unguarded'" in msg


TAG_USER = """module tuser;
export public {
  struct dent;                       /* only pointed at: the type is tdef's */
  typedef struct tctx { struct dent *?p; } tctx;
  int tget(struct dent *?p);
}
int tget(struct dent *?p) { return p != nullptr; }
"""
TAG_DEF = """module tdef;
export public {
  struct dent { int x; };
  int tuse(inout struct dent *p);
}
import tuser: tget, tctx;
int tuse(inout struct dent *p) { tctx c = {.p = p}; return tget(c.p) + p->x; }
"""


def _tag_modules(tmp_path):
    hdr = f"-fmodule-header={tmp_path / 'inc'}"
    _ok(_cc(tmp_path, "tuser", TAG_USER, hdr))
    _ok(_cc(tmp_path, "tdef", TAG_DEF, hdr))


@pytest.mark.parametrize("head", ["import tuser *;\nimport tdef *;\n", "import tdef *;\nimport tuser *;\n",
                                  "#include <tuser.h>\n#include <tdef.h>\n", "#include <tdef.h>\n#include <tuser.h>\n"])
def test_a_tag_one_module_only_declares_is_the_one_another_defines(tmp_path, head):
    """Modules are translation units of their own, so C 6.2.7 holds between
    them: `struct dent;` in one module and `struct dent { ... }` in another are
    one type -- the same tag, one of them never completed.  An importer of
    both finds the complete one by the plain tag."""
    _tag_modules(tmp_path)
    _ok(_cc(tmp_path, "u", head + "int f(void) { struct dent v = {.x = 1}; tctx c = {.p = &v};\n"
            "  return tget(c.p) + tuse(&v) + v.x; }\n"))


def test_two_complete_tags_of_one_name_stay_apart(tmp_path):
    hdr = f"-fmodule-header={tmp_path / 'inc'}"
    _ok(_cc(tmp_path, "ta", "module ta;\nexport public {\n  struct pt { int x; };\n  int fa(struct pt *p);\n}\n"
            "int fa(struct pt *p) { return p->x; }\n", hdr))
    _ok(_cc(tmp_path, "tb", "module tb;\nexport public {\n  struct pt { int x; };\n}\n", hdr))
    msg = _error(_cc(tmp_path, "u", "import ta;\nimport tb;\n"
                     "int f(struct tb.pt *p) { return ta.fa(p); }\n"))
    assert "incompatible" in msg or "pointer" in msg, msg


def test_a_declared_tag_beside_a_function_of_its_name(tmp_path):
    """sys.stat exports stat() and struct stat; a module that only points at
    struct stat exports the tag alone.  `import *` of both: stat is the
    function, struct stat the complete type."""
    hdr = f"-fmodule-header={tmp_path / 'inc'}"
    _ok(_cc(tmp_path, "st", "module st;\nexport public {\n  struct stat { int size; };\n"
            "  int stat(char *path, out struct stat *buf);\n}\n"
            "int stat(char *path, out struct stat *buf) { buf->size = path[0]; return 0; }\n", hdr))
    _ok(_cc(tmp_path, "sc", "module sc;\nexport public {\n  struct stat;\n"
            "  typedef struct sc_ctx { struct stat *?buf; } sc_ctx;\n}\n", hdr))
    for head in ("import sc *;\nimport st *;\n", "import st *;\nimport sc *;\n"):
        _ok(_cc(tmp_path, "u", head + "int f(void) { struct stat s = undefined; sc_ctx c = {.buf = &s};\n"
                "  return stat(\"x\", &s) + s.size + (c.buf != nullptr); }\n"))


def test_interface_loads_what_an_include_brought(tmp_path):
    """A module #includes <ty.h>, a module's C header, and names its types.  An
    importer whose include path finds another library's <ty.h> still gets the
    types (the interface lists ty as a name-only import), but not ty's
    c_header macros -- that other header may define them its own way.  An
    `import ty;` later in the unit gives the macros after all."""
    hdr = f"-fmodule-header={tmp_path / 'inc'}"
    _ok(_cc(tmp_path, "ty", "module ty;\n#pragma yasc c_header begin\n#define TY_MAX 100\n#pragma yasc c_header end\n"
            "export public {\n  typedef unsigned short ty_word;\n}\n", hdr))
    _ok(_cc(tmp_path, "uses", "module uses;\n#include <ty.h>\nexport public {\n  ty_word w_twice(ty_word w);\n}\n"
            "ty_word w_twice(ty_word w) { return cast<trunc(ty_word)>(w * 2); }\n", hdr))
    other = tmp_path / "other"
    other.mkdir()
    (other / "ty.h").write_text("#define TY_MAX 7\n")
    src = tmp_path / "u.yc"
    src.write_text("#include <ty.h>\nimport uses *;\n_Static_assert(TY_MAX == 7, \"the other header's\");\n"
                   "int f(void) { return w_twice(1); }\n")
    _ok(subprocess.run([str(TCC), *INCLUDE_FLAGS, "-Wno-missing-prototypes", f"-fmodule-dir={tmp_path / 'ifc'}",
                        f"-I{other}", "-c", str(src), "-o", str(tmp_path / "u.o")], capture_output=True, text=True))
    _ok(_cc(tmp_path, "v", "import uses *;\nimport ty *;\n_Static_assert(TY_MAX == 100, \"ty's own\");\n"
            "int g(void) { ty_word w = 3; return w_twice(w); }\n"))
    # the C header of `uses` includes <ty.h>, and no "~ty"
    h = (tmp_path / "inc" / "uses.h").read_text()
    assert "#include <ty.h>" in h and "~" not in h, h


# A name list that picks a struct of a module with its own C header copies the
# definition into the importer's header: C reads both headers, so each copy is
# guarded and the struct is defined once (<mqueue.h> + <time.h>: timespec).
TS = "module lib.ts;\nexport public {\n  struct ts {\n    long sec;\n  };\n  int ts_zero(struct ts *t);\n}\n" \
     "int ts_zero(struct ts *t) { return t->sec == 0; }\n"
TS_USER = "module q;\nexport public {\n  import lib.ts: ts;\n  int q_wait(struct ts *t);\n}\n" \
          "int q_wait(struct ts *t) { return t->sec > 0; }\n"
TS_C = "#include <lib/ts.h>\n#include <q.h>\n#include <lib/ts.h>\nint f(struct ts *t) { return ts_zero(t) + q_wait(t); }\n"


@pytest.mark.parametrize("order", ["ts_first", "q_first"])
def test_name_list_struct_copy_is_defined_once_in_c(tmp_path, order):
    hdr = f"-fmodule-header={tmp_path / 'inc'}"
    _ok(_cc(tmp_path, "ts", TS, hdr))
    _ok(_cc(tmp_path, "q", TS_USER, hdr))
    text = (tmp_path / "inc" / "q.h").read_text()
    assert "struct ts {" in text
    body = TS_C if order == "ts_first" else TS_C.replace("<lib/ts.h>\n#include <q.h>", "<q.h>\n#include <lib/ts.h>", 1)
    _ok(_cc(tmp_path, "user", body, "-ccompat", ext=".c"))
    if GCC:
        proc = subprocess.run([GCC, "-std=c17", "-fsyntax-only", f"-I{tmp_path / 'inc'}", "-x", "c", "-"],
                              input=body, capture_output=True, text=True)
        assert proc.returncode == 0, proc.stderr


# A constexpr function or word alias in a `constexpr if` has no C declaration
# of its own: it must not cost the module its pieces, or a name-list
# re-export of another name loses that declaration from the C header.
CIF_BASE = """module lib.cif;
export public {
  typedef unsigned int cif_word;
  constexpr if (__arm__) {
    %s
  } else {
    %s
  }
}
"""
CIF_USER = """module cifuser;
export public {
  import lib.cif: cif_word;
  typedef cif_word cif_buf[4];
}
"""


@pytest.mark.parametrize("arm", [
    ("constexpr int CIF_F(int c) { return c; }", "constexpr long CIF_F(long c) { return c; }"),
    ("alias cif_const = const;", "alias cif_const = volatile;"),
], ids=["constexpr_function", "word_alias"])
def test_name_list_after_constexpr_if_keeps_the_declaration(tmp_path, arm):
    hdr = f"-fmodule-header={tmp_path / 'inc'}"
    _ok(_cc(tmp_path, "cif", CIF_BASE % arm, hdr))
    _ok(_cc(tmp_path, "cifuser", CIF_USER, hdr))
    text = (tmp_path / "inc" / "cifuser.h").read_text()
    assert "typedef unsigned int cif_word;" in text, text
    body = "#include <cifuser.h>\ncif_buf b;\n"
    _ok(_cc(tmp_path, "user", body, "-ccompat", ext=".c"))


@pytest.mark.parametrize("how", ["#include <lib/word.h>", "import lib.word *;"], ids=["header", "star"])
def test_repeated_typedef_is_the_modules_own_export(tmp_path, how):
    # C lets a typedef be repeated; the module that repeats an imported one in
    # its export block exports it, so a name list finds it there
    hdr = f"-fmodule-header={tmp_path / 'inc'}"
    _ok(_cc(tmp_path, "word", "module lib.word;\nexport public {\n  typedef long lib_pos;\n}\n", hdr))
    word = tmp_path / "inc" / "lib" / "word.h"
    if not word.exists():
        word.parent.mkdir(parents=True, exist_ok=True)
        word.write_text("#pragma yasc import lib.word\n")
    block = f"export public {{\n{how}\n  typedef long lib_pos;\n}}\n"
    if how.startswith("import"):
        block = f"{how}\nexport public {{\n  typedef long lib_pos;\n}}\n"
    _ok(_cc(tmp_path, "file", "module lib.file;\n" + block, hdr))
    _ok(_cc(tmp_path, "top", "module libt;\nexport public {\n  import lib.file: lib_pos;\n}\n", hdr))
    _ok(_cc(tmp_path, "user", "import libt: lib_pos;\nlib_pos p;\n"))


FNPTR = """module lib.cb;
export public {
  typedef int (*lib_start)(inout void *?arg);
  typedef void (*?lib_dtor)(inout void *?val);
  typedef int lib_int;
  typedef lib_int (*lib_get)(void);
  int lib_run(lib_start start, lib_dtor dtor, lib_get get, lib_int n);
}

int lib_run(lib_start start, lib_dtor dtor, lib_get get, lib_int n) {
  unused(start, dtor, get);
  return n;
}
"""


def test_name_list_declares_function_pointer_typedefs(tmp_path):
    hdr = f"-fmodule-header={tmp_path / 'inc'}"
    _ok(_cc(tmp_path, "cb", FNPTR, hdr))
    _ok(_cc(tmp_path, "cbu", "module cbu;\nexport public {\n  import lib.cb: lib_start, lib_dtor, lib_int,\n"
            "                 lib_get, lib_run;\n}\n", hdr))
    text = (tmp_path / "inc" / "cbu.h").read_text()
    for name in ("lib_start", "lib_dtor", "lib_get"):
        assert f"* {name})" in text, text
    body = ("#include <cbu.h>\nlib_start s; lib_dtor d; lib_get g;\n"
            "int f(void) { return lib_run(s, d, g, 1); }\n")
    _ok(_cc(tmp_path, "user", body, "-ccompat", ext=".c"))


OPAQUE_USE = """static struct T g;
int f(ctx *c) {
  if (c->p != nullptr) {
    g = c->p[1];
    g.s += c->p->s + (int)sizeof(*c->p);
  }
  return (int)g.s;
}
"""


@pytest.mark.parametrize("head", [
    "import ts *;\nimport fs *;\n",
    "import fs *;\nimport ts *;\n",
    "import fs *;\nstruct T { long s; };\n",
    "struct T { long s; };\nimport fs *;\n",
])
def test_a_declared_only_tag_behind_a_pointer_is_completed(tmp_path, head):
    """C 6.2.7: fs only points at `struct T`; where the unit has the complete
    one, `p->s`, `p[1]` and `sizeof *p` through fs's pointer use it."""
    _ok(_cc(tmp_path, "ts", "module ts;\nexport public {\n  struct T { long s; };\n}\n"))
    _ok(_cc(tmp_path, "fs", "module fs;\nexport public {\n  struct T;\n"
            "  typedef struct ctx { const struct T *?p; } ctx;\n}\n"))
    _ok(_cc(tmp_path, "u", head + OPAQUE_USE.replace("(int)sizeof(*c->p)", "sizeof(*c->p)")
            .replace("return (int)g.s;", "return cast<as(int)>(g.s);")))


def test_two_complete_tags_do_not_complete_a_declared_one(tmp_path):
    _ok(_cc(tmp_path, "ta", "module ta;\nexport public {\n  struct T { long s; };\n}\n"))
    _ok(_cc(tmp_path, "tb", "module tb;\nexport public {\n  struct T { int s; };\n}\n"))
    _ok(_cc(tmp_path, "fs", "module fs;\nexport public {\n  struct T;\n"
            "  typedef struct ctx { const struct T *?p; } ctx;\n}\n"))
    msg = _error(_cc(tmp_path, "u", "import ta;\nimport tb;\nimport fs *;\n"
                     "long f(ctx *c) { return c->p != nullptr ? c->p->s : 0; }\n"))
    assert "dereferencing incomplete type" in msg


DEP = "module dep;\nexport public {\n  typedef int dep_t;\n  constexpr int DEPK = 1;\n}\n"
MID_LIST = ("module mid;\nexport public {\n  import dep: dep_t;\n  typedef unsigned int len_t;\n"
            "  struct s { dep_t d; };\n}\n")
MID_HIDDEN = ("module mid;\nimport dep;\nexport public {\n  typedef unsigned int len_t;\n"
              "  struct s { dep.dep_t d; };\n}\n")


@pytest.mark.parametrize("mid", [MID_LIST, MID_HIDDEN], ids=["listed", "hidden"])
def test_name_list_includes_only_the_headers_its_names_need(tmp_path, mid):
    # `import mid: len_t;`: nothing len_t needs comes from dep, so the header
    # leaves <dep.h> out (<arpa/inet.h> took five headers with socklen_t);
    # `import mid: s;` needs dep_t and keeps it
    hdr = f"-fmodule-header={tmp_path / 'inc'}"
    _ok(_cc(tmp_path, "dep", DEP, hdr))
    _ok(_cc(tmp_path, "mid", mid, hdr))
    _ok(_cc(tmp_path, "top", "module top;\nexport public {\n  import mid: len_t;\n}\n", hdr))
    text = (tmp_path / "inc" / "top.h").read_text()
    assert "#include <dep.h>" not in text and "dep_t" not in text, text
    assert "typedef unsigned int len_t;" in text, text
    # (tcc reads the header as yasc, `#pragma yasc import top`; C compilers
    # read the declarations: without dep's names)
    c = ('#include "top.h"\n#ifdef DEPK\n#error DEPK\n#endif\ntypedef long dep_t;\n'
         "len_t f(dep_t a) { return a; }\n")
    (tmp_path / "c.c").write_text(c)
    _ok(_cc(tmp_path, "c2", '#include "top.h"\nlen_t f(len_t a) { return a; }\n', ext=".c"))
    _ok(_cc(tmp_path, "both", "module both;\nexport public {\n  import mid: s;\n}\n", hdr))
    text = (tmp_path / "inc" / "both.h").read_text()
    assert "#include <dep.h>" in text or "typedef int dep_t;" in text, text
    c = '#include "both.h"\nint g(struct s *p) { return p->d; }\n'
    _ok(_cc(tmp_path, "d", c, ext=".c"))
    if GCC:
        for name in ("c", "d"):
            r = subprocess.run([GCC, "-std=c11", "-Wall", "-Werror", "-fsyntax-only", f"-I{tmp_path / 'inc'}",
                                str(tmp_path / f"{name}.c")], capture_output=True, text=True)
            assert r.returncode == 0, r.stderr
