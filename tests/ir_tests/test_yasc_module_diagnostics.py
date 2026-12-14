"""yasc modules: what diagnostics say about where an import came from.

docs/yasc_modules.md "Interfaces built on demand".  The note "(its C header
'H' was #included, which imports it)" belongs to an import that a C header's
`#pragma yasc import` made, and to nothing after it.  Sources found from a
module root name the files as a person would write them: a directory and its
`..` cancel out unless the directory is a symbolic link.
"""

import os
import subprocess
from pathlib import Path

import pytest

from cross_includes import INCLUDE_FLAGS

CURRENT_DIR = Path(__file__).parent
TCC = CURRENT_DIR.parent.parent / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")


def _write(root, files):
    for name, text in files.items():
        p = root / name
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(text)


def _cc(cwd, src, *flags):
    return subprocess.run(
        [str(TCC), *INCLUDE_FLAGS, "-Wno-missing-prototypes", "-fmodule-dir=ifc", "-c", *flags, str(src),
         "-o", "out.o"],
        capture_output=True, text=True, cwd=cwd,
    )


def _errors(proc):
    assert proc.returncode != 0, "expected a compile error"
    return [l for l in proc.stderr.splitlines() if "error:" in l]


# ---------------------------------------------------------------------------
# the C header note

HEADER = "#ifdef __YASC__\n#pragma yasc import nothere\n#endif\nint after_the_pragma;\n"


def test_header_note_ends_with_the_header_s_import(tmp_path):
    """a missing module that a C header imports carries the note; a plain
    import after it is no C header's, even when the first error left the
    pragma's import half done"""
    _write(tmp_path, {
        "h.h": HEADER,
        "m.yc": 'module m;\n#include "h.h"\nimport alsonot *;\nexport {\n  int f(void);\n}\n'
                "int f(void) { return 0; }\n",
    })
    errors = _errors(_cc(tmp_path, "m.yc"))
    assert len(errors) >= 2, errors
    assert "module 'nothere' not found (its C header 'h.h' was #included" in errors[0], errors
    assert "module 'alsonot' not found:" in errors[1] and "C header" not in errors[1], errors


def test_header_note_after_an_interface_built_on_demand(tmp_path):
    """the header's import stops the compile to build a module, which runs
    again from the start: a later plain import still has no note"""
    _write(tmp_path, {
        "built.yc": "module built export {\n  int b(void);\n}\nint b(void) { return 1; }\n",
        "h.h": "#ifdef __YASC__\n#pragma yasc import built\n#endif\nint after_the_pragma;\n",
        "m.yc": 'module m;\n#include "h.h"\nimport alsonot *;\nexport {\n  int f(void);\n}\n'
                "int f(void) { return b(); }\n",
    })
    errors = _errors(_cc(tmp_path, "m.yc"))
    assert "module 'alsonot' not found:" in errors[0] and "C header" not in errors[0], errors
    assert (tmp_path / "ifc" / "built.ymi").is_file()


# ---------------------------------------------------------------------------
# paths from a module root

NESTED = {
    "sys/sc/core.yc": "module sys.sc.core export {\n  int core_f(void) oops;\n}\n",
    "sys/sc.yc": "module sys.sc;\nimport sys.sc.core *;\nexport {\n  int sc_f(void);\n}\n"
                 "int sc_f(void) { return core_f(); }\n",
    "internal/m.yc": "module internal.m;\nimport sys.sc *;\nexport {\n  int m_f(void);\n}\n"
                     "int m_f(void) { return sc_f(); }\n",
}


@pytest.mark.parametrize("src", ["internal/m.yc", "./internal/m.yc"])
def test_sources_from_a_module_root_are_plain_paths(tmp_path, src):
    """internal/m.yc of module internal.m has its root in '.', and so do the
    modules built for it: their sources are sys/sc.yc and sys/sc/core.yc"""
    _write(tmp_path, NESTED)
    errors = _errors(_cc(tmp_path, src))
    text = "\n".join(errors)
    assert "/.." not in text and "../" not in text, text
    assert errors[0].startswith("sys/sc/core.yc:2: error:"), errors
    assert "from 'sys/sc/core.yc' (imported at sys/sc.yc:2)" in text, text


def test_sources_from_a_module_root_build(tmp_path):
    """the same tree without the error builds from any directory"""
    files = dict(NESTED)
    files["sys/sc/core.yc"] = "module sys.sc.core export {\n  int core_f(void);\n}\n" \
                              "int core_f(void) { return 3; }\n"
    _write(tmp_path, files)
    for cwd, src in ((tmp_path, "internal/m.yc"), (tmp_path / "internal", "m.yc"),
                     (tmp_path, str(tmp_path / "internal" / "m.yc"))):
        proc = _cc(cwd, src)
        assert proc.returncode == 0 and not proc.stderr, proc.stderr


@pytest.mark.skipif(not hasattr(os, "symlink"), reason="needs symbolic links")
def test_root_through_a_symlinked_directory(tmp_path):
    """a linked directory's '..' is its target's parent: the module root
    stays where the file system puts it"""
    real = tmp_path / "real"
    _write(real, {
        "sys/b.yc": "module sys.b export {\n  int b_f(void);\n}\nint b_f(void) { return 2; }\n",
        "lib/m.yc": "module lib.m;\nimport sys.b *;\nexport {\n  int m_f(void);\n}\n"
                    "int m_f(void) { return b_f(); }\n",
    })
    work = tmp_path / "work"
    work.mkdir()
    (work / "lib").symlink_to(real / "lib", target_is_directory=True)
    proc = _cc(work, "lib/m.yc")
    assert proc.returncode == 0 and not proc.stderr, proc.stderr
