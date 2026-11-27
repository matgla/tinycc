"""Umbrella modules and C headers that import.

- `export import M;` re-exports M: an importer of the umbrella finds M's
  exports as the umbrella's (`import U *;` plainly, `import U;` as U.x).
- A module's C header (-fmodule-header=) says `#pragma yasc import NAME` under
  `#ifdef __YASC__` and the plain declarations otherwise: yasc code that
  #includes it gets the module (its qualifiers), C gets C.
- -Wimplicit-module-import (off by default) names an #include of the main file
  that imported a module the file does not import itself.
- A part of an umbrella that imports the umbrella (or #includes its header) is
  a cycle, said as such.

docs/yasc_modules.md, "Umbrella modules".
"""

import shutil
import subprocess

import pytest

from cross_includes import INCLUDE_FLAGS, ROOT

TCC = ROOT / "armv8m-tcc"
GCC = shutil.which("gcc")

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

ALLOC = "module lib.alloc;\nexport char *?owned lib_alloc(int n);\nexport void lib_free(drop char *?owned p);\n"
TMP = "module lib.tmp;\nexport int lib_tmp(int x) { return x + 1; }\n"
UMBRELLA = """\
module lib;
export import lib.alloc;
export import lib.tmp *;
#pragma yasc c_header begin
#define LIB_MAX 42
#pragma yasc c_header end
export int lib_own(void) { return LIB_MAX + lib_tmp(0); }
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
    _ok(_cc(tmp_path, "top", "module top;\nexport import lib;\n"))
    _ok(_cc(tmp_path, "u", "import top *;\nint f(void) { return lib_tmp(1) + lib_own(); }\n"))


def test_plain_import_still_hides_the_dependency(tmp_path):
    _lib(tmp_path)
    _ok(_cc(tmp_path, "mid", "module mid;\nimport lib.tmp;\nexport int mid_f(void) { return lib.tmp.lib_tmp(0); }\n"))
    msg = _error(_cc(tmp_path, "u", "import mid *;\nint f(void) { return lib_tmp(1); }\n"))
    assert "does not import it" in msg


def test_interface_marks_reexports(tmp_path):
    from test_yasc_modules import _load_ymi

    _lib(tmp_path)
    d = _load_ymi(tmp_path / "ifc" / "lib.ymi")
    assert d["version"] == 3
    assert d["imports"] == ["+lib.alloc", "+lib.tmp"]


def test_header_imports_for_yasc_and_declares_for_c(tmp_path):
    _lib(tmp_path)
    text = (tmp_path / "inc" / "lib.h").read_text()
    assert ("#include <lib/alloc.h>\n#include <lib/tmp.h>\n\n#define LIB_MAX 42\n\n"
            "#ifdef __YASC__\n#pragma yasc import lib\n#else\nint lib_own(void);\n#endif\n") in text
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
    assert out.stdout.split("\n") == ["import lib.alloc", "import lib.tmp", "import lib", "import lib.tmp", ""]


def test_warning_is_off_by_default(tmp_path):
    _lib(tmp_path)
    proc = _cc(tmp_path, "u", "#include <lib.h>\nint f(void) { return lib_tmp(1); }\n")
    assert proc.returncode == 0 and not proc.stderr, proc.stderr


def test_warning_names_the_include_line(tmp_path):
    _lib(tmp_path)
    body = "#include <stddef.h>\n#include <lib.h>\nint f(void) { return lib_tmp(1); }\n"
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
    # lib.alloc again, now #including the umbrella's header (which includes
    # lib.alloc's own header first)
    msg = _error(_cc(tmp_path, "alloc", ALLOC.replace("module lib.alloc;\n", "module lib.alloc;\n#include <lib.h>\n")))
    assert msg.startswith("module 'lib.alloc' imports itself: the C header '")
    assert "lib.h' #included here brings its own header '" in msg
    assert msg.endswith("alloc.h'; a part of an umbrella cannot include the umbrella's header: import the "
                        "modules it needs instead")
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
    msg = _error(_cc(tmp_path, "tmp", TMP.replace("module lib.tmp;\n", "module lib.tmp;\n#include <lib/tmp.h>\n")))
    assert msg.startswith("module 'lib.tmp' imports itself: '")
    assert msg.endswith("tmp.h' is its own C header, which a module does not #include")


def test_header_above_the_module_declaration(tmp_path):
    _lib(tmp_path)
    msg = _error(_cc(tmp_path, "tmp", "#include <lib.h>\n" + TMP))
    assert msg == ("module 'lib.tmp' was imported above its 'module' declaration (by a C header #included before "
                   "it): put 'module lib.tmp;' first")
