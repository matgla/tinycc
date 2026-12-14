"""yasc modules shipped next to headers: tcc's own <stddef.h> and kin.

docs/yasc_modules.md "Interfaces built on demand".  A module's source in an
include directory (`-I`, `-isystem`, the system ones) is a source like one in
the module root: a missing or out-of-date interface is built from it.  tcc's
include/ has its headers as modules (stddef.yc writes stddef.h), so yasc
code that includes them imports them.
"""

import os
import subprocess
import time
from pathlib import Path

import pytest

from cross_includes import INCLUDE_FLAGS

CURRENT_DIR = Path(__file__).parent
TCC = CURRENT_DIR.parent.parent / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

FOO = "module foo export public {\n  int foo_f(void);\n}\nint foo_f(void) { return 4; }\n"
USE = "import foo;\nint use(void) { return foo.foo_f(); }\n"


def _cc(cwd, src, *flags):
    return subprocess.run(
        [str(TCC), *INCLUDE_FLAGS, "-Wno-missing-prototypes", "-c", *flags, src, "-o", "out.o"],
        capture_output=True, text=True, cwd=cwd)


def _ok(proc):
    assert proc.returncode == 0 and not proc.stderr, proc.stderr


def test_source_in_an_include_directory(tmp_path):
    (tmp_path / "inc").mkdir()
    (tmp_path / "inc" / "foo.yc").write_text(FOO)
    (tmp_path / "src").mkdir()
    (tmp_path / "src" / "use.yc").write_text(USE)
    _ok(_cc(tmp_path, "src/use.yc", "-Iinc", "-fmodule-dir=ifc"))
    assert (tmp_path / "ifc" / "foo.ymi").is_file()
    assert not (tmp_path / "inc" / "foo.ymi").exists()


def test_isystem_source_and_an_out_of_date_interface_next_to_it(tmp_path):
    """an interface beside its source is used while it is up to date; once
    the source changes, the compile builds a new one in -fmodule-dir="""
    inc = tmp_path / "inc"
    inc.mkdir()
    (inc / "foo.yc").write_text(FOO)
    (tmp_path / "use.yc").write_text(USE)
    _ok(_cc(tmp_path, str(inc / "foo.yc"), f"-fmodule-dir={inc}", "-fmodule-interface"))
    _ok(_cc(tmp_path, "use.yc", f"-isystem{inc}", "-fmodule-dir=ifc"))
    assert not (tmp_path / "ifc" / "foo.ymi").exists()
    time.sleep(0.01)
    (inc / "foo.yc").write_text(FOO.replace("int foo_f(void);", "int foo_f(void);\n  int foo_g(void);")
                                + "int foo_g(void) { return 5; }\n")
    (tmp_path / "use.yc").write_text(USE + "int use2(void) { return foo.foo_g(); }\n")
    _ok(_cc(tmp_path, "use.yc", f"-isystem{inc}", "-fmodule-dir=ifc"))
    assert (tmp_path / "ifc" / "foo.ymi").is_file()


def test_no_source_no_build(tmp_path):
    """an include directory without the source is no place to build from"""
    (tmp_path / "inc").mkdir()
    (tmp_path / "use.yc").write_text(USE)
    proc = _cc(tmp_path, "use.yc", "-Iinc", "-fmodule-dir=ifc")
    assert proc.returncode != 0 and "module 'foo' not found" in proc.stderr, proc.stderr


# ---------------------------------------------------------------------------
# tcc's own headers

def test_stddef_is_a_module(tmp_path):
    """yasc that includes <stddef.h> imports stddef: size_t and kin, the
    target's types; C reads the same header"""
    (tmp_path / "y.yc").write_text(
        "#include <stddef.h>\n"
        "static_assert(sizeof(size_t) == __SIZEOF_POINTER__, \"size_t\");\n"
        "static_assert(sizeof(ptrdiff_t) == __SIZEOF_POINTER__, \"ptrdiff_t\");\n"
        "struct s { char c; int i; };\n"
        "size_t at(void) { return offsetof(struct s, i); }\n")
    _ok(_cc(tmp_path, "y.yc", "-fmodule-dir=ifc"))
    (tmp_path / "c.c").write_text(
        "#include <stddef.h>\nsize_t n = sizeof(max_align_t);\nwchar_t w = L'x';\nwint_t wi;\n"
        "void *p = NULL;\n")
    _ok(_cc(tmp_path, "c.c", "-ccompat"))


def test_stddef_has_only_c23_names(tmp_path):
    """ssize_t and intptr_t are <sys/types.h>'s and <stdint.h>'s"""
    (tmp_path / "c.c").write_text("#include <stddef.h>\nintptr_t x;\n")
    proc = _cc(tmp_path, "c.c", "-ccompat")
    assert proc.returncode != 0, proc.stderr


# ---------------------------------------------------------------------------
# a module named by a keyword: <float.h> is module float's

KW = "module float export public {\n  constexpr int FLT_RADIX = 2;\n  int flt_f(void);\n}\n" \
     "int flt_f(void) { return FLT_RADIX; }\n"


@pytest.mark.parametrize("use", [
    "import float *;\nint g(void) { return FLT_RADIX + flt_f(); }\n",
    "import float: FLT_RADIX;\nint g(void) { return FLT_RADIX; }\n",
    "import float as fl;\nint g(void) { return fl.FLT_RADIX + fl.flt_f(); }\n",
    '#include "hdr/float.h"\nint g(void) { return FLT_RADIX + flt_f(); }\n',
])
def test_keyword_module_name(tmp_path, use):
    (tmp_path / "float.yc").write_text(KW)
    _ok(_cc(tmp_path, "float.yc", "-fmodule-dir=ifc", "-fmodule-header=hdr"))
    assert (tmp_path / "ifc" / "float.ymi").is_file() and (tmp_path / "hdr" / "float.h").is_file()
    (tmp_path / "use.yc").write_text(use)
    _ok(_cc(tmp_path, "use.yc", "-fmodule-dir=ifc"))


def test_keyword_module_name_cannot_qualify(tmp_path):
    """`float.X` reads as a type: such a module is imported with `*`, a name
    list or `as`"""
    (tmp_path / "float.yc").write_text(KW)
    (tmp_path / "use.yc").write_text("import float;\nint g(void) { return 0; }\n")
    proc = _cc(tmp_path, "use.yc", "-fmodule-dir=ifc")
    assert proc.returncode != 0, proc.stderr
    assert "module 'float' is named by a keyword" in proc.stderr and "import float *;" in proc.stderr, proc.stderr


# ---------------------------------------------------------------------------
# functions in a c_header block are the header's text (arm_acle.h)

ACL = ("module acl;\n#pragma yasc c_header begin\n"
       "static inline int acl_f(int a) { return a + 1; }\n"
       "#pragma yasc c_header end\n"
       "export public {\n  int acl_g(void);\n}\nint acl_g(void) { return acl_f(1); }\n")


@pytest.mark.parametrize("interface_only", [False, True])
def test_function_in_a_c_header_block(tmp_path, interface_only):
    """its body does not end the export section, and its `static` is the
    header's: no warning; the block after it still writes the public header"""
    (tmp_path / "acl.yc").write_text(ACL)
    flags = ["-fmodule-dir=ifc", "-fmodule-header=hdr"] + (["-fmodule-interface"] if interface_only else [])
    _ok(_cc(tmp_path, "acl.yc", *flags))
    h = (tmp_path / "hdr" / "acl.h").read_text()
    assert "static inline int acl_f(int a)" in h and "int acl_g(void);" in h, h
    if not interface_only:
        (tmp_path / "use.yc").write_text('#include "hdr/acl.h"\nint u(void) { return acl_f(2) + acl_g(); }\n')
        _ok(_cc(tmp_path, "use.yc", "-fmodule-dir=ifc"))


# ---------------------------------------------------------------------------
# a compile stopped to build an interface runs again from a clean start

def test_restart_inside_a_quiet_import_keeps_the_macros(tmp_path):
    """a's interface imports q quietly (a includes q's C header); b imports a
    while q's interface is missing: the stop to build q comes inside that
    quiet import, and the compile run again still gets a's c_header macro"""
    (tmp_path / "q.yc").write_text("module q export public {\n  int q_f(void);\n}\nint q_f(void) { return 1; }\n")
    (tmp_path / "a.yc").write_text(
        "module a;\n#include <q.h>\n#pragma yasc c_header begin\n#define A_MAC 7\n#pragma yasc c_header end\n"
        "export public {\n  int a_f(void);\n}\nint a_f(void) { return q_f(); }\n")
    (tmp_path / "b.yc").write_text("import a *;\nint b(void) { return A_MAC + a_f(); }\n")
    _ok(_cc(tmp_path, "q.yc", "-fmodule-dir=ifc", "-fmodule-header=hdr"))
    _ok(_cc(tmp_path, "a.yc", "-fmodule-dir=ifc", "-Ihdr"))
    (tmp_path / "ifc" / "q.ymi").unlink()
    _ok(_cc(tmp_path, "b.yc", "-fmodule-dir=ifc", "-Ihdr"))
    assert (tmp_path / "ifc" / "q.ymi").is_file()


# ---------------------------------------------------------------------------
# one typedef from two modules (tcc's stddef and a libc's stdint: ptrdiff_t)

SAME_A = "module ta export public {\n  typedef int same_t;\n}\n"
SAME_ARM = ("module tc export public {\n  constexpr if (__x86_64__) {\n    typedef long same_t;\n"
            "  } else {\n    typedef int same_t;\n  }\n}\n")


@pytest.mark.parametrize("first,second", [("ta", "tc"), ("tc", "ta"), ("ta", "tb")])
def test_one_typedef_from_two_modules(tmp_path, first, second):
    """two typedefs of one type are one name, as C lets a typedef be
    repeated: either order of `import *`"""
    (tmp_path / "ta.yc").write_text(SAME_A)
    (tmp_path / "tb.yc").write_text(SAME_A.replace("module ta", "module tb"))
    (tmp_path / "tc.yc").write_text(SAME_ARM)
    (tmp_path / "u.yc").write_text(f"import {first} *;\nimport {second} *;\nsame_t f(same_t a) {{ return a; }}\n")
    _ok(_cc(tmp_path, "u.yc", "-fmodule-dir=ifc"))


def test_two_typedefs_of_two_types_stay_two(tmp_path):
    (tmp_path / "ta.yc").write_text(SAME_A)
    (tmp_path / "td.yc").write_text("module td export public {\n  typedef unsigned same_t;\n}\n")
    (tmp_path / "u.yc").write_text("import ta *;\nimport td *;\nint f(void) { return sizeof(same_t); }\n")
    proc = _cc(tmp_path, "u.yc", "-fmodule-dir=ifc")
    assert proc.returncode != 0, proc.stderr
