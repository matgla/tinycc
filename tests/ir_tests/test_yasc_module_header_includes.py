"""A module's C header names each header once.

An export block's `#include <stddef.h>` and its `import stddef;` (whose C
header is <stddef.h>) are one line of the module's C header, in either order;
so are a part's `#include` and its umbrella's import of the same module.

docs/yasc/modules.md, "Umbrella modules".
"""

import shutil
import subprocess

import pytest

from cross_includes import INCLUDE_FLAGS, ROOT

TCC = ROOT / "armv8m-tcc"
GCC = shutil.which("gcc")

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")


def _cc(tmp_path, name, body):
    src = tmp_path / (name + ".yc")
    src.write_text(body)
    proc = subprocess.run(
        [str(TCC), *INCLUDE_FLAGS, "-Wno-missing-prototypes", f"-fmodule-dir={tmp_path / 'ifc'}",
         f"-I{tmp_path / 'inc'}", f"-fmodule-header={tmp_path / 'inc'}", "-c", str(src),
         "-o", str(tmp_path / (name + ".o"))],
        capture_output=True,
        text=True,
    )
    assert proc.returncode == 0, proc.stderr


def _header(tmp_path, name):
    return (tmp_path / "inc" / (name + ".h")).read_text()


def _gcc_reads(tmp_path, name):
    if not GCC:
        return
    c = tmp_path / (name + "_c.c")
    c.write_text(f'#include "{name}.h"\nsize_t f(void) {{ return sizeof(w_t); }}\n')
    r = subprocess.run([GCC, "-std=c11", "-Wall", "-Werror", "-fsyntax-only", f"-I{tmp_path / 'inc'}",
                        *[f for f in INCLUDE_FLAGS if f != "-nostdinc"], str(c)],
                       capture_output=True, text=True)
    assert r.returncode == 0, r.stderr


@pytest.mark.parametrize("lines", [
    "#include <stddef.h>\n  import stddef;",
    "  import stddef;\n#include <stddef.h>",
], ids=["include-first", "import-first"])
def test_include_and_import_of_one_module_is_one_line(tmp_path, lines):
    _cc(tmp_path, "m", f"module m;\nexport public {{\n{lines}\n  typedef size_t w_t;\n}}\n")
    text = _header(tmp_path, "m")
    assert text.count("#include <stddef.h>") == 1, text
    _gcc_reads(tmp_path, "m")


@pytest.mark.parametrize("lines, size_t", [
    ("#include <stddef.h>", "size_t"),
    ("  import stddef;", "stddef.size_t"),
], ids=["include", "import"])
def test_either_alone_still_includes_it(tmp_path, lines, size_t):
    _cc(tmp_path, "m", f"module m;\nexport public {{\n{lines}\n  typedef {size_t} w_t;\n}}\n")
    assert _header(tmp_path, "m").count("#include <stddef.h>") == 1


def test_part_include_and_umbrella_import_is_one_line(tmp_path):
    _cc(tmp_path, "u_p", "module u.p;\n#include <stddef.h>\nexport public {\n  size_t u_len(void);\n}\n"
        "size_t u_len(void) { return 0; }\n")
    _cc(tmp_path, "u", "module u;\nexport public {\n  import u.p *;\n  import stddef;\n"
        "  typedef size_t w_t;\n}\n")
    text = _header(tmp_path, "u")
    assert text.count("#include <stddef.h>") == 1, text
    assert "size_t u_len(void);" in text, text
    _gcc_reads(tmp_path, "u")


def test_nonnull_stays_on_its_function_in_a_declarator_list(tmp_path):
    _cc(tmp_path, "m", "module m;\nexport public {\n  int q1(const char *s), q2;\n  int v1, q4(const char *s);\n"
        "  int f6(char *p, char *q), f7(char *r), q8;\n}\n")
    flat = "".join(_header(tmp_path, "m").split()).replace("constchar", "char").replace("charconst", "char")
    assert "q1(char*s)__attribute__((__nonnull__(1))),q2;" in flat
    assert "q4(char*s)__attribute__((__nonnull__(1)));" in flat
    assert ("f6(char*p,char*q)__attribute__((__nonnull__(1,2))),"
            "f7(char*r)__attribute__((__nonnull__(1))),q8;") in flat
    if GCC:
        c = tmp_path / "m_c.c"
        c.write_text('#include "m.h"\n')
        r = subprocess.run([GCC, "-std=c11", "-Wall", "-Werror", "-fsyntax-only", f"-I{tmp_path / 'inc'}", str(c)],
                           capture_output=True, text=True)
        assert r.returncode == 0, r.stderr
