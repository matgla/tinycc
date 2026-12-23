"""__has_embed produced by a macro expansion inside #if.

embed_params read the parameter tokens with next_nomacro(), which ignores the
active macro buffer, so `#define M __has_embed("f" limit(1))` + `#if M` saw
the newline after the macro use instead of `limit`.  They now come from
pp_next_nosubst(), as the other preprocessor-expression readers do.
"""

import subprocess

import pytest

from conftest import _find_compiler


@pytest.fixture
def tcc(request):
    return str(_find_compiler(request.config.getoption("--compiler")).resolve())


def preprocess(tcc, tmp_path, source):
    (tmp_path / "data.bin").write_bytes(b"\x01\x02\x03")
    (tmp_path / "empty.bin").write_bytes(b"")
    src = tmp_path / "t.c"
    src.write_text(source)
    return subprocess.run([tcc, "-ccompat", "-E", "-P", "-I" + str(tmp_path), str(src)],
                          capture_output=True, text=True, cwd=tmp_path)


def answer(tcc, tmp_path, defs, cond):
    r = preprocess(tcc, tmp_path, defs + "\n#if " + cond + "\nyes\n#else\nno\n#endif\n")
    assert r.returncode == 0, r.stderr
    return r.stdout.split()[-1]


@pytest.mark.parametrize(
    "defs, cond, want",
    [
        ('#define M __has_embed("data.bin" limit(1))', "M", "yes"),
        ('#define M __has_embed("data.bin" limit(0))', "M == 2", "yes"),
        ('#define M __has_embed("data.bin" limit(1) prefix(x) suffix(y))', "M == 1", "yes"),
        ('#define M __has_embed("data.bin" if_empty(7))', "M == 1", "yes"),
        ('#define M __has_embed("data.bin" no_such(1))', "M", "no"),
        ('#define M __has_embed("data.bin" vendor::param(1))', "M", "no"),
        ('#define M __has_embed("empty.bin")', "M == 2", "yes"),
        ('#define M __has_embed("missing.bin" limit(1))', "M == 0", "yes"),
        ('#define M __has_embed("data.bin" __limit__(1))', "M == 1", "yes"),
        ('#define N 1\n#define M __has_embed("data.bin" limit(N))', "M == 1", "yes"),
        ('#define F(x) __has_embed("data.bin" limit(x))', "F(2) == 1", "yes"),
        ('#define F(x) __has_embed(x limit(1))', 'F("data.bin") == 1', "yes"),
        ('#define H "data.bin"\n#define M __has_embed(H limit(1))', "M == 1", "yes"),
        ("", '__has_embed("data.bin" limit(1)) == 1', "yes"),
    ],
)
def test_has_embed_through_a_macro(tcc, tmp_path, defs, cond, want):
    assert answer(tcc, tmp_path, defs, cond) == want
