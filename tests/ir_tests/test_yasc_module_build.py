"""yasc modules: the export section, interfaces built on demand, cycles.

docs/yasc_modules.md "The export section" and "Interfaces built on demand".
A module declares its exports at the top (`export { ... }`, or `module M export
{ ... }`); the interface is complete at the end of that section, so
-fmodule-interface reads no further, and an import below the section is the
bodies' own: it is not in the interface, and modules whose bodies import each
other build.  An import whose interface is missing or older than its source
(found next to the main file's module root, or in -fmodule-src=) has it built
first, in a fresh compiler state, and the compile runs again.
"""

import os
import shutil
import subprocess
import time
from pathlib import Path

import pytest

from cross_includes import INCLUDE_FLAGS

CURRENT_DIR = Path(__file__).parent
TCC = CURRENT_DIR.parent.parent / "armv8m-tcc"
NM = shutil.which("arm-none-eabi-nm")

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")


def _write(tmp_path, files):
    for name, text in files.items():
        p = tmp_path / name
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(text)


def _cc(tmp_path, src, *flags, obj=None, cwd=None):
    src = Path(src)
    obj = obj or (tmp_path / "out" / (src.stem + ".o"))
    Path(obj).parent.mkdir(parents=True, exist_ok=True)
    return subprocess.run(
        [str(TCC), *INCLUDE_FLAGS, "-Wno-missing-prototypes", "-c", *flags, str(src), "-o", str(obj)],
        capture_output=True, text=True, cwd=cwd,
    )


def _ok(proc):
    assert proc.returncode == 0 and not proc.stderr, proc.stderr
    return proc


def _error(proc):
    assert proc.returncode != 0, "expected a compile error"
    lines = [l for l in proc.stderr.splitlines() if "error:" in l]
    assert lines, proc.stderr
    return lines[0].split("error: ", 1)[1]


def _symbols(obj):
    out = subprocess.run([NM, str(obj)], capture_output=True, text=True, check=True).stdout
    return {l.split()[-1]: l.split()[-2] for l in out.splitlines() if l.strip()}


# ---------------------------------------------------------------------------
# the export section

GEOM = """\
module geom export public {
  typedef struct pt { int x, y; } pt_t;
  int dot(pt_t a, pt_t b);
  inline int sq(int v) { return v * v; }
}

int helper(int a) { return a; }
int dot(pt_t a, pt_t b) { return helper(a.x * b.x + a.y * b.y); }
"""


def test_block_definitions_below_stay_exported(tmp_path):
    _write(tmp_path, {"geom.yc": GEOM})
    _ok(_cc(tmp_path, tmp_path / "geom.yc", f"-fmodule-dir={tmp_path / 'ifc'}"))
    if NM:
        syms = _symbols(tmp_path / "out" / "geom.o")
        assert syms["dot"] == "T" and syms["sq"] == "T" and syms.get("helper", "t") == "t", syms


def test_interface_alone_is_the_same_file(tmp_path):
    """-fmodule-interface reads to the end of the export section and writes
    the bytes the whole compile writes; no object"""
    _write(tmp_path, {"geom.yc": GEOM})
    _ok(_cc(tmp_path, tmp_path / "geom.yc", f"-fmodule-dir={tmp_path / 'a'}", f"-fmodule-header={tmp_path / 'ha'}"))
    _ok(_cc(tmp_path, tmp_path / "geom.yc", f"-fmodule-dir={tmp_path / 'b'}", f"-fmodule-header={tmp_path / 'hb'}",
            "-fmodule-interface", obj=tmp_path / "out2" / "geom.o"))
    assert (tmp_path / "a" / "geom.ymi").read_bytes() == (tmp_path / "b" / "geom.ymi").read_bytes()
    assert (tmp_path / "ha" / "geom.h").read_text() == (tmp_path / "hb" / "geom.h").read_text()
    assert not (tmp_path / "out2" / "geom.o").exists()


def test_interface_of_a_file_that_is_no_module(tmp_path):
    _write(tmp_path, {"p.yc": "int f(void) { return 1; }\n"})
    assert _error(_cc(tmp_path, tmp_path / "p.yc", "-fmodule-interface")).startswith(
        "-fmodule-interface: '")


def test_imports_above_the_block_are_the_interface_s(tmp_path):
    """the interface lists the imports of the export section only"""
    from test_yasc_modules import _load_ymi

    _write(tmp_path, {
        "a.yc": "module a export public {\n  typedef int a_t;\n  int a_f(void);\n}\nint a_f(void) { return 1; }\n",
        "b.yc": "module b export public {\n  int b_f(void);\n}\nint b_f(void) { return 2; }\n",
        "m.yc": "module m;\nimport a *;\nexport public {\n  a_t m_f(void);\n}\nimport b *;\n"
                "a_t m_f(void) { return a_f() + b_f(); }\n",
    })
    _ok(_cc(tmp_path, tmp_path / "m.yc", f"-fmodule-dir={tmp_path / 'ifc'}"))
    assert _load_ymi(tmp_path / "ifc" / "m.ymi")["imports"] == ["a"]


@pytest.mark.parametrize(
    "body, message",
    [
        ("module a;\nstatic int h(void) { return 0; }\nexport public int g(void);\n",
         "'export' after the module's export section: a module declares all its exports at the top, in an "
         "'export public { ... }' and/or 'export private { ... }' block after its imports; define the functions "
         "below them"),
        ("module a export public {\n  int f(void);\n}\nexport public int g(void);\n",
         "'export' after an export block: only the other level's block may follow it"),
        ("module a export public {\n  int f(void);\n}\nexport public {\n  int g(void);\n}\n",
         "a second 'export public { ... }' block: a module has at most one public and one private block"),
        ("module a export public {\n  int f(void);\n}\nexport private {\n  int g(void);\n}\nexport private {\n}\n",
         "'export' after the module's export section: a module declares all its exports at the top, in an "
         "'export public { ... }' and/or 'export private { ... }' block after its imports; define the functions "
         "below them"),
        ("module public a;\n",
         "'module public NAME;' is gone: write 'module NAME;' and put the exports in 'export public { ... }' "
         "(the installed C header is the public block's, private/__NAME.h the private block's)"),
        ("module a;\nexport private {\n  struct s { int x; };\n}\nexport public {\n  int f(struct s v);\n}\n",
         "public 'f' uses struct 's', which is in 'export private { ... }': move it to 'export public { ... }'"),
        ("module a;\nexport private {\n  typedef int t;\n}\nexport public {\n  t f(void);\n}\n",
         "a public declaration uses the typedef 't', which is in 'export private { ... }': move it to "
         "'export public { ... }'"),
        ("module a export public {\n  int f(void) { return 1; }\n}\n",
         "an exported function's body in the export section: declare it there and define it below the section "
         "(only an inline function's body belongs to the interface)"),
        ("module a;\nexport public int f(void) { return 1; }\n",
         "an exported function's body in the export section: declare it there and define it below the section "
         "(only an inline function's body belongs to the interface)"),
        ("module a;\nexport import b;\n",
         "'export import': a module re-exports another by importing it inside its export block, "
         "'export public { import M; ... }'"),
        ("module a export public {\n  export public int f(void);\n}\n", "'export' inside the export block: everything in it is exported"),
        ("module a export public {\n  int f(void);\n", "the export block has no closing '}'"),
        ("module a export public {\n  int f(void);\n}\n#pragma yasc c_header begin\n#define X 1\n#pragma yasc c_header end\n",
         "'#pragma yasc c_header' after the module's export section: it is part of the interface, so it goes above "
         "the export block"),
        ("int f(void);\nexport public { int g(void); }\n", "'export' outside a module: start the file with 'module NAME;'"),
    ],
)
def test_section_errors(tmp_path, body, message):
    _write(tmp_path, {"m.yc": body})
    assert _error(_cc(tmp_path, tmp_path / "m.yc")) == message


def test_private_declarations_above_the_block(tmp_path):
    """prototypes, types and extern lines may come before the block (an
    export names a deallocator, a private struct by pointer); the first
    function body ends the section"""
    _write(tmp_path, {"m.yc": (
        "module m;\n"
        "int close(int drop ?owned(close) fd);\n"
        "struct grid;\n"
        "extern int outside(void);\n"
        "export public {\n"
        "  int ?owned(close) open_fd(int f);\n"
        "  struct grid *borrows(static) grid_get(void);\n"
        "  inline int o(void) { return outside(); }\n"
        "}\n"
        "struct grid { int n; };\n"
        "struct grid g;\n"
        "struct grid *borrows(static) grid_get(void) { return &g; }\n")})
    _ok(_cc(tmp_path, tmp_path / "m.yc", f"-fmodule-dir={tmp_path / 'ifc'}"))


def test_struct_with_qualifier_parentheses_is_no_function_body(tmp_path):
    _write(tmp_path, {"q.yc": "module q export public {\n  struct tok borrows(text) { const char *borrows(text) pos; };\n}\n"})
    _ok(_cc(tmp_path, tmp_path / "q.yc", f"-fmodule-dir={tmp_path / 'ifc'}"))


def test_regular_c_region_inside_the_block_is_exported(tmp_path):
    _write(tmp_path, {
        "m.yc": "module m;\nexport public {\n  int f(void);\n#pragma tcc c_begin\n  int g(int x);\n#pragma tcc c_end\n}\n"
                "int f(void) { return 1; }\n",
        "u.yc": "import m *;\nint h(int x) { return f() + g(x); }\n",
    })
    _ok(_cc(tmp_path, tmp_path / "m.yc", f"-fmodule-dir={tmp_path / 'ifc'}"))
    _ok(_cc(tmp_path, tmp_path / "u.yc", f"-fmodule-dir={tmp_path / 'ifc'}"))


def test_module_deps_reads_the_joined_form(tmp_path):
    _write(tmp_path, {"g.yc": "module lib.g export public {\n  int f(void);\n}\nimport other;\nint f(void) { return 0; }\n"})
    proc = subprocess.run([str(TCC), "-fmodule-deps", str(tmp_path / "g.yc")], capture_output=True, text=True)
    assert proc.returncode == 0, proc.stderr
    assert proc.stdout.splitlines() == ["module lib.g", "import other"]


# ---------------------------------------------------------------------------
# interfaces built on demand

CYCLE = {
    "stdl.yc": (
        "module stdl export public {\n"
        "  typedef struct dv { int q, r; } dv_t;\n"
        "  dv_t divide(int a, int b);\n"
        "  int twice(int a);\n"
        "}\n"
        "import unis *;\n"
        "dv_t divide(int a, int b) { dv_t d = { a / b, a % b }; return d; }\n"
        "int twice(int a) { return add(a, a); }\n"),
    "unis.yc": (
        "module unis;\n"
        "import stdl *;\n"
        "export public {\n"
        "  int add(int a, int b);\n"
        "  int quot(int a, int b);\n"
        "  dv_t both(int a, int b);\n"
        "}\n"
        "int add(int a, int b) { return a + b; }\n"
        "int quot(int a, int b) { return divide(a, b).q; }\n"
        "dv_t both(int a, int b) { return divide(a, b); }\n"),
    "main.yc": (
        "import unis *;\n"
        "import stdl *;\n"
        "int main(void) { return quot(7, 2) + twice(3) + both(9, 4).r; }\n"),
}


@pytest.mark.parametrize("order", [("stdl", "unis", "main"), ("unis", "stdl", "main"), ("main", "unis", "stdl")])
def test_bodies_import_each_other_in_any_order(tmp_path, order):
    """no interface exists: each compile builds what it imports, cyc's bodies
    import each other, unis's interface imports stdl"""
    _write(tmp_path, CYCLE)
    for name in order:
        _ok(_cc(tmp_path, tmp_path / f"{name}.yc", f"-fmodule-dir={tmp_path / 'ifc'}"))
    assert (tmp_path / "ifc" / "stdl.ymi").is_file() and (tmp_path / "ifc" / "unis.ymi").is_file()
    if NM:
        assert _symbols(tmp_path / "out" / "stdl.o")["add"] == "U"
        assert _symbols(tmp_path / "out" / "unis.o")["divide"] == "U"


def test_export_sections_importing_each_other(tmp_path):
    _write(tmp_path, {
        "a.yc": "module a;\nimport b;\nexport public {\n  int fa(void);\n}\nint fa(void) { return 1; }\n",
        "b.yc": "module b;\nimport a;\nexport public {\n  int fb(void);\n}\nint fb(void) { return 2; }\n",
    })
    msg = _error(_cc(tmp_path, tmp_path / "a.yc", f"-fmodule-dir={tmp_path / 'ifc'}"))
    assert msg == ("the export sections of these modules import each other: 'b' imports 'a' "
                   f"({tmp_path / 'b.yc'}:2), 'a' imports 'b' ({tmp_path / 'a.yc'}:2): no interface of this cycle "
                   "can be built first; an import that only function bodies need goes below its module's export "
                   "block")


def test_an_interface_that_cannot_be_built(tmp_path):
    _write(tmp_path, {
        "a.yc": "module a export public {\n  int fa(void) oops;\n}\n",
        "m.yc": "import a;\nint f(void) { return a.fa(); }\n",
    })
    proc = _cc(tmp_path, tmp_path / "m.yc", f"-fmodule-dir={tmp_path / 'ifc'}")
    assert proc.returncode != 0
    assert "a.yc:2: error:" in proc.stderr
    assert f"cannot build the interface of module 'a' from '{tmp_path / 'a.yc'}' (imported at {tmp_path / 'm.yc'}:1)" \
        in proc.stderr, proc.stderr


def test_source_of_a_dotted_module_from_a_part(tmp_path):
    """stdio/scanf.yc of module stdio.scanf finds stdlib.yc one level up, and
    lib/x.yc as lib.x from there"""
    _write(tmp_path, {
        "stdlib.yc": "module stdlib export public {\n  int s_f(void);\n}\nint s_f(void) { return 1; }\n",
        "lib/x.yc": "module lib.x export public {\n  int x_f(void);\n}\nint x_f(void) { return 2; }\n",
        "stdio/scanf.yc": "module stdio.scanf;\nimport stdlib *;\nimport lib.x *;\nexport public {\n  int sc(void);\n}\n"
                          "int sc(void) { return s_f() + x_f(); }\n",
    })
    _ok(_cc(tmp_path, tmp_path / "stdio" / "scanf.yc", f"-fmodule-dir={tmp_path / 'ifc'}"))
    assert (tmp_path / "ifc" / "lib" / "x.ymi").is_file()


def test_module_src_dirs(tmp_path):
    _write(tmp_path, {
        "lib/geom.yc": GEOM,
        "app/main.yc": "import geom *;\nint f(void) { pt_t a = {1, 2}; return dot(a, a) + sq(2); }\n",
    })
    proc = _cc(tmp_path, tmp_path / "app" / "main.yc", f"-fmodule-dir={tmp_path / 'ifc'}")
    assert _error(proc).startswith("module 'geom' not found")
    _ok(_cc(tmp_path, tmp_path / "app" / "main.yc", f"-fmodule-dir={tmp_path / 'ifc'}",
            f"-fmodule-src={tmp_path / 'lib'}"))


def test_no_module_build(tmp_path):
    _write(tmp_path, {"geom.yc": GEOM, "main.yc": "import geom;\nint f(void) { return geom.sq(2); }\n"})
    proc = _cc(tmp_path, tmp_path / "main.yc", f"-fmodule-dir={tmp_path / 'ifc'}", "-fno-module-build")
    assert _error(proc).startswith("module 'geom' not found: compile it first")


def test_out_of_date_interface_is_built_again(tmp_path):
    """an edited body leaves the interface's bytes and time alone (make
    rebuilds no importer); an edited declaration rebuilds it"""
    _write(tmp_path, CYCLE)
    ifc = tmp_path / "ifc"
    _ok(_cc(tmp_path, tmp_path / "main.yc", f"-fmodule-dir={ifc}"))
    ymi = ifc / "unis.ymi"
    before = ymi.stat().st_mtime_ns
    time.sleep(0.05)
    src = tmp_path / "unis.yc"
    src.write_text(src.read_text().replace("return a + b;", "return b + a;"))
    _ok(_cc(tmp_path, tmp_path / "main.yc", f"-fmodule-dir={ifc}"))
    assert ymi.stat().st_mtime_ns == before
    # the stamp moved with the source: nothing is built again
    out = subprocess.run([str(TCC), *INCLUDE_FLAGS, "-c", f"-fmodule-dir={ifc}", "-bench", str(tmp_path / "main.yc"),
                          "-o", str(tmp_path / "main.o")], capture_output=True, text=True)
    assert out.returncode == 0
    time.sleep(0.05)
    src.write_text(src.read_text().replace("int add(int a, int b);", "int add(int a, int b, int c);")
                   .replace("int add(int a, int b) {", "int add(int a, int b, int c) {"))
    _ok(_cc(tmp_path, tmp_path / "main.yc", f"-fmodule-dir={ifc}"))
    assert ymi.stat().st_mtime_ns != before
    assert "too few arguments" in _cc(tmp_path, tmp_path / "stdl.yc", f"-fmodule-dir={ifc}").stderr


def test_interface_of_another_format_is_built_again(tmp_path):
    _write(tmp_path, {"geom.yc": GEOM, "main.yc": "import geom;\nint f(void) { return geom.sq(2); }\n"})
    (tmp_path / "ifc").mkdir()
    (tmp_path / "ifc" / "geom.ymi").write_bytes(b"YMI1" + (6).to_bytes(4, "little"))
    _ok(_cc(tmp_path, tmp_path / "main.yc", f"-fmodule-dir={tmp_path / 'ifc'}"))


def test_module_header_asks_for_the_c_text(tmp_path):
    """an interface built without -fmodule-header has no C text, which an
    umbrella's header copies: a compile with the option builds it again"""
    from test_yasc_modules import _load_ymi

    _write(tmp_path, {"geom.yc": GEOM, "main.yc": "import geom;\nint f(void) { return geom.sq(2); }\n"})
    ifc = tmp_path / "ifc"
    _ok(_cc(tmp_path, tmp_path / "main.yc", f"-fmodule-dir={ifc}"))
    assert _load_ymi(ifc / "geom.ymi")["c_text"] is None
    _ok(_cc(tmp_path, tmp_path / "main.yc", f"-fmodule-dir={ifc}", f"-fmodule-header={tmp_path / 'h'}"))
    assert _load_ymi(ifc / "geom.ymi")["c_text"] is not None
    assert (tmp_path / "h" / "geom.h").is_file()


def test_include_of_a_header_not_written_yet(tmp_path):
    """yasc: `#include <m.h>` of a module whose header does not exist is the
    import the header would say; regular C needs the header, which a compile
    with -fmodule-header= writes"""
    _write(tmp_path, {
        "geom.yc": GEOM,
        "u.yc": "#include <geom.h>\nint f(void) { pt_t a = {1, 2}; return dot(a, a); }\n",
        "c.c": "#include <geom.h>\nint f(void) { return sq(3); }\n",
    })
    ifc = tmp_path / "ifc"
    _ok(_cc(tmp_path, tmp_path / "u.yc", f"-fmodule-dir={ifc}"))
    msg = _error(_cc(tmp_path, tmp_path / "c.c", "-ccompat", f"-fmodule-dir={ifc}", f"-I{tmp_path}"))
    assert msg == ("include file 'geom.h' not found: it is the C header of module 'geom' "
                   f"({tmp_path / 'geom.yc'}), which is written by a compile with -fmodule-header=DIR (and found "
                   "with -I DIR)"), msg
    _ok(_cc(tmp_path, tmp_path / "c.c", "-ccompat", f"-fmodule-dir={ifc}", f"-fmodule-header={tmp_path / 'h'}",
            f"-I{tmp_path / 'h'}", f"-fmodule-src={tmp_path}"))
    assert (tmp_path / "h" / "geom.h").is_file()


def test_syntax_only_builds_only_with_a_module_dir(tmp_path):
    """an editor's -fsyntax-only check: interfaces are built into
    -fmodule-dir=, never into the working directory"""
    _write(tmp_path, {"geom.yc": GEOM, "main.yc": "import geom;\nint f(void) { return geom.sq(2); }\n"})
    proc = subprocess.run([str(TCC), *INCLUDE_FLAGS, "-fsyntax-only", str(tmp_path / "main.yc")],
                          capture_output=True, text=True, cwd=tmp_path)
    assert proc.returncode != 0 and not (tmp_path / "geom.ymi").exists()
    proc = subprocess.run([str(TCC), *INCLUDE_FLAGS, "-fsyntax-only", f"-fmodule-dir={tmp_path / 'ifc'}",
                           str(tmp_path / "main.yc")], capture_output=True, text=True, cwd=tmp_path)
    assert proc.returncode == 0, proc.stderr
    assert (tmp_path / "ifc" / "geom.ymi").is_file()


def test_link_command_builds_interfaces_too(tmp_path):
    """compile and link in one command: the interfaces are built as for -c"""
    _write(tmp_path, CYCLE)
    proc = subprocess.run([str(TCC), *INCLUDE_FLAGS, "-c", f"-fmodule-dir={tmp_path / 'ifc'}",
                           str(tmp_path / "stdl.yc"), str(tmp_path / "unis.yc"), str(tmp_path / "main.yc")],
                          capture_output=True, text=True, cwd=tmp_path)
    assert proc.returncode == 0, proc.stderr
    assert all((tmp_path / f"{n}.o").is_file() for n in ("stdl", "unis", "main"))


def test_parallel_make_without_an_order(tmp_path):
    """a Makefile that knows nothing of modules: -j8, any order"""
    _write(tmp_path, CYCLE)
    (tmp_path / "Makefile").write_text(
        f"TCC = {TCC} {' '.join(INCLUDE_FLAGS)}\n"
        "all: stdl.o unis.o main.o\n"
        "%.o: %.yc\n\t$(TCC) -fmodule-dir=ifc -c $< -o $@\n")
    proc = subprocess.run(["make", "-j8", "-C", str(tmp_path)], capture_output=True, text=True)
    assert proc.returncode == 0, proc.stdout + proc.stderr
