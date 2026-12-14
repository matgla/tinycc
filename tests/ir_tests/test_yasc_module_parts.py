"""Umbrella modules whose parts have no C header of their own, and what an
interface carries for that.

- `export` in a regular-C region (`#pragma tcc c_begin` .. `c_end`) of a
  module: importers read that declaration as regular C, and its C header line
  is the declaration as written.
- A module's `#pragma yasc c_header` text is in its interface: importers get
  its macros (a part gets EOF from the part that defines FILE).
- An umbrella's C header holds its parts (`U.x`): their headers, c_header text
  and declarations; no `#include <U/x.h>`.
- An interface names only the headers its exports use -- for each name, the
  first #include of the module's file that declared it, so the headers the
  interface needs come first: a header only the module's bodies need stays out
  of its importers and its C header.
- C header lines: an array parameter's size that names something is left out
  (`out char dst[?sz]` -> `char dst[]`), `owned(free)` keeps an inout
  parameter's pointee writable, attributes other compilers may not know go into
  `__yasc_attr(...)`.

docs/yasc_modules.md, "Umbrella modules" and "Porting a C header".
"""

import shutil
import subprocess

import pytest

from cross_includes import INCLUDE_FLAGS, ROOT

TCC = ROOT / "armv8m-tcc"
GCC = shutil.which("gcc")

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

FILE = """module io.file;
#include <stddef.h>
#pragma yasc c_header begin
#define IO_EOF (-1)
#define io_getc(fp) (io_fgetc(fp))
#pragma yasc c_header end
export public {
  typedef struct { int fd; char *?buf; } IOFILE;
  extern IOFILE *io_in;
}

"""
SCAN = """module io.scan;
import io.file *;
#include <stdarg.h>
#include <sys/types.h>
#include <ctype.h>
export public {
  int io_fgetc(IOFILE *fp);
  int io_vscan(char *fmt, va_list ap);
  ssize_t io_getline(inout char *?owned(free) *line, inout size_t *n, IOFILE *fp);
  int io_snp(out char dst[?sz], size_t sz, char *fmt, ...);
}

static int skip(int c) { return isspace(c) ? IO_EOF : c; }
int io_fgetc(IOFILE *fp) { return skip(fp->fd); }
int io_vscan(char *fmt, va_list ap) { (void)fmt; (void)ap; return 0; }
"""
UMBRELLA = """module io;
#include <stdarg.h>
#pragma yasc c_header begin
#define IO_BUFSIZ 256
#pragma yasc c_header end
#pragma tcc c_begin
export public {
  import io.file *;
  import io.scan *;
  int io_close(IOFILE *f);
  long io_tell(IOFILE *f);
  IOFILE *io_open(const char *path, const char *out) __attribute__((__malloc__(io_close, 1)));
  int io_printf(const char *fmt, ...) __attribute__((__nonnull__(1)));
  int io_sprintf(char *dst, const char *fmt, ...) __attribute__((__yasc_unsafe__("nothing bounds it")));
  int io_own(void);
}

#pragma tcc c_end
int io_own(void) { return IO_BUFSIZ + IO_EOF; }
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


def _errors(proc):
    assert proc.returncode != 0, "expected a compile error"
    return [line.split("error: ", 1)[1] for line in proc.stderr.splitlines() if "error: " in line]


def _io(tmp_path, header=True):
    hdr = [f"-fmodule-header={tmp_path / 'inc'}"] if header else []
    _ok(_cc(tmp_path, "file", FILE, *hdr))
    _ok(_cc(tmp_path, "scan", SCAN, *hdr))
    _ok(_cc(tmp_path, "io", UMBRELLA, *hdr))


def _header(tmp_path):
    return (tmp_path / "inc" / "io.h").read_text()


# --- the umbrella's C header holds its parts --------------------------------


def test_umbrella_header_holds_the_parts(tmp_path):
    _io(tmp_path)
    text = _header(tmp_path)
    assert "#include <io/" not in text
    # the parts' c_header text, then the umbrella's, ahead of the #ifdef
    assert text.index("#define IO_EOF (-1)") < text.index("#define IO_BUFSIZ 256") < text.index("#ifdef __YASC__")
    decls = text.split("#else\n", 1)[1]
    assert decls.index("} IOFILE;") < decls.index("int io_fgetc(") < decls.index("int io_close(")


def test_umbrella_header_with_c_and_gcc(tmp_path):
    _io(tmp_path)
    use = "#include <io.h>\nint main(void) { IOFILE *f = io_open(\"x\", \"r\"); return io_getc(f) + IO_BUFSIZ; }\n"
    _ok(_cc(tmp_path, "c", use, "-ccompat", ext=".c"))
    if GCC:
        (tmp_path / "use.c").write_text(use)
        proc = subprocess.run([GCC, "-std=c99", "-Wall", "-Wextra", "-pedantic", "-Werror", "-fsyntax-only",
                               f"-I{tmp_path / 'inc'}", str(tmp_path / "use.c")], capture_output=True, text=True)
        assert proc.returncode == 0, proc.stderr


def test_part_compiled_without_header_is_named(tmp_path):
    hdr = f"-fmodule-header={tmp_path / 'inc'}"
    _ok(_cc(tmp_path, "file", FILE))
    _ok(_cc(tmp_path, "scan", SCAN, hdr))
    errors = _errors(_cc(tmp_path, "io", UMBRELLA, hdr))
    assert errors == ["-fmodule-header: the interface of 'io.file' has no C declarations, which the C header of "
                      "'io' holds: compile 'io.file' with -fmodule-header= too"]


# --- macros through interfaces ----------------------------------------------


def test_importer_gets_the_macros(tmp_path):
    _io(tmp_path, header=False)
    use = "import io *;\nint f(IOFILE *fp) { return io_getc(fp) + IO_EOF + IO_BUFSIZ; }\n"
    proc = _ok(_cc(tmp_path, "u", use))
    assert not proc.stderr, proc.stderr


def test_macros_with_include_and_import_together(tmp_path):
    _io(tmp_path)
    use = "#include <io.h>\nimport io *;\nint f(void) { return IO_EOF + IO_BUFSIZ; }\n"
    proc = _ok(_cc(tmp_path, "u", use))
    assert not proc.stderr, proc.stderr


# --- export in a regular-C region -------------------------------------------


def test_c_region_export_is_c_for_importers(tmp_path):
    _io(tmp_path, header=False)
    # io_tell is regular C: a maybe-null argument is no yasc error there
    # (nonnull is one: io_printf says so, as a C declaration may)
    use = "import io *;\nlong f(inout IOFILE *?fp) { return io_tell(fp); }\n"
    _ok(_cc(tmp_path, "u", use))
    use = "import io *;\nint f(char *?s) { return io_printf(s); }\n"
    assert any("declared nonnull" in e for e in _errors(_cc(tmp_path, "n", use)))
    # io_fgetc is yasc: its parameter is not '?'
    use = "import io *;\nint f(IOFILE *?fp) { return io_fgetc(fp); }\n"
    assert any("not '?'" in e for e in _errors(_cc(tmp_path, "y", use)))


def test_c_region_export_header_line_as_written(tmp_path):
    _io(tmp_path)
    text = _header(tmp_path)
    # `out` is a name in C; the parameter keeps its `const`, none added
    assert "IOFILE * io_open(const char * path, const char * out) __yasc_attr(__malloc__(io_close, 1));" in text
    assert "int io_printf(const char * fmt, ...) __attribute__((__nonnull__(1)));" in text
    assert 'int io_sprintf(char * dst, const char * fmt, ...) __yasc_attr(__yasc_unsafe__("nothing bounds it"));' in text


def test_export_outside_a_module_c_region_is_c(tmp_path):
    # no module: `export` in a C region stays a name, as in any C
    _ok(_cc(tmp_path, "n", "#pragma tcc c_begin\nint export;\n#pragma tcc c_end\n"))


# --- headers an interface names ----------------------------------------------


def test_interface_names_only_the_headers_its_exports_use(tmp_path):
    _io(tmp_path)
    text = _header(tmp_path)
    assert "#include <ctype.h>" not in text  # io.scan's bodies only
    assert "#include <stdarg.h>" in text and "#include <sys/types.h>" in text
    # the importer does not get isspace either
    use = "import io.scan *;\nint f(int c) { return isspace(c); }\n"
    assert any("isspace" in e for e in _errors(_cc(tmp_path, "u", use)))


# --- C header lines ---------------------------------------------------------


def test_header_lines_of_yasc_parameters(tmp_path):
    _io(tmp_path)
    text = _header(tmp_path)
    assert "ssize_t io_getline(char * * line, size_t * n, IOFILE const * fp) __attribute__((__nonnull__(1, 2, 3)));" in text
    assert "int io_snp(char dst[], size_t sz, char const * fmt, ...) __attribute__((__nonnull__(3)));" in text


def test_attribute_gate_defined_once(tmp_path):
    _io(tmp_path)
    text = _header(tmp_path)
    assert text.count("#define __yasc_attr(...) __attribute__((__VA_ARGS__))") == 1
    # no gated attribute: no definition
    _ok(_cc(tmp_path, "plain", "module plain export public {\n  int p(void);\n}\n\n", f"-fmodule-header={tmp_path / 'inc'}"))
    assert "__yasc_attr" not in (tmp_path / "inc" / "plain.h").read_text()


# --- a deallocator named across modules -------------------------------------
# An interface spells a part's deallocator qualified (owned(mem.alloc.release)),
# an importer's own code plain (owned(release)): one C function, so the
# lifetime check takes them for one deallocator.

ALLOC = """module mem.alloc;
#include <stddef.h>
export public {
  void release(drop void *?owned p);
  void *?owned(release) grab(size_t n);
}
"""


def test_deallocator_of_an_imported_part_matches_the_plain_name(tmp_path):
    _ok(_cc(tmp_path, "alloc", ALLOC))
    use = """import mem.alloc *;
static char *?owned(release) make(void) {
  char *?owned(release) p = grab(4);
  return p;
}
int main(void) {
  char *?owned(release) q = make();
  release(q);
  return 0;
}
"""
    _ok(_cc(tmp_path, "use", use))


def test_deallocator_of_an_imported_part_still_checked(tmp_path):
    _ok(_cc(tmp_path, "alloc", ALLOC))
    use = """import mem.alloc *;
void other(drop void *?owned p);
int main(void) {
  char *?owned(other) q = grab(4);
  other(q);
  return 0;
}
"""
    errs = _errors(_cc(tmp_path, "use", use))
    assert any("released by release" in e and "'q'" in e for e in errs), errs
