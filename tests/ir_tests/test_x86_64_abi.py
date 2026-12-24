"""SysV ABI interop of x86_64-tcc with the host gcc (docs/plans/x86_64_target.md).

Each pair is a callee file and a caller file.  The reference is both built by
gcc; then tcc builds one side, gcc the other (and tcc both), at -O0/-O1/-O2,
and the output must match.  That checks struct arguments (eightbyte classes,
registers running out), struct returns in one and two registers, and varargs
(scalars and structs, a va_list handed on) against a second implementation.

x86_64_abi/: callee.c/caller.c, rcallee.c/rcaller.c and the headers were
generated (21 struct shapes); vs.c/vsmain.c and va2.c/va2main.c are varargs;
asmfn.c/asmmain.c are inline asm (AT&T) functions and their caller; cx.c/cxmain.c
_Complex arguments and results (float/double/integer, past the registers);
half.c/halfmain.c _Float16 and __bf16.
Runs only with --target=x86_64.
"""
import shutil
import subprocess
from pathlib import Path

import pytest

from tcc_target import IS_X86_64, TARGET_COMPILER, TARGET_RUNTIME, X86_64_FLAGS

ABI = Path(__file__).resolve().parent / "x86_64_abi"
PAIRS = [("callee", "caller"), ("rcallee", "rcaller"), ("vs", "vsmain"), ("va2", "va2main"), ("asmfn", "asmmain"),
         ("cx", "cxmain"), ("ld", "ldmain"), ("al", "almain"), ("x87asm", "x87asmmain"), ("vla", "vlamain"),
         ("half", "halfmain")]
LEVELS = ["-O0", "-O1", "-O2"]
MODES = ["tcc-callee", "tcc-caller", "tcc-both"]

pytestmark = pytest.mark.skipif(not IS_X86_64 or not shutil.which("gcc"),
                                reason="x86_64 target and a host gcc only")


def _run(cmd, cwd):
    r = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True, timeout=120)
    assert r.returncode == 0, f"{' '.join(map(str, cmd))}\n{r.stdout}{r.stderr}"
    return r.stdout


def _gcc_obj(src, out, cwd):
    _run(["gcc", "-w", "-c", str(ABI / f"{src}.c"), "-I", str(ABI), "-o", str(out)], cwd)


def _tcc_obj(src, out, level, cwd):
    _run([str(TARGET_COMPILER), *X86_64_FLAGS, f"-I{ABI}", "-ccompat", "-w", level, "-c",
          str(ABI / f"{src}.c"), "-o", str(out)], cwd)


@pytest.mark.parametrize("pair", PAIRS, ids=[p[0] for p in PAIRS])
@pytest.mark.parametrize("mode", MODES)
@pytest.mark.parametrize("level", LEVELS, ids=[lv[1:] for lv in LEVELS])
def test_x86_64_abi(pair, mode, level, tmp_path):
    callee, caller = pair
    _gcc_obj(callee, tmp_path / "g_callee.o", tmp_path)
    _gcc_obj(caller, tmp_path / "g_caller.o", tmp_path)
    _run(["gcc", "g_callee.o", "g_caller.o", "-o", "ref"], tmp_path)
    want = _run([str(tmp_path / "ref")], tmp_path)

    _tcc_obj(callee, tmp_path / "t_callee.o", level, tmp_path)
    _tcc_obj(caller, tmp_path / "t_caller.o", level, tmp_path)
    objs = {"tcc-callee": ["t_callee.o", "g_caller.o"],
            "tcc-caller": ["g_callee.o", "t_caller.o"],
            "tcc-both": ["t_callee.o", "t_caller.o"]}[mode]
    _run(["gcc", *objs, str(TARGET_RUNTIME), "-o", "mix"], tmp_path)
    assert _run([str(tmp_path / "mix")], tmp_path) == want


def test_glibc_cdefs_keeps_attributes(tmp_path):
    # glibc 2.39's <sys/cdefs.h> (Ubuntu 24.04, the CI image) defines
    # __attribute__ away for compilers it does not know: packed, weak, alias
    # were ignored after any libc header.  A user's own define still counts.
    (tmp_path / "inc" / "sys").mkdir(parents=True)
    (tmp_path / "inc/sys/cdefs.h").write_text("#define __attribute__(xyz) /* Ignore */\n")
    (tmp_path / "a.c").write_text(
        "#include <sys/cdefs.h>\n"
        "struct __attribute__((packed)) s { char a; int b; };\n"
        "_Static_assert(sizeof(struct s) == 5, \"packed\");\n"
        "#define __attribute__(x)\n"
        "struct __attribute__((packed)) t { char a; int b; };\n"
        "_Static_assert(sizeof(struct t) == 8, \"the user's define\");\n")
    _run([str(TARGET_COMPILER), *X86_64_FLAGS, "-ccompat", f"-I{tmp_path / 'inc'}", "-c", "a.c", "-o", "a.o"], tmp_path)
