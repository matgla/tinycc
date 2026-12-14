"""__builtin_bswap64 on a Thumb-2 core is two REVs (one per word, the words
swapped), not a call to libtcc1's __bswapdi3.  Results: bswap64_rev.c on QEMU."""
import pytest

from test_codegen_asm import _compile, _disassemble

FUNCS = ("bswap64_arg", "bswap64_load", "bswap64_add")


@pytest.mark.parametrize("opt", ["-O0", "-O1", "-O2", "-Os"])
def test_bswap64_is_two_revs(opt):
    funcs = _disassemble(_compile("bswap64_rev", [opt]))
    for name in FUNCS:
        insns = funcs[name]
        assert not any(m.startswith("bl") or m.startswith("b.w") for m, _ in insns), (name, insns)
        assert not any("bswapdi" in o for _, o in insns), (name, insns)
        assert sum(1 for m, _ in insns if m in ("rev", "rev.w", "rev.n")) == 2, (name, insns)
