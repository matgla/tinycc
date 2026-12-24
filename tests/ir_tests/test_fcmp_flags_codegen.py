"""FP compare flags and a GOT base (bug_fcmp_flags_live_pic.c).

FCMP did not mark the flags live, so the select's string addresses were built
with `adds` between the compare and its IT block: `inf > 1e38f ? a : b` chose
by the flags of an address addition.  Seen only with a GOT base (YasOS).
"""
import pytest

from test_codegen_asm import ROOT, _compile
from test_licm_field_ptr_codegen import _functions

SRC = ROOT / "tests/ir_tests"
NAME = "bug_fcmp_flags_live_pic"
FLAG_SETTING = ("adds", "subs", "movs", "lsls", "lsrs", "asrs", "ands", "orrs", "eors", "muls")


@pytest.mark.parametrize("opt", ["-O0", "-O1", "-O2", "-Os"])
def test_no_flag_setting_between_fp_compare_and_it(opt):
    funcs = _functions(_compile(NAME, [opt, "-fpie", "-fpic"], SRC))
    for name in ("fpick", "dpick"):
        insns = [m for _, m, _ in funcs[name]]
        its = [i for i, m in enumerate(insns) if m.startswith("it")]
        for it in its:
            compare = max(i for i in range(it) if insns[i] in ("bl", "vmrs"))
            bad = [m for m in insns[compare + 1:it] if m.split(".")[0] in FLAG_SETTING]
            assert not bad, f"{name} {opt}: {insns}"
