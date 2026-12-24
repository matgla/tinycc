"""yasc modules, step 1: `module NAME;`, `export`, private-by-default linkage.

docs/yasc/modules.md has the design.  A module unit's file-scope declarations
get internal linkage unless they say `export`; exported names keep their plain
C symbol names.  `module`, `import` and `export` are keywords only where a
file-scope declaration starts, so ordinary C uses of the words still compile.
"""

import os
import shutil
import subprocess
from pathlib import Path

import pytest

from cross_includes import INCLUDE_FLAGS

CURRENT_DIR = Path(__file__).parent
TCC = CURRENT_DIR.parent.parent / "armv8m-tcc"
NM = shutil.which("arm-none-eabi-nm")

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")


def _compile(tmp_path, body, *flags):
    src = tmp_path / "t.c"
    src.write_text(body)
    return subprocess.run(
        [str(TCC), *INCLUDE_FLAGS, "-ccompat", "-c", *flags, str(src), "-o", str(tmp_path / "t.o")],
        capture_output=True,
        text=True,
    )


def _yasc(tmp_path, body, *flags):
    return _compile(tmp_path, "#pragma yasc\n" + body, *flags)


def _error(proc):
    assert proc.returncode != 0, "expected a compile error"
    lines = [line.split("error: ", 1)[1] for line in proc.stderr.splitlines() if "error: " in line]
    assert lines, proc.stderr
    return lines[0]


def _symbols(tmp_path):
    out = subprocess.run([NM, str(tmp_path / "t.o")], capture_output=True, text=True, check=True).stdout
    syms = {}
    for line in out.splitlines():
        parts = line.split()
        syms[parts[-1]] = parts[-2]
    return syms


MODULE = """module net.socket export public {
  typedef struct sock sock_t;
  typedef struct point { int x, y; } point_t;
  enum color { RED, GREEN };
  sock_t *?owned sock_open(int port);
  int counter = 3;
  point_t origin(void);
  int use_color(enum color c);
}

struct sock { int fd; };

int helper(int x) { return x + counter; }
int helper2(void) { return 1; }
int priv_global;
int priv_init = 7;
extern int outside;
point_t origin(void) { point_t p = {helper(1), helper2() + outside + priv_global + priv_init}; return p; }
sock_t *?owned sock_open(int port) { (void)port; return 0; }
int use_color(enum color c) { return c; }
"""


@pytest.mark.skipif(NM is None, reason="needs arm-none-eabi-nm")
@pytest.mark.parametrize("opt", ["-O0", "-O1", "-O2", "-Os"])
def test_module_linkage(tmp_path, opt):
    proc = _yasc(tmp_path, MODULE, opt)
    assert proc.returncode == 0 and not proc.stderr, proc.stderr
    syms = _symbols(tmp_path)
    # exported: global, plain C names
    assert syms["origin"] == "T"
    assert syms["sock_open"] == "T"  # defined without `export` after an exported prototype
    assert syms["use_color"] == "T"
    assert syms["counter"] == "D"
    # private: local (or gone once inlined / unused)
    for name in ("helper", "helper2", "priv_global", "priv_init"):
        assert syms.get(name, "t").islower(), (name, syms.get(name))
    # extern still names something outside the module
    assert syms["outside"] == "U"


def _warnings(proc):
    return [line.split("warning: ", 1)[1] for line in proc.stderr.splitlines() if "warning: " in line]


def test_redundant_static(tmp_path):
    # no `export` is private already: a written `static` at file scope says
    # nothing (-Wredundant-static), on objects, functions and static inline
    body = (
        "module m;\n"
        "export { int f(void); }\n"
        "#define PRIV static\n"
        "static int a, b;\n"
        "static int\n  g(void) { return a + b; }\n"
        "static inline int h(void) { return 1; }\n"
        "PRIV int k;\n"  # from a macro: not the writer's word to drop
        "int f(void) { static int local; return g() + h() + k + local++; }\n"  # block scope: storage duration
    )
    # -ccompat (these tests' default) leaves the safe default's warnings off
    proc = _yasc(tmp_path, body, "-Wredundant-static")
    assert proc.returncode == 0, proc.stderr
    assert _warnings(proc) == [
        "a module's declaration is private unless it says export: drop 'static' on 'a'",
        "a module's declaration is private unless it says export: drop 'static' on 'g'",
        "a module's declaration is private unless it says export: drop 'static' on 'h'",
    ], proc.stderr
    assert "t.c:5: warning" in proc.stderr and "t.c:6: warning" in proc.stderr  # the `static`'s line
    proc = _yasc(tmp_path, body, "-Wredundant-static", "-Wno-redundant-static")
    assert proc.returncode == 0 and not proc.stderr, proc.stderr


def test_redundant_static_quiet(tmp_path):
    # not a module: C's static
    proc = _yasc(tmp_path, "static int a;\nstatic int g(void) { return a; }\nint f(void) { return g(); }\n",
                 "-Wredundant-static")
    assert proc.returncode == 0 and not proc.stderr, proc.stderr
    # a header declared it extern: `static` keeps C's warning, dropping it is an error
    proc = _yasc(tmp_path, "module a;\nextern int f(int);\nstatic int f(int x) { return x; }\n",
                 "-Wredundant-static")
    assert _warnings(proc) == ["static storage ignored for redefinition of 'f'"], proc.stderr


def test_not_a_module_keeps_c_linkage(tmp_path):
    if NM is None:
        pytest.skip("needs arm-none-eabi-nm")
    proc = _yasc(tmp_path, "int f(void) { return 1; }\nint g;\n")
    assert proc.returncode == 0 and not proc.stderr, proc.stderr
    syms = _symbols(tmp_path)
    assert syms["f"] == "T"


def test_words_stay_identifiers_elsewhere(tmp_path):
    body = "int module = 1;\nint export(int import) { return import + module; }\n"
    proc = _yasc(tmp_path, body)
    assert proc.returncode == 0 and not proc.stderr, proc.stderr
    proc = _compile(tmp_path, body, "-std=c23")
    assert proc.returncode == 0 and not proc.stderr, proc.stderr


def test_typedef_named_module(tmp_path):
    proc = _yasc(tmp_path, "typedef int module;\nmodule x;\n")
    assert proc.returncode == 0 and not proc.stderr, proc.stderr


def test_opaque_handle(tmp_path):
    proc = _yasc(tmp_path, "module a;\nstruct p { int x; };\nexport public {\n  typedef struct p p_t;\n  struct p *borrows(static) get(void);\n}\n\n")
    assert proc.returncode == 0 and not proc.stderr, proc.stderr


def test_exported_union_by_value(tmp_path):
    proc = _yasc(tmp_path, "module a export public {\n  union u { int a; float b; };\n  union u get(void);\n}\n\n")
    assert proc.returncode == 0 and not proc.stderr, proc.stderr


@pytest.mark.parametrize(
    "body, message",
    [
        (
            "module a;\nstruct p { int x; };\nexport public {\n  struct p get(void);\n}\n\n",
            "exported 'get' uses struct p by value, but its body is private: export the definition or use a pointer",
        ),
        (
            "module a;\nstruct p { int x; };\nexport public {\n  struct q { struct p in; };\n}\n\n",
            "exported 'q' uses struct p by value, but its body is private: export the definition or use a pointer",
        ),
        (
            "module a;\nstruct p { int x; };\nexport public {\n  typedef struct p p3[3];\n}\n\n",
            "exported 'p3' uses struct p by value, but its body is private: export the definition or use a pointer",
        ),
        (
            "module a;\nunion u { int x; };\nexport public {\n  void put(union u);\n}\n\n",
            "exported 'put' uses union u by value, but its body is private: export the definition or use a pointer",
        ),
        ("module a;\nenum e { A };\nexport public {\n  int f(enum e);\n}\n\n", "exported 'f' uses enum e, which is private: export the enum"),
        ("module a export public {\n  static int f(void);\n}\n\n", "'f' cannot be both export and static"),
        (
            "module a;\nint f(void);\nexport public {\n  int f(void);\n}\n\nint f(void) { return 0; }\n",
            "'f' was declared private before: put 'export' on its first declaration",
        ),
        (
            # a header's prototype (or an `extern` one) is a public interface:
            # the module's definition of it has to be exported
            "module a;\nextern int f(int);\nint f(int x) { return x; }\n",
            "'f' is declared outside the module with external linkage (a header or 'extern'), "
            "but this redeclaration is private: write 'export' on it",
        ),
        (
            "module a;\nextern int v;\nint v = 1;\n",
            "'v' is declared outside the module with external linkage (a header or 'extern'), "
            "but this redeclaration is private: write 'export' on it",
        ),
        ("export int f(void);\n", "'export' outside a module: start the file with 'module NAME;'"),
        ("int x;\nmodule a;\n", "'module' must come before the file's first declaration"),
        ("module a;\nmodule b;\n", "a second module declaration: the file is already module 'a'"),
    ],
)
def test_module_errors(tmp_path, body, message):
    assert _error(_yasc(tmp_path, body)) == message


# ---------------------------------------------------------------------------
# Step 2: the interface file (.ymi)

TOK_IDENT = 256
_VAL1 = {0xC0, 0xC1, 0xC2, 0xC3, 0xC6, 0xC7, 0xCA, 0xCD, 0xD0, 0xD3, 0xD4}
_VAL2 = {0xC4, 0xC5, 0xCB, 0xCC, 0xCE, 0xCF}
_STRS = {0xC8, 0xC9, 0xD1, 0xD2}


def _load_ymi(path):
    """Decode a .ymi: header fields and the interface as a list of token spellings
    (punctuators of one character as themselves, int constants as numbers)."""
    import struct

    b = path.read_bytes()
    o = 4

    def u32():
        nonlocal o
        v = struct.unpack_from("<I", b, o)[0]
        o += 4
        return v

    def s():
        nonlocal o
        n = u32()
        v = b[o : o + n].decode()
        o += n
        return v

    assert b[:4] == b"YMI1"
    d = {"version": u32(), "id": s(), "module": s(), "source": s()}
    d["stamp"] = [u32() for _ in range(5)]  # the source's mtime and size
    d["has_c_text"] = u32()
    d["includes"] = [s() for _ in range(u32())]
    d["imports"] = [s() for _ in range(u32())]
    # modules re-exported by a name list: the module, the names comma-joined
    d["reexport_lists"] = [(s(), s()) for _ in range(u32())]
    # each `#pragma yasc c_header` block: the line its text starts on, its text
    d["c_header_blocks"] = [(u32(), s()) for _ in range(u32())]
    d["c_header"] = "".join(t for _, t in d["c_header_blocks"])
    d["c_text"] = s() if u32() else None
    # with both export blocks, the private block's C text apart
    d["c_text_priv"] = s() if d["c_text"] is not None else None
    # the C text's pieces (public, then private): each one's names and end
    if d["c_text"] is not None:
        d["pieces"] = [(s(), u32()) for _ in range(u32())]
        d["pieces_priv"] = [(s(), u32()) for _ in range(u32())]
    d["c_includes"] = [s() for _ in range(u32())] if d["c_text"] is not None else None
    # the source's copyright notice (C headers carry it)
    d["notice"] = s() if d["c_text"] is not None else None
    d["private"] = u32()  # no `export public { ... }`: its only C header is internal
    d["has_private"] = u32()  # it has an internal C header (no public block, or both)
    strings = [s() for _ in range(u32())]
    n = u32()
    words = struct.unpack_from("<%dI" % n, b, o)
    assert o + 4 * n == len(b)
    toks, i = [], 0
    while i < n:
        t = words[i]
        i += 1
        if t >= TOK_IDENT:
            toks.append(strings[t - TOK_IDENT])
        elif t == 0xD3:  # line number
            i += 1
        elif t in _VAL1:
            toks.append(str(words[i]) if t in (0xC2, 0xC3) else "<v%x>" % t)
            i += 1
        elif t in _VAL2:
            toks.append("<v%x>" % t)
            i += 2
        elif t in _STRS:
            size = words[i]
            nw = (size + 3) // 4
            raw = struct.pack("<%dI" % nw, *words[i + 1 : i + 1 + nw])[:size].rstrip(b"\0").decode()
            toks.append('"%s"' % raw if t == 0xC8 else raw)
            i += 1 + nw
        elif t < 128:
            toks.append(chr(t))
        else:
            toks.append("<%x>" % t)
    d["text"] = " ".join(toks)
    return d


IFACE_MODULE = """module net.socket;
#include <stddef.h>
#include "local.h"

export public {
  typedef struct sock sock_t;
  typedef struct point { int x, y; } point_t;
  enum color { RED, GREEN = 5 };
  sock_t *?owned sock_open(int port);
  int counter = 3, other, arr[2] = {1, 2};
  point_t origin(void);
  inline int twice(int v) { return v * 2 + RED; }
  static inline int thrice(int v) { return v * 3; }
  struct __attribute__((packed)) packed_s { char c; int i; };
  size_t len_of(const char *s);
}

struct sock { int fd; };

int helper(int x) { return x + counter; }
point_t origin(void) { point_t p = {helper(1), 2}; return p; }
sock_t *?owned sock_open(int port) { (void)port; return 0; }
"""

# the module's own names as importers declare them: net.socket.NAME (members,
# parameters and regular C names stay as they are; size_t is module stddef's)
IFACE_TEXT = (
    "typedef struct net.socket.sock net.socket.sock_t ; "
    "typedef struct net.socket.point { int x , y ; } net.socket.point_t ; "
    "enum net.socket.color { net.socket.RED , net.socket.GREEN = 5 } ; "
    "net.socket.sock_t * ? owned net.socket.sock_open ( int port ) ; "
    "extern int net.socket.counter , net.socket.other , net.socket.arr [ 2 ] ; "
    "net.socket.point_t net.socket.origin ( void ) ; "
    "static inline int net.socket.twice ( int v ) { return v * 2 + net.socket.RED ; } "
    "static inline int net.socket.thrice ( int v ) { return v * 3 ; } "
    "struct __attribute__ ( ( packed ) ) net.socket.packed_s { char c ; int i ; } ; "
    "stddef.size_t net.socket.len_of ( const char * s ) ;"
)


def _module(tmp_path, body, *flags, out="m.o"):
    (tmp_path / "local.h").write_text("#define LOCAL 1\n")
    src = tmp_path / "m.c"
    src.write_text("#pragma yasc\n" + body)
    return subprocess.run(
        [str(TCC), *INCLUDE_FLAGS, "-ccompat", "-c", *flags, str(src), "-o", str(tmp_path / out)],
        capture_output=True,
        text=True,
    )


@pytest.mark.parametrize("opt", ["-O0", "-O2"])
def test_interface_contents(tmp_path, opt):
    proc = _module(tmp_path, IFACE_MODULE, opt)
    assert proc.returncode == 0 and not proc.stderr, proc.stderr
    d = _load_ymi(tmp_path / "net" / "socket.ymi")
    assert d["version"] == 10 and d["module"] == "net.socket"
    assert d["id"].startswith("tcc ")
    assert d["source"].endswith("m.c")
    # only the headers the exports use: size_t; local.h has a macro only
    assert d["includes"] == ["<stddef.h>"]
    # tcc's <stddef.h> is module stddef's header: a quiet import ('~')
    assert d["imports"] == ["~stddef"]
    assert d["text"] == IFACE_TEXT
    assert "helper" not in d["text"] and "fd" not in d["text"]


def test_module_dir(tmp_path):
    proc = _module(tmp_path, "module a.b export public {\n  int f(void);\n}\n\n", "-fmodule-dir=" + str(tmp_path / "ifc"))
    assert proc.returncode == 0 and not proc.stderr, proc.stderr
    assert _load_ymi(tmp_path / "ifc" / "a" / "b.ymi")["text"] == "int a.b.f ( void ) ;"
    assert not (tmp_path / "a").exists()


def test_interface_unchanged_keeps_its_time(tmp_path):
    import os

    body = "module a export public {\n  int f(int x);\n}\n\nint f(int x) { return x + 1; }\n"
    assert _module(tmp_path, body).returncode == 0
    ymi = tmp_path / "a.ymi"
    os.utime(ymi, ns=(1_000_000_000, 1_000_000_000))
    assert _module(tmp_path, body.replace("x + 1", "x * 2")).returncode == 0
    assert ymi.stat().st_mtime_ns == 1_000_000_000  # a body edit leaves it alone
    assert _module(tmp_path, body.replace("int x", "long x")).returncode == 0
    assert ymi.stat().st_mtime_ns != 1_000_000_000  # a signature edit rewrites it
    assert _load_ymi(ymi)["text"] == "int a.f ( long x ) ;"


def test_no_interface_under_syntax_only(tmp_path):
    # -fsyntax-only writes nothing: an editor checking a module's unsaved
    # buffer (cwd = the workspace, so "the object's directory" is its root)
    # must not leave an interface behind for later imports to pick up
    ifc = tmp_path / "ifc"
    proc = _module(tmp_path, "module a export public {\n  int f(void);\n}\n\n", "-fsyntax-only",
                   f"-fmodule-dir={ifc}", f"-fmodule-header={tmp_path / 'hdr'}")
    assert proc.returncode == 0 and not proc.stderr, proc.stderr
    assert list(tmp_path.rglob("*.ymi")) == [] and not (tmp_path / "hdr").exists()


def test_no_interface_without_module_or_on_error(tmp_path):
    assert _module(tmp_path, "int f(void) { return 1; }\n").returncode == 0
    assert list(tmp_path.glob("*.ymi")) == []
    assert _module(tmp_path, "module a export public {\n  int f(void);\n}\n\nint f(void) { return x; }\n").returncode != 0
    assert list(tmp_path.glob("*.ymi")) == []


@pytest.mark.parametrize(
    "body, message",
    [
        (
            "module a export public {\n  struct p get(void);\n}\n\nstruct p { int x; };\n",
            "exported 'get' uses struct p by value, but its body is private: export the definition or use a pointer",
        ),
        (
            "module a;\ntypedef int priv_t;\nexport public {\n  priv_t get(void);\n}\n\n",
            "an exported declaration uses the private typedef 'priv_t': export it",
        ),
        (
            "module a;\nenum { N = 4 };\nexport public {\n  int tbl[N];\n}\n\n",
            "an exported declaration uses 'N' of a private enum: export the enum",
        ),
        (
            "module a;\nstatic int h(void);\nexport public {\n  inline int f(void) { return h(); }\n}\nstatic int h(void) { return 1; }\n",
            "an exported inline function uses the private 'h': export it",
        ),
        (
            "module a;\nstruct s { int fd; };\nexport public {\n  inline int fd_of(struct s *p) { return p->fd; }\n}\n\n",
            "an exported inline function uses struct s, whose body is private: export the definition",
        ),
        (
            "module a;\n#pragma pack(1)\nexport public {\n  struct x { char c; int i; };\n}\n\n",
            "'export' under #pragma pack is not supported yet: use __attribute__((packed))",
        ),
    ],
)
def test_interface_errors(tmp_path, body, message):
    assert _error(_yasc(tmp_path, body)) == message


def test_interface_names_that_are_fine(tmp_path):
    # members are not names; exported enums and typedefs may be used; so may
    # what `extern` declares (it is outside the module, not private)
    body = (
        "module a;\n"
        "extern int outside(void);\n"
        "export public {\n"
        "  inline int h(void) { return outside(); }\n"
        "  struct q { int fd; };\n"
        "  inline int g(struct q *p) { return p->fd; }\n"
        "  enum { M = 2 };\n"
        "  int tbl[M];\n"
        "  typedef int pub_t;\n"
        "  pub_t get(void);\n"
        "}\n"
        "\n"
        "int fd;\n"
    )
    proc = _yasc(tmp_path, body)
    assert proc.returncode == 0 and not proc.stderr, proc.stderr
    body = (
        "module a;\n"
        "int fd;\n"
        "export public {\n"
        "  struct q { int fd; };\n"
        "  inline int g(struct q *p) { return p->fd; }\n"
        "  enum { M = 2 };\n"
        "  int tbl[M];\n"
        "  typedef int pub_t;\n"
        "  pub_t get(void);\n"
        "}\n"
        "\n"
    )
    proc = _yasc(tmp_path, body)
    assert proc.returncode == 0 and not proc.stderr, proc.stderr


# ---------------------------------------------------------------------------
# Step 3: import (the run-time test is test_qemu.py::test_yasc_modules_run)


def _cc(tmp_path, name, body, *flags):
    src = tmp_path / f"{name}.c"
    src.write_text("#pragma yasc\n" + body)
    return subprocess.run(
        [str(TCC), *INCLUDE_FLAGS, "-ccompat", "-c", *flags, str(src), "-o", str(tmp_path / f"{name}.o")],
        capture_output=True,
        text=True,
    )


def _ok(proc):
    assert proc.returncode == 0 and not proc.stderr, proc.stderr
    return proc


def test_import_records_imports(tmp_path):
    _ok(_cc(tmp_path, "a", "module a export public {\n  typedef struct p { int x; } p_t;\n}\n\n"))
    _ok(_cc(tmp_path, "b", "module b;\nimport a;\nexport public {\n  a.p_t twice(a.p_t v);\n}\n\n"))
    d = _load_ymi(tmp_path / "b.ymi")
    assert d["imports"] == ["a"]
    assert d["text"] == "a.p_t b.twice ( a.p_t v ) ;"
    # loading b loads a, but names a's exports only after its own import
    _ok(_cc(tmp_path, "m", "import b;\nimport a;\nint f(void) { a.p_t v = {1}; return b.twice(v).x; }\n"))
    assert _error(_cc(tmp_path, "m", "import b;\nint f(void) { return b.twice((struct a.p){1}).x; }\n")) == (
        "module 'a' is not imported here (another module loaded it): import a")
    # however b's source named a's names, its interface says a.NAME
    _ok(_cc(tmp_path, "b", "module b;\nimport a as x;\nexport public {\n  x.p_t twice(x.p_t v);\n}\n\n"))
    assert _load_ymi(tmp_path / "b.ymi")["text"] == "a.p_t b.twice ( a.p_t v ) ;"
    _ok(_cc(tmp_path, "b", "module b;\nimport a *;\nexport public {\n  p_t twice(p_t v);\n}\n\n"))
    assert _load_ymi(tmp_path / "b.ymi")["text"] == "a.p_t b.twice ( a.p_t v ) ;"


def test_import_ignores_importer_macros(tmp_path):
    _ok(_cc(tmp_path, "a", "module a export public {\n  struct p { int x; };\n  int get(struct p *q);\n}\n\n"))
    _ok(_cc(tmp_path, "m", "#define x 999\n#define get broken(\nimport a;\n#undef x\n#undef get\n"
            "int f(struct a.p *q) { return q->x + a.get(q); }\n"))


def test_import_includes_module_headers(tmp_path):
    (tmp_path / "h.h").write_text("typedef int handle_t;\n#define HANDLE_MAX 7\n")
    _ok(_cc(tmp_path, "a", "module a;\n#include \"h.h\"\nexport public {\n  handle_t first(void);\n}\n\n"))
    # the importer gets h.h's declarations, and its macros (legacy C is legacy)
    _ok(_cc(tmp_path, "m", "import a;\nint f(void) { handle_t h = a.first(); return h + HANDLE_MAX; }\n"))


def test_import_dependency_file(tmp_path):
    ifc = tmp_path / "ifc"
    _ok(_cc(tmp_path, "a", "module a export public {\n  int f(void);\n}\n\n", f"-fmodule-dir={ifc}"))
    _ok(_cc(tmp_path, "m", "import a;\nint g(void) { return a.f(); }\n", f"-fmodule-dir={ifc}",
            "-MD", "-MF", str(tmp_path / "m.d")))
    assert str(ifc / "a.ymi") in (tmp_path / "m.d").read_text()


def _import_error(tmp_path, body, *flags):
    return _error(_cc(tmp_path, "m", body, *flags))


def test_import_not_found(tmp_path):
    assert _import_error(tmp_path, "import nosuch;\n") == (
        "module 'nosuch' not found: compile it first (its interface is looked for in -fmodule-dir=, "
        "the object's directory, -I and the system include directories)"
    )


def test_import_from_system_include_dir(tmp_path):
    # an installed library's interfaces sit next to its headers (YasOS libc:
    # /usr/include/stdint.ymi), found like <headers>: after -I, in the system
    # include directories (-isystem here; the sysroot's usr/include by default)
    sysinc = tmp_path / "sys"
    _ok(_cc(tmp_path, "a", "module a export public {\n  typedef int sys_t;\n}\n\n", f"-fmodule-dir={sysinc}"))
    _ok(_cc(tmp_path, "m", "import a;\na.sys_t f(void) { return 1; }\n", f"-isystem{sysinc}"))
    # -I comes first: its a.ymi wins over the system one
    loc = tmp_path / "loc"
    _ok(_cc(tmp_path, "a", "module a export public {\n  typedef long loc_t;\n}\n\n", f"-fmodule-dir={loc}"))
    _ok(_cc(tmp_path, "m", "import a;\na.loc_t f(void) { return 1; }\n", f"-I{loc}", f"-isystem{sysinc}"))


def test_import_itself(tmp_path):
    assert _import_error(tmp_path, "module m;\nimport m;\n") == "module 'm' imports itself"


def test_import_cycle(tmp_path):
    _ok(_cc(tmp_path, "cb", "module cb export public {\n  int fb(void);\n}\n\n"))
    _ok(_cc(tmp_path, "ca", "module ca;\nimport cb;\nexport public {\n  int fa(void);\n}\n\n"))
    assert _error(_cc(tmp_path, "cb", "module cb;\nimport ca;\nexport public {\n  int fb(void);\n}\n\n")) == (
        "modules import each other: 'cb' imports 'ca', 'ca' imports 'cb' "
        "('cb' is the module being compiled): no module of this cycle can be compiled first; break one of these imports"
    )


def test_import_missing_semicolon(tmp_path):
    assert _import_error(tmp_path, "import a\nint x;\n") == "';' after the module name expected"


def test_import_damaged(tmp_path):
    (tmp_path / "bad.ymi").write_bytes(b"garbage")
    assert _import_error(tmp_path, "import bad;\n").endswith("bad.ymi' is damaged or not a module interface")
    _ok(_cc(tmp_path, "a", "module a export public {\n  int f(void);\n}\n\n"))
    data = (tmp_path / "a.ymi").read_bytes()
    (tmp_path / "a.ymi").write_bytes(data[:-3])  # cut short
    assert _import_error(tmp_path, "import a;\n").endswith("a.ymi' is damaged or not a module interface")


def test_import_wrong_module_name(tmp_path):
    _ok(_cc(tmp_path, "a", "module a export public {\n  int f(void);\n}\n\n"))
    (tmp_path / "a.ymi").rename(tmp_path / "other.ymi")
    assert _import_error(tmp_path, "import other;\n").endswith("other.ymi' is the interface of module 'a', not 'other'")


def test_import_other_compiler(tmp_path):
    _ok(_cc(tmp_path, "a", "module a export public {\n  int f(void);\n}\n\n"))
    ymi = tmp_path / "a.ymi"
    ymi.write_bytes(ymi.read_bytes().replace(b"tcc ", b"xcc ", 1))
    msg = _import_error(tmp_path, "import a;\n")
    assert "was built by another compiler or for another ABI (xcc " in msg and msg.endswith("rebuild module 'a'")


def test_import_other_float_abi(tmp_path):
    _ok(_cc(tmp_path, "a", "module a export public {\n  int f(void);\n}\n\n", "-mfloat-abi=soft"))
    msg = _import_error(tmp_path, "import a;\n", "-mfloat-abi=hard", "-mfpu=fpv5-sp-d16")
    assert "for another ABI" in msg


def test_import_conflict_points_at_the_module(tmp_path):
    # the importer's own `struct p` is no conflict (a's is a.p); a header the
    # module includes is regular C, shared with the importer's
    _ok(_cc(tmp_path, "a", "module a export public {\n  struct p { int x; };\n}\n\n"))
    _ok(_cc(tmp_path, "m", "struct p { int y; };\nimport a;\nint f(struct a.p *q, struct p *r) { return q->x + r->y; }\n"))
    (tmp_path / "h.h").write_text("typedef int handle_t;\n")
    _ok(_cc(tmp_path, "a", "module a;\n#include \"h.h\"\nexport public {\n  handle_t get(void);\n}\n\n"))
    proc = _cc(tmp_path, "m", "typedef char handle_t;\nimport a;\n")
    assert proc.returncode != 0
    assert "m.c:3:\n" in proc.stderr, proc.stderr  # the import's line
    assert "h.h:1: error:" in proc.stderr, proc.stderr


# ---------------------------------------------------------------------------
# Step 4: -fmodule-deps


def _deps(tmp_path, *names, flags=()):
    proc = subprocess.run(
        [str(TCC), "-ccompat", "-fmodule-deps", *flags, *[str(tmp_path / f"{n}.c") for n in names]],
        capture_output=True,
        text=True,
    )
    assert proc.returncode == 0 and not proc.stderr, proc.stderr
    return proc.stdout


def test_module_deps(tmp_path):
    (tmp_path / "a.c").write_text("#pragma yasc\nmodule app.main;\nimport net.sock;\nimport geom;\nint x;\n")
    assert _deps(tmp_path, "a") == "module app.main\nimport net.sock\nimport geom\n"
    assert list(tmp_path.glob("**/*.ymi")) == []  # nothing compiled, nothing imported


def test_module_deps_after_preprocessing(tmp_path):
    (tmp_path / "a.c").write_text(
        "#pragma yasc\n#define USE_NET 1\n#define MOD geom\nmodule app;\n"
        "#if USE_NET\nimport net.sock;\n#else\nimport net.fake;\n#endif\n"
        "import MOD;\nstruct s { int import; };\nint f(void) { int module = 1; return module; }\n"
        "import late.one;\n"
    )
    assert _deps(tmp_path, "a") == "module app\nimport net.sock\nimport geom\nimport late.one\n"


def test_module_deps_plain_c_and_headers(tmp_path):
    (tmp_path / "h.h").write_text("int import;\n")
    (tmp_path / "c.c").write_text('#include "h.h"\nint module(void) { return import; }\n')
    assert _deps(tmp_path, "c") == ""  # not yasc: the words are names
    (tmp_path / "y.c").write_text('#pragma yasc\n#include "h.h"\nimport a;\n')
    assert _deps(tmp_path, "y") == "import a\n"


def test_module_deps_several_files_and_output(tmp_path):
    (tmp_path / "a.c").write_text("#pragma yasc\nmodule a;\n")
    (tmp_path / "b.c").write_text("#pragma yasc\nmodule b;\nimport a;\n")
    out = _deps(tmp_path, "a", "b")
    assert out == f"file {tmp_path / 'a.c'}\nmodule a\nfile {tmp_path / 'b.c'}\nmodule b\nimport a\n"
    _deps(tmp_path, "b", flags=("-o", str(tmp_path / "b.deps")))
    assert (tmp_path / "b.deps").read_text() == "module b\nimport a\n"


MAKEFILE = """\
TCC = {tcc} -ccompat
SRCS = main.c shapes.c geom.c
all: $(SRCS:.c=.o)
%.o: %.c
\t$(TCC) -c $< -o $@ -MD -MF $*.d
%.mdep: %.c
\t$(TCC) -fmodule-deps $< | awk -v o=$*.o '{{ i = $$2; gsub(/\\./, "/", i); i = i ".ymi" }} \\
\t  $$1 == "module" {{ print i ": " o " ;" }} $$1 == "import" {{ print o ": " i }}' > $@
include $(SRCS:.c=.mdep)
-include $(SRCS:.c=.d)
"""


@pytest.mark.skipif(shutil.which("make") is None or shutil.which("awk") is None, reason="needs make and awk")
def test_module_deps_orders_a_parallel_make(tmp_path):
    """The recipe in docs/yasc/modules.md: modules build before their importers,
    a body edit rebuilds one object, a signature edit its importers too."""
    import os
    import time

    (tmp_path / "geom.c").write_text(
        "#pragma yasc\n"
        "module lib.geom export public {\n"
        "  typedef struct point { int x, y; } point_t;\n"
        "  int moves = 0;\n"
        "  int norm(point_t p);\n"
        "}\n"
        "\n"
        "int norm(point_t p) { return p.x + p.y; }\n"
    )
    (tmp_path / "shapes.c").write_text(
        "#pragma yasc\n"
        "module shapes;\n"
        "import lib.geom as g;\n"
        "export public {\n"
        "  int twice(g.point_t p);\n"
        "}\n"
        "\n"
        "int twice(g.point_t p) { g.moves++; return 2 * g.norm(p); }\n"
    )
    (tmp_path / "main.c").write_text(
        "#pragma yasc\nimport shapes;\nimport lib.geom *;\n"
        "int f(void) { point_t p = {1, 2}; return shapes.twice(p); }\n")
    (tmp_path / "Makefile").write_text(MAKEFILE.format(tcc=TCC))

    def make():
        proc = subprocess.run(["make", "-j8", "-C", str(tmp_path)], capture_output=True, text=True)
        assert proc.returncode == 0, proc.stdout + proc.stderr
        return [line.split(" -o ")[1].split()[0] for line in proc.stdout.splitlines() if " -c " in line]

    assert make() == ["geom.o", "shapes.o", "main.o"]
    assert make() == []
    time.sleep(1.1)
    src = tmp_path / "geom.c"
    src.write_text(src.read_text().replace("p.x + p.y", "p.y + p.x"))
    assert make() == ["geom.o"]
    time.sleep(1.1)
    src.write_text(src.read_text().replace("  int moves = 0;", "  long moves = 0;"))
    assert sorted(make()) == ["geom.o", "main.o", "shapes.o"]


# ---------------------------------------------------------------------------
# Step 5: -fmodule-header= (the run-time test is test_qemu.py::test_yasc_modules_c_caller)

HEADER_MODULE = """module net.socket;
#include <stddef.h>
import geom;

export public {
  typedef struct sock sock_t;
  enum color { RED, GREEN = 5 };
  sock_t *?owned sock_open(int port);
  void sock_close(drop sock_t *owned s);
  size_t name_len(const char *s);
  int counter = 3, arr[2] = {1, 2};
  const double scale = 2.5;
  float half(float f);
  unsigned long big(void);
  inline int twice(int v) { return v * 2; }
  static inline long long mask(void) { return 0xffffffffffull + 'a' + sizeof("q\\n"); }
}

struct sock { int fd; };
float half(float f) { return f * 0.5f; }
unsigned long big(void) { return 4000000000ul; }
"""

HEADER_TEXT = """\
/* C header of yasc module net.socket (m.c), written by tcc -fmodule-header.
   Do not edit: it is written again when the module's interface changes. */
#ifndef YASC_MODULE_NET_SOCKET_H
#define YASC_MODULE_NET_SOCKET_H
#include <stddef.h>
#include <geom.h>

#ifdef __YASC__
#pragma yasc import net.socket
#else
typedef struct sock sock_t;
#ifndef __yasc_def_net_socket_color
#define __yasc_def_net_socket_color
enum color {
  RED, GREEN = 5
};
#endif
sock_t * sock_open(int port);
void sock_close(sock_t * s) __attribute__((__nonnull__(1)));
size_t name_len(const char * s) __attribute__((__nonnull__(1)));
extern int counter, arr[2];
extern const double scale;
float half(float f);
unsigned long big(void);
int twice(int v);
#ifndef __yasc_def_net_socket_mask
#define __yasc_def_net_socket_mask
static inline long long mask(void) {
  return 1099511627775ull + 'a' + sizeof("q\\n");
}
#endif
#endif

#endif
"""


def _header_module(tmp_path, body=HEADER_MODULE, *flags):
    _ok(_cc(tmp_path, "geom", "module geom export public {\n  typedef struct point { int x, y; } point_t;\n}\n\n",
            f"-fmodule-header={tmp_path / 'inc'}"))
    return _module(tmp_path, body, f"-fmodule-header={tmp_path / 'inc'}", *flags)


def test_header_contents(tmp_path):
    proc = _header_module(tmp_path)
    assert proc.returncode == 0 and not proc.stderr, proc.stderr
    assert (tmp_path / "inc" / "net" / "socket.h").read_text() == HEADER_TEXT
    # the interface still carries the yasc qualifiers and the inline body
    text = _load_ymi(tmp_path / "net" / "socket.ymi")["text"]
    assert "net.socket.sock_t * ? owned net.socket.sock_open" in text
    assert "static inline int net.socket.twice ( int v ) { return v * 2 ; }" in text


@pytest.mark.skipif(NM is None, reason="needs arm-none-eabi-nm")
def test_export_inline_is_defined_for_c(tmp_path):
    proc = _header_module(tmp_path)
    assert proc.returncode == 0, proc.stderr
    syms = _symbols_of(tmp_path / "m.o")
    assert syms["twice"] == "T"  # a C caller calls this one
    assert "mask" not in syms or syms["mask"].islower()  # static inline: no symbol


def _symbols_of(obj):
    out = subprocess.run([NM, str(obj)], capture_output=True, text=True, check=True).stdout
    return {line.split()[-1]: line.split()[-2] for line in out.splitlines()}


@pytest.mark.skipif(shutil.which("arm-none-eabi-gcc") is None, reason="needs arm-none-eabi-gcc")
def test_header_is_c99_for_gcc(tmp_path):
    proc = _header_module(tmp_path)
    assert proc.returncode == 0, proc.stderr
    (tmp_path / "user.c").write_text(
        "#include <net/socket.h>\n"
        "int use(void) { point_t p = {1, 2}; sock_t *s = sock_open(80); sock_close(s);\n"
        "  return twice(3) + p.x + (int)mask() + RED + counter + arr[1] + (int)half(2.0f) + (int)scale\n"
        "    + (int)name_len(\"x\") + (int)big(); }\n"
    )
    r = subprocess.run(["arm-none-eabi-gcc", "-mcpu=cortex-m33", "-mthumb", "-std=c99", "-Wall", "-Wextra",
                        "-pedantic", "-Werror", f"-I{tmp_path / 'inc'}", "-c", str(tmp_path / "user.c"),
                        "-o", str(tmp_path / "user.o")], capture_output=True, text=True)
    assert r.returncode == 0, r.stderr


QUAL_ARGS_MODULE = """module q;
int close(int drop ?owned(close) fd);
struct grid { int n; };
export public {
  struct tok borrows(text) { const char *borrows(text) pos; };
  struct grid *borrows(static) grid_get(void);
  const char *borrows(s) skip(const char *s);
  char *@(owned, takes(p)) keep(char *owned p);
  int ?owned(close) open_fd(int f);
  struct tok borrows(src) tok_init(const char *src);
  int takes(int v);
}

static struct grid the_grid;
struct grid *borrows(static) grid_get(void) { return &the_grid; }
const char *borrows(s) skip(const char *s) { return s + 1; }
char *@(owned, takes(p)) keep(char *owned p) { return p; }
"""

QUAL_ARGS_TEXT = """\
struct grid * grid_get(void);
const char * skip(const char * s) __attribute__((__nonnull__(1)));
char * keep(char * p) __attribute__((__nonnull__(1)));
int open_fd(int f);
struct tok tok_init(const char * src) __attribute__((__nonnull__(1)));
int takes(int v);
"""


def test_header_leaves_out_qualifier_arguments(tmp_path):
    """borrows(...), takes(...) and owned(dealloc) are yasc: none of their
    tokens reach the C header (a C caller failed on `borrows(static)`), while
    a function called takes keeps its name"""
    proc = _module(tmp_path, QUAL_ARGS_MODULE, f"-fmodule-header={tmp_path / 'inc'}")
    assert proc.returncode == 0 and not proc.stderr, proc.stderr
    text = (tmp_path / "inc" / "q.h").read_text()
    assert QUAL_ARGS_TEXT in text, text
    assert "borrows" not in text and "(close)" not in text and "(p)" not in text, text


IN_MODULE = """module ro export public {
  int first(int n, const char *view *argv);
  int count(const char *view a[], char *view b[], int c[4], inout char *view e[], int g[owned]);
  int bytes(const int *?p, const char *s, char *@(view, const) *v);
  int rows(const char (*view m)[4], const char (*view c)[4]);
}

"""

IN_TEXT = """\
int first(int n, const char * const * argv) __attribute__((__nonnull__(2)));
int count(const char * const a[], char * const b[], int const c[4], char * e[], int g[]) __attribute__((__nonnull__(1, 2, 3, 4, 5)));
int bytes(const int * p, const char * s, char * const * v) __attribute__((__nonnull__(2, 3)));
int rows(const char(* m) [4], const char(* c) [4]) __attribute__((__nonnull__(1, 2)));
"""


def test_header_spells_in_as_const(tmp_path):
    """an `in` parameter's target is const in the C header: before the '*'
    of its outermost pointer, and for an array parameter before its name --
    the elements (`char *view b[]` is `char *const b[]`, not `char const *
    b[]`); inout and an owned array say nothing"""
    proc = _module(tmp_path, IN_MODULE, f"-fmodule-header={tmp_path / 'inc'}")
    assert proc.returncode == 0 and not proc.stderr, proc.stderr
    text = (tmp_path / "inc" / "ro.h").read_text()
    assert IN_TEXT in text, text
    if shutil.which("arm-none-eabi-gcc"):
        (tmp_path / "user.c").write_text("#include <ro.h>\n")
        r = subprocess.run(["arm-none-eabi-gcc", "-std=c99", "-Wall", "-Wextra", "-pedantic", "-Werror",
                            f"-I{tmp_path / 'inc'}", "-fsyntax-only", str(tmp_path / "user.c")],
                           capture_output=True, text=True)
        assert r.returncode == 0, r.stderr


UNIMPL_MODULE = """module stub export public {
  @unimplemented("not written yet") long later(const char *s);
  @unimplemented int bare(void);
}

long later(const char *s) { return 0; }
int bare(void) { return 0; }
"""


def test_header_spells_unimplemented_for_c(tmp_path):
    """`@unimplemented("why")` is yasc: the C header says __yasc_unimplemented("why"),
    which it defines -- tcc's own attribute, else a deprecation saying it is
    unimplemented (gcc, clang), else nothing.  A bare `@` once reached C."""
    proc = _module(tmp_path, UNIMPL_MODULE, f"-fmodule-header={tmp_path / 'inc'}")
    assert proc.returncode == 0 and not proc.stderr, proc.stderr
    text = (tmp_path / "inc" / "stub.h").read_text()
    assert '__yasc_unimplemented("not written yet") long later(const char * s) __attribute__((__nonnull__(1)));' in text, text
    assert '__yasc_unimplemented("") int bare(void);' in text, text
    assert "#define __yasc_unimplemented(why)" in text, text
    assert "@" not in text.split("#pragma yasc import stub", 1)[1], text
    (tmp_path / "user.c").write_text("#include <stub.h>\nint use(void) { return (int)later(\"x\") + bare(); }\n")
    r = subprocess.run([TCC, "-ccompat", "-nostdinc", f"-I{tmp_path / 'inc'}", "-fsyntax-only",
                        str(tmp_path / "user.c")], capture_output=True, text=True)
    assert r.returncode == 0 and "'later' is not implemented: not written yet" in r.stderr, r.stderr
    if shutil.which("arm-none-eabi-gcc"):
        r = subprocess.run(["arm-none-eabi-gcc", "-std=c99", "-Wall", "-Wextra", "-pedantic",
                            f"-I{tmp_path / 'inc'}", "-fsyntax-only", str(tmp_path / "user.c")],
                           capture_output=True, text=True)
        assert r.returncode == 0 and "deprecated: unimplemented: not written yet" in r.stderr, r.stderr


CAPI_MODULE = """module capi export public {
  int run(const char *p, const char *@(view, c_api(char *const)) argv[]);
  int sub(inout char **optionp, char *@(view, c_api(char *const)) tokens[]);
  long conv(const char *s, out const char *@(borrows(s), c_api(char *)) *?endptr);
  const char *?@(borrows(static), c_api(char *)) err(void);
  struct ent { const char *@(c_api(char *)) name; int n; };
  extern const char *@(c_api(char *)) gname;
}
int run(const char *p, const char *@(view, c_api(char *const)) argv[]) { return p == argv[0]; }
int sub(inout char **optionp, char *@(view, c_api(char *const)) tokens[]) { *optionp = tokens[0]; return 0; }
long conv(const char *s, out const char *@(borrows(s), c_api(char *)) *?endptr) { if (endptr) *endptr = s; return 0; }
const char *?@(borrows(static), c_api(char *)) err(void) { return "x"; }
const char *@(c_api(char *)) gname = "g";
"""

CAPI_TEXT = """\
int run(const char * p, char * const argv[]) __attribute__((__nonnull__(1, 2)));
int sub(char * * optionp, char * const tokens[]) __attribute__((__nonnull__(1, 2)));
long conv(const char * s, char * * endptr) __attribute__((__nonnull__(1)));
char * err(void);
#ifndef __yasc_def_capi_ent
#define __yasc_def_capi_ent
struct ent {
  char * name;
  int n;
};
#endif
extern char * gname;
"""


def test_header_spells_c_api_as_its_type(tmp_path):
    """c_api(T) is what C sees in place of everything to its left in the
    declarator: the C header writes T there, as written (no `in` const for
    that parameter), and none of the word reaches C"""
    proc = _module(tmp_path, CAPI_MODULE, f"-fmodule-header={tmp_path / 'inc'}")
    assert proc.returncode == 0, proc.stderr
    text = (tmp_path / "inc" / "capi.h").read_text()
    assert CAPI_TEXT in text, text
    assert "c_api" not in text, text
    if shutil.which("arm-none-eabi-gcc"):
        (tmp_path / "user.c").write_text(
            "#include <capi.h>\n"
            "int use(char **argv) { char *e; struct ent n = {err(), 0}; conv(\"1\", &e);\n"
            "  return run(\"x\", argv) + sub(argv, argv) + *gname + *n.name; }\n")
        r = subprocess.run(["arm-none-eabi-gcc", "-std=c99", "-Wall", "-Wextra", "-pedantic", "-Werror",
                            f"-I{tmp_path / 'inc'}", "-fsyntax-only", str(tmp_path / "user.c")],
                           capture_output=True, text=True)
        assert r.returncode == 0, r.stderr


CAPI_CALLBACK_MODULE = """module cb export public {
  struct dirent { int d; };
  int scandir(char *path, int (*?sel)(struct dirent *),
              int (*?compar)(struct dirent *@(c_api(const struct dirent *)) *a,
                             struct dirent *@(c_api(const struct dirent *)) *b));
  int alphasort(struct dirent *@(c_api(const struct dirent *)) *a,
                struct dirent *@(c_api(const struct dirent *)) *b);
}
int scandir(char *path, int (*?sel)(struct dirent *),
            int (*?compar)(struct dirent *@(c_api(const struct dirent *)) *a,
                           struct dirent *@(c_api(const struct dirent *)) *b)) { return path && sel && compar; }
int alphasort(struct dirent *@(c_api(const struct dirent *)) *a,
              struct dirent *@(c_api(const struct dirent *)) *b) { return a == nullptr || b == nullptr; }
int self(void) { return scandir(".", nullptr, alphasort); }
"""


def test_header_c_api_in_callback(tmp_path):
    """c_api(T) in a callback's parameter list: T in the C header, so POSIX's
    scandir/alphasort are what C sees, and alphasort fits the callback"""
    proc = _module(tmp_path, CAPI_CALLBACK_MODULE, f"-fmodule-header={tmp_path / 'inc'}")
    assert proc.returncode == 0, proc.stderr
    text = " ".join((tmp_path / "inc" / "cb.h").read_text().split()).replace("* *", "**")
    assert ("int scandir(char const * path, int(* sel) (struct dirent const *), "
            "int(* compar) (const struct dirent ** a, const struct dirent ** b))") in text, text
    assert "int alphasort(const struct dirent ** a, const struct dirent ** b)" in text, text
    assert "c_api" not in text, text
    (tmp_path / "user.c").write_text(
        "#include <cb.h>\n"
        "int use(void);\n"
        "static int cmp(const struct dirent **a, const struct dirent **b) { return (*a)->d - (*b)->d; }\n"
        "static int pick(const struct dirent *e) { return e->d; }\n"
        "int use(void) { return scandir(\".\", pick, alphasort) + scandir(\".\", nullptr, cmp); }\n")
    cc = [[str(TCC), "-std=c23", "-Werror"]]
    if shutil.which("arm-none-eabi-gcc"):
        cc.append(["arm-none-eabi-gcc", "-std=c2x", "-Wall", "-Wextra", "-pedantic", "-Werror"])
    for c in cc:
        r = subprocess.run([*c, f"-I{tmp_path / 'inc'}", "-fsyntax-only", str(tmp_path / "user.c")],
                           capture_output=True, text=True)
        assert r.returncode == 0, (c[0], r.stderr)


VOID_ARRAY_MODULE = """module va export public {
  long rd(int fd, out void buf[?n], unsigned n);
  int sum(void s[n], unsigned n);
  int keep(int a[4]);
}
long rd(int fd, out void buf[?n], unsigned n) { return fd + (long)n + (buf != nullptr); }
int sum(void s[n], unsigned n) { return s != nullptr && n; }
int keep(int a[4]) { return a[0]; }
"""


def test_header_void_array_is_a_pointer(tmp_path):
    """C has no array of void: a yasc `void buf[?n]` parameter is `void *buf`
    in the C header (const for `in`); other arrays stay arrays"""
    proc = _module(tmp_path, VOID_ARRAY_MODULE, f"-fmodule-header={tmp_path / 'inc'}")
    assert proc.returncode == 0, proc.stderr
    text = (tmp_path / "inc" / "va.h").read_text()
    assert "long rd(int fd, void * buf, unsigned n);" in text, text
    assert "int sum(void const * s, unsigned n) __attribute__((__nonnull__(1)));" in text, text
    assert "int keep(int const a[4]) __attribute__((__nonnull__(1)));" in text, text
    if shutil.which("arm-none-eabi-gcc"):
        (tmp_path / "user.c").write_text("#include <va.h>\n")
        r = subprocess.run(["arm-none-eabi-gcc", "-std=c99", "-Wall", "-Wextra", "-pedantic", "-Werror",
                            f"-I{tmp_path / 'inc'}", "-fsyntax-only", str(tmp_path / "user.c")],
                           capture_output=True, text=True)
        assert r.returncode == 0, r.stderr


@pytest.mark.parametrize("decl, why", [
    ("extern const char *@(c_api(char *)) a, *b;", "declarator list"),
    ("struct two { const char *@(c_api(char *)) a, *b; };", "declarator list"),
])
def test_header_c_api_without_a_c_form(tmp_path, decl, why):
    proc = _module(tmp_path, f"module bad export public {{\n  {decl}\n}}\n", f"-fmodule-header={tmp_path / 'inc'}")
    assert proc.returncode != 0 and why in proc.stderr, proc.stderr


def test_header_unchanged_keeps_its_time(tmp_path):
    import os

    assert _header_module(tmp_path).returncode == 0
    h = tmp_path / "inc" / "net" / "socket.h"
    os.utime(h, ns=(1_000_000_000, 1_000_000_000))
    assert _module(tmp_path, HEADER_MODULE.replace("f * 0.5f", "f / 2.0f"),
                   f"-fmodule-header={tmp_path / 'inc'}").returncode == 0
    assert h.stat().st_mtime_ns == 1_000_000_000


def test_header_only_for_modules(tmp_path):
    assert _module(tmp_path, "int f(void) { return 1; }\n", f"-fmodule-header={tmp_path / 'inc'}").returncode == 0
    assert not (tmp_path / "inc").exists()


def test_header_rejects_defer_in_static_inline(tmp_path):
    body = "module a;\nextern void note(int);\nexport public {\n  static inline void f(int v) { defer note(v); note(0); }\n}\n\n"
    assert _error(_yasc(tmp_path, body, f"-fmodule-header={tmp_path / 'inc'}")) == (
        "-fmodule-header: an exported static inline function uses 'defer', which C does not have"
    )
    # without a C header it is fine: importers are yasc
    proc = _yasc(tmp_path, body)
    assert proc.returncode == 0 and not proc.stderr, proc.stderr


# ---------------------------------------------------------------------------
# examples/yasc_modules (the run-time test is test_qemu.py::test_yasc_modules_example)

EXAMPLE = CURRENT_DIR.parent.parent / "examples" / "yasc_modules"


@pytest.mark.skipif(shutil.which("make") is None or shutil.which("awk") is None, reason="needs make and awk")
def test_example_makefile(tmp_path):
    """The example's own Makefile: `make modules` builds both modules in order
    under -j, with their interfaces and C headers."""
    work = tmp_path / "ex"
    shutil.copytree(EXAMPLE, work)
    proc = subprocess.run(["make", "-j8", "-C", str(work), "modules", f"TCC={TCC}"], capture_output=True, text=True)
    assert proc.returncode == 0, proc.stdout + proc.stderr
    compiles = [line.split(" -o ")[1].split()[0] for line in proc.stdout.splitlines() if " -c " in line]
    assert compiles == ["vec.o", "shapes.o"]
    for f in ("lib/vec.ymi", "shapes.ymi", "include/lib/vec.h", "include/shapes.h"):
        assert (work / f).is_file(), f
    assert _load_ymi(work / "shapes.ymi")["imports"] == ["lib.vec"]
    assert "#include <lib/vec.h>" in (work / "include" / "shapes.h").read_text()


# ---------------------------------------------------------------------------
# Step 6: regular C behind a module is unchecked too


def test_import_brings_unchecked_c(tmp_path):
    (tmp_path / "legacy.h").write_text("typedef void legacy_t;\nvoid *c_alloc(unsigned n);\nchar *c_name(void);\n")
    _ok(_cc(tmp_path, "a", "module a;\n"
                           "#include \"legacy.h\"\n"
                           "export public {\n"
                           "  inout char *borrows(static) a_view(void);\n"
                           "  void a_release(legacy_t *?owned p);\n"
                           "}\n"
                           "\n"))
    proc = _cc(tmp_path, "m", "import a *;\nvoid f(void) {\n  char *owned p = c_alloc(1);\n"
               "  char *owned q = a_view();\n  a_release(move(p)); a_release(move(q)); }\n")
    assert proc.returncode == 0, proc.stderr
    # c_alloc comes from the module's C header: unchecked; a_view is the
    # module's own (yasc) view: checked
    warnings = [l for l in proc.stderr.splitlines() if "warning: " in l]
    assert len(warnings) == 1 and "m.c:5:" in warnings[0] and "owns nothing" in warnings[0], proc.stderr


# ---------------------------------------------------------------------------
# Namespaces: `import M;` names M's exports M.name, `import M as c;` c.name,
# `import M *;` plain name.  The C symbols keep the plain names.

NS_GEOM = (
    "module lib.geom export public {\n"
    "  typedef struct pt { int x, y; } pt_t;\n"
    "  enum axis { AX, AY };\n"
    "  int count;\n"
    "  pt_t pt_add(pt_t a, pt_t b);\n"
    "  static inline int pt_get(pt_t p, enum axis a) { return a == AX ? p.x : p.y; }\n"
    "}\n"
    "\n"
    "pt_t pt_add(pt_t a, pt_t b) { pt_t r = {a.x + b.x, a.y + b.y}; count++; return r; }\n"
)


def _ns(tmp_path):
    _ok(_cc(tmp_path, "geom", NS_GEOM))


@pytest.mark.parametrize(
    "body",
    [
        # the module's name, dotted as written
        "import lib.geom;\nint f(void) { lib.geom.pt_t p = {1, 2}; struct lib.geom.pt q = p;\n"
        "  enum lib.geom.axis a = lib.geom.AY; return lib.geom.pt_get(lib.geom.pt_add(p, q), a) + lib.geom.count; }\n",
        # a short name
        "import lib.geom as g;\nint f(void) { g.pt_t p = {1, 2}; struct g.pt q = p;\n"
        "  enum g.axis a = g.AY; return g.pt_get(g.pt_add(p, q), a) + g.count; }\n",
        # the plain names
        "import lib.geom *;\nint f(void) { pt_t p = {1, 2}; struct pt q = p;\n"
        "  enum axis a = AY; return pt_get(pt_add(p, q), a) + count; }\n",
        # file scope, and two names for one module
        "import lib.geom;\nimport lib.geom as g;\nstatic g.pt_t origin;\n"
        "lib.geom.pt_t f(g.pt_t p) { return lib.geom.pt_add(p, origin); }\n",
    ],
    ids=["qualified", "alias", "star", "file_scope"],
)
def test_namespace_access(tmp_path, body):
    _ns(tmp_path)
    proc = _cc(tmp_path, "m", body + "int f2(void);\n", "-Wno-missing-prototypes", "-Wno-sign-conversion")
    assert proc.returncode == 0 and "error" not in proc.stderr, proc.stderr


@pytest.mark.skipif(NM is None, reason="needs arm-none-eabi-nm")
def test_namespace_keeps_c_symbols(tmp_path):
    _ns(tmp_path)
    # the importer's own static `count` and lib.geom's count are two symbols
    _ok(_cc(tmp_path, "m", "import lib.geom as g;\nstatic int count = 1;\n"
            "int f(void);\nint f(void) { g.pt_t p = {count, 2}; return g.pt_add(p, p).x + g.count; }\n"))
    out = subprocess.run([NM, str(tmp_path / "m.o")], capture_output=True, text=True, check=True).stdout
    syms = sorted(" ".join(line.split()[-2:]) for line in out.splitlines())
    assert syms == ["T f", "U count", "U pt_add", "d count"], out


@pytest.mark.parametrize(
    "body, message",
    [
        ("import lib.geom;\nint f(void) { return count; }\n",
         "'count' undeclared: module lib.geom exports it, write lib.geom.count"),
        ("import lib.geom as g;\nint f(void) { pt_t p = {1, 2}; return p.x; }\n",
         "'pt_t' undeclared: module lib.geom exports it, write g.pt_t"),
        ("import lib.geom as g;\nint f(void) { return g.nosuch; }\n", "module 'lib.geom' has no export 'nosuch'"),
        ("import lib.geom;\nint f(void) { return lib.geom; }\n", "'lib.geom' names a module: write lib.geom.NAME"),
        ("import lib.geom;\nint f(void) { return lib.x; }\n", "no module 'lib' is imported"),
        ("import lib.geom as g;\nimport other as g;\n", "'g' already names module 'lib.geom'"),
        ("import lib.geom as;\n", "a name after 'as' expected"),
        ("import lib.geom as g *;\n", "';' after the module name expected"),
        # the importer's global is the same C symbol as the export
        ("import lib.geom as g;\nint count = 5;\n",
         "'count' is also the C symbol of lib.geom.count, an export of an imported module: rename it or make it static"),
    ],
)
def test_namespace_errors(tmp_path, body, message):
    _ns(tmp_path)
    _ok(_cc(tmp_path, "other", "module other export public {\n  int o;\n}\n\n"))
    assert _error(_cc(tmp_path, "m", body)) == message


def test_namespace_two_star_modules(tmp_path):
    _ok(_cc(tmp_path, "a", "module a export public {\n  int same(void);\n  int only_a(void);\n}\n\n"))
    _ok(_cc(tmp_path, "b", "module b export public {\n  int same(void);\n}\n\n"))
    # each by its module's name is fine; plain, the shared one is ambiguous
    _ok(_cc(tmp_path, "m", "import a *;\nimport b *;\nimport a;\nimport b;\n"
            "int f(void);\nint f(void) { return a.same() + b.same() + only_a(); }\n"))
    assert _error(_cc(tmp_path, "m", "import a *;\nimport b *;\nint f(void);\nint f(void) { return same(); }\n")) == (
        "'same' is exported by more than one module imported with '*' or a name list: write which (MODULE.same)")


def test_namespace_importer_names_are_its_own(tmp_path):
    # the importer may reuse every name a module exports for types, tags and
    # locals; a variable named like a module hides it; members are members
    _ns(tmp_path)
    _ok(_cc(tmp_path, "m",
            "import lib.geom as g;\nimport lib.geom;\n"
            "typedef long pt_t;\nstruct pt { char c; };\nenum { AX = 9 };\n"
            "struct holder { struct g.pt g; int lib; };\n"
            "int f(struct holder *h);\n"
            "int f(struct holder *h) { pt_t count = AX; struct holder g = *h; int pt_add = 1;\n"
            "  return (int)count + g.g.x + h->g.y + h->lib + pt_add + lib.geom.AY; }\n"))
    # `import M *` names hide nothing the file declares itself
    _ok(_cc(tmp_path, "m", "import lib.geom *;\nstruct pt { char c; };\nint f(struct pt *p);\n"
            "int f(struct pt *p) { pt_t q = {p->c, 0}; return q.x; }\n"))


def test_namespace_loaded_but_not_imported(tmp_path):
    _ns(tmp_path)
    _ok(_cc(tmp_path, "shapes", "module shapes;\n"
                                "import lib.geom as g;\n"
                                "export public {\n"
                                "  typedef struct rect { g.pt_t lo, hi; } rect_t;\n"
                                "}\n"
                                "\n"))
    d = _load_ymi(tmp_path / "shapes.ymi")
    assert d["text"] == "typedef struct shapes.rect { lib.geom.pt_t lo , hi ; } shapes.rect_t ;"
    # rect's members are lib.geom.pt_t; using them needs no import
    _ok(_cc(tmp_path, "m", "import shapes;\nint f(shapes.rect_t r);\nint f(shapes.rect_t r) { return r.lo.x; }\n"))
    assert _error(_cc(tmp_path, "m", "import shapes;\nint f(void) { lib.geom.pt_t p = {1, 2}; return p.x; }\n")) == (
        "no module 'lib' is imported")


def test_namespace_methods(tmp_path):
    _ok(_cc(tmp_path, "vec", "module vec export public {\n"
                             "  struct vec {\n"
                             "    int n;\n"
                             "    int len2(const struct vec *self) { return self->n * 2; }\n"
                             "    struct vec make(int n) { return (struct vec){n}; }\n"
                             "  };\n"
                             "}\n"
                             "\n"))
    for body in (
        "import vec;\nint f(void) { struct vec.vec v = vec.vec.make(3); return v.len2() + vec.vec__len2(&v); }\n",
        "import vec as V;\nint f(void) { struct V.vec v = V.vec.make(3); return v.len2(); }\n",
        "import vec *;\nint f(void) { struct vec v = vec.make(3); return v.len2() + vec__len2(&v); }\n",
    ):
        _ok(_cc(tmp_path, "m", "int f(void);\n" + body))


def test_namespace_c_header_plain(tmp_path):
    # the C header knows only C names, however the module's source spelled them
    _ns(tmp_path)
    inc = tmp_path / "inc"
    _ok(_cc(tmp_path, "shapes", "module shapes;\n"
                                "import lib.geom as g;\n"
                                "export public {\n"
                                "  typedef struct rect { g.pt_t lo, hi; } rect_t;\n"
                                "  static inline g.pt_t corner(rect_t r) { return g.pt_add(r.lo, r.hi); }\n"
                                "}\n"
                                "\n",
            f"-fmodule-header={inc}"))
    text = (inc / "shapes.h").read_text()
    assert "#include <lib/geom.h>" in text
    assert "typedef struct rect {\n  pt_t lo, hi;\n} rect_t;" in text
    assert "static inline pt_t corner(rect_t r) {\n  return pt_add(r.lo, r.hi);\n}" in text


@pytest.mark.parametrize("opt", ["-O0", "-O1", "-O2", "-Os"])
def test_namespace_star_in_a_module_at_every_level(tmp_path, opt):
    # -O2 compiles some bodies after the unit's end (deferred, late
    # re-optimization): the `*` names still resolve there
    _ok(_cc(tmp_path, "st", "module st export public {\n  typedef unsigned short u16_t;\n}\n\n"))
    _ok(_cc(tmp_path, "bs", "module bs;\n"
                            "import st *;\n"
                            "export public {\n"
                            "  u16_t swap(u16_t x);\n"
                            "  inline u16_t twice(u16_t x) { u16_t y = swap(x); return swap(y); }\n"
                            "}\n"
                            "\n"
                            "u16_t swap(u16_t x) { return cast<trunc(u16_t)>((x << 8) | (x >> 8)); }\n", opt))
    _ok(_cc(tmp_path, "m", "import bs;\nimport st *;\nu16_t f(u16_t x);\nu16_t f(u16_t x) { return bs.twice(x); }\n", opt))


def test_namespace_module_deps(tmp_path):
    (tmp_path / "a.c").write_text("#pragma yasc\nmodule app;\nimport lib.geom as g;\nimport shapes *;\nimport x;\nimport y: p, q;\n")
    assert _deps(tmp_path, "a") == "module app\nimport lib.geom\nimport shapes\nimport x\nimport y\n"


# `import M: x, y;`: a narrower * (docs/yasc/modules.md, "Namespaces")


def test_import_only_plain_and_qualified(tmp_path):
    # the listed names come plainly, the rest is still spelled a.x
    _ok(_cc(tmp_path, "a", "module a export public {\n  int same(void);\n  int only_a(void);\n}\n\n"))
    _ok(_cc(tmp_path, "m", "import a: only_a;\nint f(void);\n"
            "int f(void) { return only_a() + a.same(); }\n"))


def test_import_only_a_name_called_only(tmp_path):
    # `only` is no word of the import (it was until 2026-11-30): an export named so is a name
    _ok(_cc(tmp_path, "a", "module a export public {\n  int only(void);\n}\n\n"))
    _ok(_cc(tmp_path, "m", "import a: only;\nint f(void);\nint f(void) { return only(); }\n"))


@pytest.mark.parametrize(
    "body, message",
    [
        ("import a: nope;\nint f(void);\nint f(void) { return 0; }\n",
         "module 'a' has no export 'nope'"),
        ("import a:;\n", "a name after ':' or ',' expected"),
        ("import a: same, ;\n", "a name after ':' or ',' expected"),
        ("import a as x: same;\n", "';' after the module name expected"),
        ("import a *: same;\n", "';' after the module name expected"),
        ("import a only same;\n", "';' after the module name expected"),
        ("module m;\nexport public {\n  import a: nope;\n}\n", "module 'a' has no export 'nope'"),
    ],
)
def test_import_only_errors(tmp_path, body, message):
    _ok(_cc(tmp_path, "a", "module a export public {\n  int same(void);\n}\n\n"))
    assert _error(_cc(tmp_path, "m", body)) == message


def test_import_only_not_listed(tmp_path):
    # the note says which import left it out, and offers the qualified spelling
    _ok(_cc(tmp_path, "a", "module a export public {\n  int same(void);\n  int listed(void);\n}\n\n"))
    assert _error(_cc(tmp_path, "m", "import a: listed;\nint f(void);\n"
            "int f(void) { return same(); }\n")) == (
        "'same' undeclared: module a exports it, but this file's 'import a:' "
        "does not list it: write a.same")


def test_import_only_two_modules(tmp_path):
    # plain, the shared name is as ambiguous as under two `*`s
    _ok(_cc(tmp_path, "a", "module a export public {\n  int same(void);\n}\n\n"))
    _ok(_cc(tmp_path, "b", "module b export public {\n  int same(void);\n}\n\n"))
    assert _error(_cc(tmp_path, "m", "import a: same;\nimport b: same;\nint f(void);\n"
            "int f(void) { return same(); }\n")) == (
        "'same' is exported by more than one module imported with '*' or a name list: write which (MODULE.same)")


def test_import_only_with_a_wider_import(tmp_path):
    # one import of the module without a list opens its plain names: the wider rule
    _ok(_cc(tmp_path, "a", "module a export public {\n  int same(void);\n}\n\n"))
    _ok(_cc(tmp_path, "m", "import a: same;\nimport a;\nint f(void);\n"
            "int f(void) { return same(); }\n"))


# `module NAME;`: the compiler names its C header (docs/yasc/modules.md,
# "C code calling a module")


def test_module_header_private_dir(tmp_path):
    # -fmodule-header-private=DIR2 away from DIR moves the file: the build -I's
    # DIR2, so an importer still writes the plain name under it
    inc = tmp_path / "inc"
    internal = tmp_path / "internal"
    _ok(_cc(tmp_path, "p", "module a.b export {\n  int f(void);\n}\n\n",
            f"-fmodule-header={inc}", f"-fmodule-header-private={internal}"))
    assert (internal / "a" / "__b.h").exists()
    assert not (inc / "a" / "b.h").exists()


def test_module_header_private_under_the_public_tree(tmp_path):
    # -fmodule-header-private=DIR/private is the same tree: an importer reaches
    # it through the one -I DIR, so it writes <private/a/__b.h>
    inc = tmp_path / "inc"
    _ok(_cc(tmp_path, "p", "module a.b export {\n  int f(void);\n}\n\n",
            f"-fmodule-header={inc}", f"-fmodule-header-private={inc}/private"))
    assert (inc / "private" / "a" / "__b.h").exists()
    _ok(_cc(tmp_path, "m", "module m;\nimport a.b;\nexport public {\n  int g(void);\n}\n\n",
            f"-fmodule-header={inc}"))
    assert "#include <private/a/__b.h>" in (inc / "m.h").read_text()


def test_module_header_private_without_the_option(tmp_path):
    # without the option the word still decides: the default is the `private/`
    # subdirectory of -fmodule-header=DIR, named __NAME.h
    inc = tmp_path / "inc"
    _ok(_cc(tmp_path, "r", "module e.f export {\n  int f(void);\n}\n\n",
            f"-fmodule-header={inc}"))
    assert (inc / "private" / "e" / "__f.h").exists()
    assert not (inc / "e" / "f.h").exists()


def test_module_header_public_keeps_its_dir(tmp_path):
    # `module NAME;` installs it: -fmodule-header=DIR writes DIR/c/d.h
    inc = tmp_path / "inc"
    _ok(_cc(tmp_path, "q", "module c.d export public {\n  int f(void);\n}\n\n",
            f"-fmodule-header={inc}"))
    assert (inc / "c" / "d.h").exists()


def test_module_header_private_is_the_default(tmp_path):
    # no word is `module NAME;`: the header is internal, and an
    # importer's header writes it as such
    inc = tmp_path / "inc"
    _ok(_cc(tmp_path, "d", "module g.h export {\n  int f(void);\n}\n\n",
            f"-fmodule-header={inc}"))
    assert (inc / "private" / "g" / "__h.h").exists()
    assert not (inc / "g" / "h.h").exists()
    _ok(_cc(tmp_path, "m", "module m;\nimport g.h;\nexport public {\n  int g(void);\n}\n\n",
            f"-fmodule-header={inc}"))
    assert "#include <private/g/__h.h>" in (inc / "m.h").read_text()


# `export public { ... }` + `export private { ... }`: two C headers, the
# internal one including the installed one (docs/yasc/modules.md)
def test_module_two_export_blocks(tmp_path):
    inc = tmp_path / "inc"
    _ok(_cc(tmp_path, "q", "module q.r export public {\n  int qf(void);\n}\n\nint qf(void) { return 1; }\n",
            f"-fmodule-header={inc}"))
    _ok(_cc(tmp_path, "s", "module s;\nexport private {\n  int sf(void);\n}\n\nint sf(void) { return 2; }\n",
            f"-fmodule-header={inc}"))
    _ok(_cc(tmp_path, "a", "module a.b;\n"
            "export public {\n  import q.r;\n  struct pt { int x, y; };\n  int pub_f(struct pt p);\n}\n"
            "export private {\n  import s;\n  struct cfg { int lvl; };\n  int priv_g(struct cfg *c, struct pt p);\n}\n\n"
            "int pub_f(struct pt p) { return p.x + p.y; }\n"
            "int priv_g(struct cfg *c, struct pt p) { return c->lvl * pub_f(p); }\n",
            f"-fmodule-header={inc}"))
    pub = (inc / "a" / "b.h").read_text()
    priv = (inc / "private" / "a" / "__b.h").read_text()
    assert "int pub_f(struct pt p);" in pub and "priv_g" not in pub and "struct cfg" not in pub
    assert "#include <q/r.h>" in pub and "s.h" not in pub
    assert "#include <a/b.h>" in priv and "#include <private/__s.h>" in priv
    assert "struct cfg {" in priv and "priv_g(" in priv and "pub_f" not in priv
    assert "YASC_MODULE_A_B_PRIVATE_H" in priv
    d = _load_ymi(tmp_path / "a" / "b.ymi")
    assert (d["private"], d["has_private"]) == (0, 1)
    assert "pub_f" in d["c_text"] and "priv_g" in d["c_text_priv"]
    # a C caller of the internal header sees both
    (tmp_path / "c.c").write_text("#include <private/a/__b.h>\n"
                                  "int main(void) { struct cfg c = {2}; struct pt p = {1, 2}; return priv_g(&c, p) + qf() + sf(); }\n")
    _ok(subprocess.run([str(TCC), *INCLUDE_FLAGS, "-c", "-I", str(inc), str(tmp_path / "c.c"), "-o", str(tmp_path / "c.o")],
                       capture_output=True, text=True))
    # a yasc importer sees both levels
    _ok(_cc(tmp_path, "u", "import a.b *;\nint u(void) { struct cfg c = {2}; struct pt p = {1, 2}; return priv_g(&c, p) + pub_f(p); }\n"))


def test_module_two_blocks_private_first(tmp_path):
    inc = tmp_path / "inc"
    _ok(_cc(tmp_path, "m", "module m export private {\n  struct s;\n  int g(struct s *p);\n}\n"
            "export public {\n  struct s;\n  int f(struct s *p);\n}\n\n"
            "int f(struct s *p) { return p != nullptr; }\nint g(struct s *p) { return f(p); }\n",
            f"-fmodule-header={inc}"))
    assert "int f(" in (inc / "m.h").read_text()
    assert "int g(" in (inc / "private" / "__m.h").read_text()




def test_declared_names_are_not_uses(tmp_path):
    # a member or a parameter spelled like a private typedef or enumerator
    _ok(_cc(tmp_path, "a", "module a;\nenum hid { HID_A, HID_B };\ntypedef int hidt;\ntypedef int T;\n"
            "export public {\n  struct s7 { int HID_A; int y, hidt; int T : 3; };\n"
            "  inline int get(struct s7 *p, int hidt, int HID_B) { return p->y + p->hidt + p->T + hidt + HID_B; }\n"
            "  inline int m(struct s7 *p) { return p->HID_A; }\n"
            "  int f(int T, void (*HID_A)(int hidt));\n  struct s8 { int (*hidt)(void); };\n}\n\n"))
    _ok(_cc(tmp_path, "u", "import a *;\nint g(void) { struct s7 v = {1, 2, 3}; v.T = 1; return get(&v, 1, 2) + m(&v); }\n"))
    # a use still is one
    for body in ("  struct q { int a[HID_B]; };\n", "  struct q { int a : HID_B; };\n",
                 "  struct q { int a : 2 * HID_B; };\n", "  int f(int a[HID_B]);\n"):
        proc = _cc(tmp_path, "b", "module b;\nenum hid { HID_A, HID_B };\nexport public {\n" + body + "}\n")
        assert _error(proc) == "an exported declaration uses 'HID_B' of a private enum: export the enum", body
    for body in ("  struct q { T a; };\n", "  int f(T);\n", "  int f(const T);\n", "  int f(int a, T);\n",
                 "  void f(int a[sizeof(T)]);\n"):
        proc = _cc(tmp_path, "b", "module b;\ntypedef int T;\nexport public {\n" + body + "}\n")
        assert _error(proc) == "an exported declaration uses the private typedef 'T': export it", body


def test_interface_of_a_compile_to_dev_null(tmp_path):
    # nothing can be written beside /dev/null: the interfaces built on the way
    # go to a directory of the run's own, which goes with it
    (tmp_path / "a").mkdir()
    (tmp_path / "a" / "b.yc").write_text("#pragma yasc\nmodule a.b;\nexport public { int g(void); }\n"
                                         "int g(void) { return 1; }\n")
    (tmp_path / "m.yc").write_text("import a.b;\nint f(void);\nint f(void) { return a.b.g(); }\n")
    scratch = tmp_path / "scratch"
    scratch.mkdir()
    proc = subprocess.run([str(TCC), *INCLUDE_FLAGS, "-c", "m.yc", "-o", os.devnull], cwd=tmp_path,
                          env={**os.environ, "TMPDIR": str(scratch)}, capture_output=True, text=True)
    _ok(proc)
    assert list(scratch.iterdir()) == []
    assert list(tmp_path.rglob("*.ymi")) == []


@pytest.mark.parametrize("own_blocks", [True, False], ids=["x-has-macros", "x-has-none"])
def test_macros_of_modules_first_loaded_quietly(tmp_path, own_blocks):
    # z's `#include "x.h"` loads x, and y which x imports, for their types
    # only; `import x` then owes the importer both modules' macros
    block = "#pragma yasc c_header begin\n#define {0}_MAC {1}\n#pragma yasc c_header end\n"
    _ok(_cc(tmp_path, "y", "module y;\n" + block.format("Y", 5) + "export { constexpr int yk = 1; }\n"))
    _ok(_cc(tmp_path, "x", "module x;\n" + (block.format("X", 7) if own_blocks else "") +
            "export { import y; constexpr int xk = 2; }\n"))
    (tmp_path / "x.h").write_text("#pragma yasc import x\n")
    _ok(_cc(tmp_path, "z", f'module z;\n#include "{tmp_path / "x.h"}"\nexport {{ constexpr int zk = 3; }}\n'))
    body = "import z;\nimport x;\n#if !defined(Y_MAC) || Y_MAC != 5\n#error no Y_MAC\n#endif\n"
    if own_blocks:
        body += "#if !defined(X_MAC) || X_MAC != 7\n#error no X_MAC\n#endif\n"
    _ok(_cc(tmp_path, "t", body + "int f(void);\nint f(void) { return 0; }\n"))
