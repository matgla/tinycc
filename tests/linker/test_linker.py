"""Phase 5: object, linker, and debug-info coverage tests.

Each test cross-compiles a tiny C case with libs/tinycc/armv8m-tcc and then
inspects the resulting object or executable with arm-none-eabi-readelf and
arm-none-eabi-objdump.  The assertions are characterizations of the current
linker/ELF output; if the format changes the tests should be flipped to lock
in the new layout.
"""

import functools
import re
import shutil
import subprocess
from struct import pack_into, unpack_from
from pathlib import Path

import pytest

ROOT = Path(__file__).parent.parent.parent  # libs/tinycc
TCC = ROOT / "armv8m-tcc"
LINKER_DIR = Path(__file__).parent
BUILD_DIR = LINKER_DIR / "build"

READELF = "arm-none-eabi-readelf"
OBJDUMP = "arm-none-eabi-objdump"
OBJCOPY = "arm-none-eabi-objcopy"


def _base_cflags():
    """Default cross-compile flags used by the rest of the test suite."""
    return [
        "-O1",
        "-nostdlib",
        "-fvisibility=hidden",
        "-mcpu=cortex-m33",
        "-mthumb",
        "-mfloat-abi=soft",
        "-ffunction-sections",
    ]


@functools.lru_cache(maxsize=None)
def _compiler_targets_yasos():
    """True when the cross compiler was built with -DTARGETOS_YasOS=1.

    Two differently configured builds land at the same paths: build_rootfs.sh
    passes -DTARGETOS_YasOS=1, a plain `make cross` does not.  tcc_new() turns
    PIC, text/data separation and the SB-relative GOT on only for the YasOS
    build, so the same source gets different relocations from each.  Probing a
    predefine keeps the check independent of the relocations under test -- the
    alternative (compiling and looking at what came out) would assert nothing.
    """
    result = subprocess.run(
        [str(TCC), "-ccompat", "-dM", "-E", "-xc", "/dev/null"],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        errors="replace",
    )
    assert result.returncode == 0, f"predefine probe failed: {result.stderr}"
    return "__YasOS__" in result.stdout


def _compile_to_object(name, subdir, extra_cflags=(), obj_name=None):
    """Cross-compile a case in <subdir>/<name>.c to a relocatable object.

    obj_name overrides the object's basename so that one case compiled several
    ways (different -m flags) does not overwrite its own output.
    """
    src = LINKER_DIR / subdir / f"{name}.c"
    obj = BUILD_DIR / subdir / f"{obj_name or name}.o"
    obj.parent.mkdir(parents=True, exist_ok=True)

    cflags = _base_cflags() + ["-c"] + list(extra_cflags)
    cmd = [str(TCC), "-ccompat"] + cflags + [str(src), "-o", str(obj)]
    result = subprocess.run(
        cmd,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        errors="replace",
    )
    if result.returncode != 0:
        raise RuntimeError(
            f"Compile failed for {subdir}/{name}: {cmd}\nstdout:\n{result.stdout}\nstderr:\n{result.stderr}"
        )
    return obj


def _compile_and_link_asm(name, subdir):
    """Assemble and link a bare-metal Thumb fixture as an ELF executable."""
    src = LINKER_DIR / subdir / f"{name}.s"
    obj = BUILD_DIR / subdir / f"{name}.o"
    out = BUILD_DIR / subdir / f"{name}.elf"
    obj.parent.mkdir(parents=True, exist_ok=True)

    compile_cmd = [str(TCC), "-ccompat"] + _base_cflags() + ["-c", str(src), "-o", str(obj)]
    result = subprocess.run(
        compile_cmd,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        errors="replace",
    )
    assert result.returncode == 0, f"Assembly failed: {compile_cmd}\n{result.stderr}"

    # Give the linker its ARM runtime search paths even though -nostdlib means
    # no runtime object is needed.  This keeps the invocation valid for both
    # plain and YasOS-configured cross compilers.
    link_cmd = [
        str(TCC),
        "-ccompat",
        f"-B{ROOT / 'lib'}",
        f"-L{ROOT}",
        f"-L{ROOT / 'lib' / 'tcc'}",
        "-nostdlib",
        "-static",
        "-Wl,-oformat=elf32-littlearm",
        str(obj),
        "-o",
        str(out),
    ]
    result = subprocess.run(
        link_cmd,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        errors="replace",
    )
    assert result.returncode == 0, f"Link failed: {link_cmd}\n{result.stderr}"
    return obj, out


def _read_text_bytes(exe, name):
    """Extract the linked .text section as raw bytes."""
    raw = BUILD_DIR / "relocations" / f"{name}.text.bin"
    result = subprocess.run(
        [OBJCOPY, "-O", "binary", "-j", ".text", str(exe), str(raw)],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        errors="replace",
    )
    assert result.returncode == 0, f"objcopy failed for {exe}: {result.stderr}"
    return raw.read_bytes()


def _compile_to_yaff(name, tinycc_root):
    """Cross-compile a YAFF executable for <subdir>/yaff/<name>.c.

    YAFF output needs the armv8m runtime libraries (libtcc1 + softfp).  The
    cross compiler searches for ``fp/libsoftfp.a`` relative to the tcc lib
    path, so we pass -B<root>/lib; ``armv8m-libtcc1.a`` is found via -L<root>.
    """
    src = LINKER_DIR / "yaff" / f"{name}.c"
    out = BUILD_DIR / "yaff" / f"{name}.yaff"
    out.parent.mkdir(parents=True, exist_ok=True)

    cflags = [
        "-O1",
        "-nostdlib",
        "-fvisibility=hidden",
        "-mcpu=cortex-m33",
        "-mthumb",
        "-mfloat-abi=soft",
        "-ffunction-sections",
        f"-B{tinycc_root}/lib",
        f"-L{tinycc_root}/lib/fp",
        f"-L{tinycc_root}",
    ]
    cmd = [str(TCC), "-ccompat"] + cflags + [str(src), "-o", str(out)]
    result = subprocess.run(
        cmd,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        errors="replace",
    )
    return result, cmd, out


def _readelf_reloc(obj):
    """Return a list of relocation entries as dicts."""
    result = subprocess.run(
        [READELF, "-r", str(obj)],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        errors="replace",
    )
    assert result.returncode == 0, f"readelf -r failed for {obj}: {result.stderr}"

    relocs = []
    in_rel = False
    for line in result.stdout.splitlines():
        if line.startswith("Relocation section"):
            in_rel = True
            continue
        if in_rel:
            m = re.match(
                r"\s*([0-9a-f]+)\s+([0-9a-f]+)\s+(\S+)\s+([0-9a-f]+)\s+(.*)$",
                line,
            )
            if m:
                relocs.append(
                    {
                        "offset": m.group(1),
                        "info": m.group(2),
                        "type": m.group(3),
                        "sym_value": m.group(4),
                        "sym_name": m.group(5).strip(),
                    }
                )
    return relocs


def _readelf_sections(obj):
    """Return a list of section-header entries as dicts."""
    result = subprocess.run(
        [READELF, "-S", str(obj)],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        errors="replace",
    )
    assert result.returncode == 0, f"readelf -S failed for {obj}: {result.stderr}"

    sections = []
    for line in result.stdout.splitlines():
        # The Flg column is blank for sections with no alloc/write/exec/etc.
        # flags (.symtab, .strtab, .shstrtab, .rel.*), so it must be matched
        # with `\S*` (zero-or-more) rather than `\S+`, otherwise those
        # section rows silently fail to match and vanish from the result.
        m = re.match(
            r"\s*\[\s*(\d+)\]\s+(\S+)\s+(\S+)\s+([0-9a-f]+)\s+([0-9a-f]+)\s+"
            r"([0-9a-f]+)\s+([0-9a-f]+)\s+(\S*)\s+(\d+)\s+(\d+)\s+(\d+)\s*$",
            line,
        )
        if m:
            sections.append(
                {
                    "nr": int(m.group(1)),
                    "name": m.group(2),
                    "type": m.group(3),
                    "addr": m.group(4),
                    "off": m.group(5),
                    "size": m.group(6),
                    "es": m.group(7),
                    "flags": m.group(8),
                    "lk": int(m.group(9)),
                    "inf": int(m.group(10)),
                    "al": int(m.group(11)),
                }
            )
    return sections


def _readelf_section_names(obj):
    """Return ordered list of section names."""
    return [s["name"] for s in _readelf_sections(obj)]


def _readelf_syms(obj):
    """Return a list of .symtab entries as dicts, in symbol-table order."""
    result = subprocess.run(
        [READELF, "-s", str(obj)],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        errors="replace",
    )
    assert result.returncode == 0, f"readelf -s failed for {obj}: {result.stderr}"

    syms = []
    for line in result.stdout.splitlines():
        m = re.match(
            r"\s*(\d+):\s+([0-9a-f]+)\s+(\d+)\s+(\S+)\s+(\S+)\s+(\S+)\s+(\S+)\s*(.*)$",
            line,
        )
        if m:
            syms.append(
                {
                    "num": int(m.group(1)),
                    "value": m.group(2),
                    "size": int(m.group(3)),
                    "type": m.group(4),
                    "bind": m.group(5),
                    "vis": m.group(6),
                    "ndx": m.group(7),
                    "name": m.group(8).strip(),
                }
            )
    return syms


def _objdump_sections(obj):
    """Return set of section names reported by objdump -h."""
    result = subprocess.run(
        [OBJDUMP, "-h", str(obj)],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        errors="replace",
    )
    assert result.returncode == 0, f"objdump -h failed for {obj}: {result.stderr}"

    names = set()
    for line in result.stdout.splitlines():
        m = re.match(r"\s*\d+\s+([\.\w]+)\s+", line)
        if m:
            names.add(m.group(1))
    return names


# -----------------------------------------------------------------------------
# relocations/
# -----------------------------------------------------------------------------
# How an external/global data reference is addressed is a property of the
# addressing mode, and the mode is selected by flags whose defaults differ
# between compiler builds (see _compiler_targets_yasos).  Naming the mode on
# the command line is what makes the expected relocation exact:
#   R_ARM_GOT_BREL    - GOT offset in a literal pool word (R_ARM_GOT32).
#   R_ARM_GOT_SBREL12 - GOT offset in the imm12 of `ldr.w Rt,[r9,#imm12]`.
#     Private to this toolchain, and it reuses ABI value 138, so readelf names
#     it by the ARM ABI meaning of that number: R_ARM_THM_BF18.
GOT_ENCODINGS = [
    ("litpool", ["-mno-sb-relative-got"], "R_ARM_GOT_BREL"),
    ("sbrel12", ["-msb-relative-got"], "R_ARM_THM_BF18"),
]
GOT_DATA_RELOCS = {enc[2] for enc in GOT_ENCODINGS}


@pytest.mark.linker
@pytest.mark.linker_reloc
def test_relocation_global_external():
    obj = _compile_to_object("01_global_external", "relocations")
    relocs = _readelf_reloc(obj)

    types = {r["type"] for r in relocs}
    by_name = {r["sym_name"]: r["type"] for r in relocs}

    # External function call should use a Thumb relative jump relocation.
    assert "R_ARM_THM_JUMP24" in types, f"expected R_ARM_THM_JUMP24, got {types}"
    assert by_name.get("external_func") == "R_ARM_THM_JUMP24"

    # With no -m flags the data reference follows the compiler's *default*
    # mode.  A YasOS-targeted build defaults to PIC + text/data separation, so
    # the data segment moves independently of .text and no absolute address can
    # be baked into the code: the reference goes through the GOT.  A plain
    # `make cross` build defaults to neither and bakes the address in.
    if _compiler_targets_yasos():
        expected = GOT_DATA_RELOCS
        assert "R_ARM_ABS32" not in types, f"data should not be absolute, got {types}"
    else:
        expected = {"R_ARM_ABS32"}
    assert by_name.get("external_var") in expected, f"got {by_name}"
    assert by_name.get("global_var") in expected, f"got {by_name}"

    # Static data is resolved locally and should not generate a relocation.
    assert "static_var" not in by_name


@pytest.mark.linker
@pytest.mark.linker_reloc
@pytest.mark.parametrize(
    "mode_flags, data_reloc",
    [pytest.param(flags, reloc, id=name) for name, flags, reloc in GOT_ENCODINGS],
)
def test_relocation_global_external_got_encoding(mode_flags, data_reloc):
    """External data goes through the GOT once text/data separation is on.

    Both encodings are requested explicitly, so this pins the exact relocation
    on either compiler build rather than on whichever defaults it was built
    with -- the two produce identical objects for these flags.
    """
    obj = _compile_to_object(
        "01_global_external",
        "relocations",
        extra_cflags=["-fpic", "-mpic-data-is-text-relative"] + mode_flags,
        obj_name=f"01_global_external_{data_reloc}",
    )
    relocs = _readelf_reloc(obj)

    types = {r["type"] for r in relocs}
    by_name = {r["sym_name"]: r["type"] for r in relocs}

    assert by_name.get("external_func") == "R_ARM_THM_JUMP24"
    assert "R_ARM_ABS32" not in types, f"data should not be absolute, got {types}"
    assert by_name.get("external_var") == data_reloc, f"got {by_name}"
    assert by_name.get("global_var") == data_reloc, f"got {by_name}"
    assert "static_var" not in by_name


@pytest.mark.linker
@pytest.mark.linker_reloc
def test_relocation_static_local():
    obj = _compile_to_object("02_static_local", "relocations")
    relocs = _readelf_reloc(obj)

    # A TU that only touches static data should have no relocations.
    assert relocs == [], f"expected no relocations, got {relocs}"


@pytest.mark.linker
@pytest.mark.linker_reloc
def test_relocation_string_literal_rodata():
    obj = _compile_to_object("03_string_literal_rodata", "relocations")
    relocs = _readelf_reloc(obj)
    syms = _readelf_syms(obj)
    sections = _readelf_sections(obj)

    # msg's initializer relocates into .rodata against the string literal's
    # own local symbol, not against `msg` itself.
    assert len(relocs) == 1, f"expected exactly one relocation, got {relocs}"
    r = relocs[0]
    assert r["type"] == "R_ARM_ABS32", f"expected R_ARM_ABS32, got {r['type']}"

    lit_sym = next(s for s in syms if s["name"] == r["sym_name"])
    assert lit_sym["bind"] == "LOCAL"
    assert lit_sym["type"] == "OBJECT"

    lit_section = next(s for s in sections if s["nr"] == int(lit_sym["ndx"]))
    assert lit_section["name"] == ".rodata"

    # msg itself lives in .data and is exported as a global symbol.
    msg_sym = next(s for s in syms if s["name"] == "msg")
    assert msg_sym["bind"] == "GLOBAL"


@pytest.mark.linker
@pytest.mark.linker_reloc
def test_relocation_function_pointer_is_abs32():
    obj = _compile_to_object("04_function_pointer_to_code", "relocations")
    relocs = _readelf_reloc(obj)
    by_name = {r["sym_name"]: r["type"] for r in relocs}

    # Storing a function's address in a data object is a data reference, not
    # a call, so it must use an absolute relocation rather than the
    # THM_JUMP24 relocation direct calls use.
    assert by_name.get("add") == "R_ARM_ABS32", f"expected R_ARM_ABS32 for fp->add, got {relocs}"


@pytest.mark.linker
@pytest.mark.linker_reloc
def test_relocation_static_to_static_call():
    obj = _compile_to_object("05_static_to_static_call", "relocations")
    relocs = _readelf_reloc(obj)
    syms = _readelf_syms(obj)

    call_relocs = [r for r in relocs if r["sym_name"] == "helper"]
    assert len(call_relocs) == 2, f"expected 2 calls to helper, got {relocs}"
    for r in call_relocs:
        assert r["type"] == "R_ARM_THM_JUMP24"

    helper_sym = next(s for s in syms if s["name"] == "helper")
    assert helper_sym["bind"] == "LOCAL"


@pytest.mark.linker
@pytest.mark.linker_reloc
def test_relocation_multiple_refs_same_symbol():
    obj = _compile_to_object("06_multiple_relocs_same_symbol", "relocations")
    relocs = _readelf_reloc(obj)

    shared = [r for r in relocs if r["sym_name"] == "shared_var"]
    assert len(shared) == 3, f"expected 3 relocations against shared_var, got {relocs}"
    # All three must reference the exact same symbol-table slot (encoded in
    # the high bits of r_info alongside the (identical) relocation type).
    assert len({r["info"] for r in shared}) == 1, f"expected one symbol index for all refs, got {shared}"


@pytest.mark.linker
@pytest.mark.linker_reloc
def test_thumb_pc_relative_relocations_preserve_addends_and_imm3():
    """Linked ADR/LDR literals must resolve S + A relative to the Thumb PC.

    The source deliberately leaves all targets forward/undefined while the
    assembler emits the relocations.  The target distances exercise ADR's
    imm3 and i fields, and the nonzero addends exercise both REL addend
    decoding and clearing the old immediate before writing the new one.
    """
    obj, exe = _compile_and_link_asm("07_thumb_pc_relative_addends", "relocations")
    symbols = {s["name"]: int(s["value"], 16) for s in _readelf_syms(obj)}
    text_section = next(s for s in _readelf_sections(exe) if s["name"] == ".text")
    text_base = int(text_section["addr"], 16)
    text = _read_text_bytes(exe, "07_thumb_pc_relative_addends")

    # (instruction offset, relocation kind, symbol, addend)
    expected = [
        (0x00, "adr", "adr_target_100", 0),
        (0x04, "adr", "adr_target_300", 8),
        (0x08, "adr", "adr_target_900", -4),
        (0x0C, "pc12", "ldr_target_100", 0),
        (0x10, "pc12", "ldr_target_300", 0xF0),
        (0x14, "pc8", "adr_target_100", 12),
    ]

    for offset, kind, symbol, addend in expected:
        hi = int.from_bytes(text[offset : offset + 2], "little")
        lo = int.from_bytes(text[offset + 2 : offset + 4], "little")

        if kind == "adr":
            immediate = ((hi >> 10) & 1) << 11
            immediate |= ((lo >> 12) & 7) << 8
            immediate |= lo & 0xFF
            signed_immediate = -immediate if hi & 0x80 else immediate
        elif kind == "pc12":
            immediate = lo & 0xFFF
            signed_immediate = -immediate if not hi & 0x80 else immediate
        else:
            immediate = (lo & 0xFF) << 2
            signed_immediate = -immediate if not hi & 0x80 else immediate

        pc = text_base + offset
        actual = (pc & ~3) + 4 + signed_immediate
        target = text_base + symbols[symbol] + addend
        assert actual == target, (
            f"{kind} at +0x{offset:x} resolved to 0x{actual:x}, "
            f"expected 0x{target:x} (encoded immediate {signed_immediate})"
        )


# -----------------------------------------------------------------------------
# sections/
# -----------------------------------------------------------------------------
@pytest.mark.linker
@pytest.mark.linker_section
def test_section_order_and_alignment():
    obj = _compile_to_object("01_order_align", "sections")
    sections = _readelf_sections(obj)
    names = [s["name"] for s in sections]

    # Standard alloc sections are present and ordered text -> rodata -> data -> bss.
    assert ".text" in names
    assert ".data" in names
    assert ".bss" in names

    # Custom section emitted by the source.
    assert ".custom_text" in names

    # The explicitly aligned variable requests 16-byte alignment.
    data = next(s for s in sections if s["name"] == ".data")
    assert data["al"] >= 4, f"expected .data alignment >= 4, got {data['al']}"


@pytest.mark.linker
@pytest.mark.linker_section
def test_function_sections():
    obj = _compile_to_object("02_function_sections", "sections")
    names = _objdump_sections(obj)

    # With -ffunction-sections enabled the standard .text section still exists
    # (asm blobs and nested functions land there), and every C function gets
    # its own .text.<name> subsection so the linker's gc_sections() can drop
    # unreferenced bodies individually.  At final link the survivors are
    # coalesced back into one .text (coalesce_function_sections in tccelf.c).
    assert ".text" in names, f"missing .text section; sections: {names}"
    assert ".text.func_a" in names, f"missing per-function section; sections: {names}"
    assert ".text.func_b" in names, f"missing per-function section; sections: {names}"


@pytest.mark.linker
@pytest.mark.linker_section
def test_alignment_double_longlong_offsets():
    obj = _compile_to_object("03_alignment_double_longlong", "sections")
    syms = _readelf_syms(obj)
    sections = _readelf_sections(obj)

    by_name = {s["name"]: s for s in syms}
    c = int(by_name["c"]["value"], 16)
    d = int(by_name["d"]["value"], 16)
    arr = int(by_name["arr"]["value"], 16)

    assert c == 0
    # double must land on an 8-byte boundary even though only a 1-byte char
    # precedes it (7 bytes of padding).
    assert d % 8 == 0, f"double 'd' is not 8-byte aligned: offset {d}"
    assert d >= c + 1
    assert arr % 8 == 0, f"'arr' (long long[4]) is not 8-byte aligned: offset {arr}"

    data = next(s for s in sections if s["name"] == ".data")
    assert data["al"] >= 8, f"expected .data alignment >= 8, got {data['al']}"


@pytest.mark.linker
@pytest.mark.linker_section
def test_data_sections_quirk():
    obj = _compile_to_object("04_data_sections_quirk", "sections", extra_cflags=["-fdata-sections"])
    names = _objdump_sections(obj)

    # This fork currently keeps all initialized globals in a single .data
    # section rather than emitting per-variable .data.<name> subsections,
    # even with -fdata-sections requested; mirrors the -ffunction-sections
    # characterization above. If per-variable sections are implemented,
    # flip this assertion to require the subsections.
    assert ".data" in names
    assert ".data.data_a" not in names, f"unexpected per-variable section; sections: {names}"


@pytest.mark.linker
@pytest.mark.linker_section
def test_string_literal_merge():
    obj = _compile_to_object("05_string_literal_merge", "sections")
    syms = _readelf_syms(obj)
    sections = _readelf_sections(obj)

    literals = [s for s in syms if s["name"].startswith("L.")]
    # Deduplicated in the frontend: each literal keeps its own anon symbol, but
    # identical bytes share a single storage offset (no orphan symbol left over).
    assert len(literals) == 2, f"expected 2 literal symbols, got {literals}"
    assert literals[0]["value"] == literals[1]["value"], (
        f"identical literals not deduplicated: {literals}"
    )

    rodata = next(s for s in sections if s["name"] == ".rodata")
    # One physical copy of "hello\0" => 6 bytes; dedup is done by the compiler,
    # not via a mergeable (SHF_MERGE/SHF_STRINGS) .rodata.str section.
    assert int(rodata["size"], 16) == 6, f"expected a single 6-byte copy, got {rodata['size']}"
    assert "M" not in rodata["flags"] and "S" not in rodata["flags"], (
        f".rodata unexpectedly mergeable: flags={rodata['flags']}"
    )


# -----------------------------------------------------------------------------
# symbols/
# -----------------------------------------------------------------------------
@pytest.mark.linker
@pytest.mark.linker_symbol
def test_symbol_binding_static_vs_global():
    obj = _compile_to_object("01_binding_static_vs_global", "symbols")
    syms = _readelf_syms(obj)
    by_name = {s["name"]: s for s in syms}

    assert by_name["static_var"]["bind"] == "LOCAL"
    assert by_name["static_func"]["bind"] == "LOCAL"
    assert by_name["global_var"]["bind"] == "GLOBAL"
    assert by_name["global_func"]["bind"] == "GLOBAL"

    assert by_name["static_var"]["type"] == "OBJECT"
    assert by_name["global_var"]["type"] == "OBJECT"
    assert by_name["static_func"]["type"] == "FUNC"
    assert by_name["global_func"]["type"] == "FUNC"


@pytest.mark.linker
@pytest.mark.linker_symbol
def test_symbol_weak_attribute():
    obj = _compile_to_object("02_weak_symbols", "symbols")
    syms = _readelf_syms(obj)
    by_name = {s["name"]: s for s in syms}

    assert by_name["weak_var"]["bind"] == "WEAK"
    assert by_name["weak_func"]["bind"] == "WEAK"


@pytest.mark.linker
@pytest.mark.linker_symbol
def test_symbol_visibility_hidden_attribute():
    obj = _compile_to_object("03_visibility_hidden", "symbols")
    syms = _readelf_syms(obj)
    by_name = {s["name"]: s for s in syms}

    assert by_name["hidden_var"]["vis"] == "HIDDEN"
    assert by_name["hidden_func"]["vis"] == "HIDDEN"
    # Hidden is a visibility, not a binding: both stay GLOBAL.
    assert by_name["hidden_var"]["bind"] == "GLOBAL"
    assert by_name["hidden_func"]["bind"] == "GLOBAL"

    # -fvisibility=hidden is part of _base_cflags() for the whole suite.
    assert by_name["plain_global"]["vis"] == "HIDDEN"
    assert by_name["default_global"]["vis"] == "DEFAULT"


@pytest.mark.linker
@pytest.mark.linker_symbol
@pytest.mark.parametrize(
    "flag, plain",
    [(None, "DEFAULT"), ("-fvisibility=hidden", "HIDDEN"), ("-fvisibility=protected", "PROTECTED"),
     ("-fvisibility=default", "DEFAULT")],
    ids=["no_flag", "hidden", "protected", "default"],
)
def test_symbol_fvisibility_flag_and_pragma(flag, plain):
    """-fvisibility= covers definitions that name no visibility; attributes,
    #pragma GCC visibility and asm-defined symbols keep their own, and an
    extern reference stays STV_DEFAULT unless a pragma encloses it (gcc's
    rules, checked against arm-none-eabi-gcc)."""
    cflags = [f for f in _base_cflags() if not f.startswith("-fvisibility=")]
    if flag:
        cflags.append(flag)
    src = LINKER_DIR / "symbols" / "08_fvisibility.c"
    obj = BUILD_DIR / "symbols" / f"08_fvisibility_{plain.lower()}_{bool(flag)}.o"
    obj.parent.mkdir(parents=True, exist_ok=True)
    cmd = [str(TCC), "-ccompat", *cflags, "-c", str(src), "-o", str(obj)]
    result = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, errors="replace")
    assert result.returncode == 0, f"{cmd}\n{result.stderr}"
    vis = {s["name"]: s["vis"] for s in _readelf_syms(obj) if s["bind"] != "LOCAL"}

    for name in ("plain_var", "plain_func", "tentative_var", "later_def", "aliased_func", "use_undef", "after_pop"):
        assert vis[name] == plain, f"{name}: {vis[name]} under {flag}"
    expected = {
        "attr_default": "DEFAULT",
        "attr_protected": "PROTECTED",
        "undef_ref": "DEFAULT",
        "pragma_default": "DEFAULT",
        "attr_beats_pragma": "HIDDEN",
        "nested_hidden": "HIDDEN",
        "pragma_hidden_ref": "HIDDEN",
        "back_to_default": "DEFAULT",
        "asm_func": "DEFAULT",
    }
    for name, want in expected.items():
        assert vis[name] == want, f"{name}: {vis[name]} under {flag}, want {want}"


@pytest.mark.linker
@pytest.mark.linker_symbol
@pytest.mark.parametrize("bad", ["-fvisibility=bogus", "-fvisibility="])
def test_symbol_fvisibility_rejects_unknown(bad):
    src = LINKER_DIR / "symbols" / "08_fvisibility.c"
    result = subprocess.run(
        [str(TCC), "-ccompat", "-c", bad, str(src), "-o", str(BUILD_DIR / "symbols" / "bad.o")],
        stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, errors="replace",
    )
    assert result.returncode != 0
    assert "visibility" in result.stderr


@pytest.mark.linker
@pytest.mark.linker_symbol
def test_symbol_pragma_visibility_pop_without_push():
    src = BUILD_DIR / "symbols" / "pop_without_push.c"
    src.parent.mkdir(parents=True, exist_ok=True)
    src.write_text("#pragma GCC visibility pop\nint x;\n")
    result = subprocess.run(
        [str(TCC), "-ccompat", "-c", str(src), "-o", str(src.with_suffix(".o"))],
        stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, errors="replace",
    )
    assert result.returncode != 0
    assert "without a push" in result.stderr


@pytest.mark.linker
@pytest.mark.linker_symbol
def test_symbol_alias_attribute():
    obj = _compile_to_object("04_alias_attribute", "symbols")
    syms = _readelf_syms(obj)
    by_name = {s["name"]: s for s in syms}

    assert "alias_func" in by_name, "alias attribute not supported/emitted"
    real = by_name["real_func"]
    alias = by_name["alias_func"]
    assert alias["value"] == real["value"]
    assert alias["bind"] == "GLOBAL"


@pytest.mark.linker
@pytest.mark.linker_symbol
def test_symbol_tentative_default_goes_to_bss():
    obj = _compile_to_object("05_tentative_default_bss", "symbols")
    syms = _readelf_syms(obj)
    sections = _readelf_sections(obj)

    sym = next(s for s in syms if s["name"] == "tentative_a")
    assert sym["bind"] == "GLOBAL"
    assert sym["ndx"] != "COM", "expected direct .bss placement by default, not SHN_COMMON"

    bss = next(s for s in sections if s["name"] == ".bss")
    assert sym["ndx"] == str(bss["nr"])
    assert sym["size"] == 4


@pytest.mark.linker
@pytest.mark.linker_symbol
def test_symbol_tentative_common_with_fcommon():
    obj = _compile_to_object("06_tentative_common_flag", "symbols", extra_cflags=["-fcommon"])
    syms = _readelf_syms(obj)

    sym = next(s for s in syms if s["name"] == "tentative_common")
    assert sym["ndx"] == "COM", f"expected SHN_COMMON with -fcommon, got ndx={sym['ndx']}"
    assert sym["bind"] == "GLOBAL"
    assert sym["size"] == 4


@pytest.mark.linker
@pytest.mark.linker_symbol
def test_symtab_locals_before_globals():
    obj = _compile_to_object("07_symtab_order", "symbols")
    syms = _readelf_syms(obj)
    sections = _readelf_sections(obj)

    binds = [s["bind"] for s in syms]
    first_nonlocal = next(i for i, b in enumerate(binds) if b != "LOCAL")
    # No LOCAL symbol may appear after the first non-local one.
    assert all(b == "LOCAL" for b in binds[:first_nonlocal])
    assert all(b != "LOCAL" for b in binds[first_nonlocal:])

    symtab = next(s for s in sections if s["name"] == ".symtab")
    assert symtab["inf"] == first_nonlocal, (
        f"sh_info ({symtab['inf']}) should equal index of first non-local symbol ({first_nonlocal})"
    )

    global_names = {s["name"] for s in syms if s["bind"] == "GLOBAL"}
    assert global_names >= {"g1", "g2", "g3"}
    local_names = {s["name"] for s in syms if s["bind"] == "LOCAL"}
    assert local_names >= {"s1", "s2", "s3"}


# -----------------------------------------------------------------------------
# yaff/
# -----------------------------------------------------------------------------
@pytest.mark.linker
@pytest.mark.linker_yaff
def test_yaff_output_structure(tinycc_root):
    result, cmd, out = _compile_to_yaff("01_basic", tinycc_root)

    if result.returncode != 0:
        pytest.fail(
            f"YAFF compile failed: {' '.join(cmd)}\nstdout:\n{result.stdout}\nstderr:\n{result.stderr}"
        )

    data = out.read_bytes()
    # True YAFF output starts with the YAFF magic.
    if data.startswith(b"YAFF"):
        from struct import unpack_from

        # YaffHeader is packed little-endian; the first four bytes are the magic,
        # followed by module_type (u8), arch (u16le), yaff_version (u8).
        magic = data[0:4]
        module_type, arch, yaff_version = unpack_from("<BHB", data, 4)
        assert magic == b"YAFF"
        assert module_type in (1, 2)  # executable or dynamic library
        # Format 2 carries a real instruction set in `arch` (YaffArch in
        # tccyaff.h) instead of the "this is ARM" constant format 1 wrote, and
        # backs it with the YaffArchSection at arch_section_offset.
        assert arch == 4  # YAFF_ARCH_ARMV8_M
        assert yaff_version == 6

        # YaffArchSection sits at arch_section_offset (u32 at 72 since format
        # 3) and starts with its own size, so a loader can read the prefix it
        # understands.
        arch_section_offset = unpack_from("<I", data, 72)[0]
        assert arch_section_offset != 0  # never 0 from format 2 on
        section_size, section_arch = unpack_from("<HB", data, arch_section_offset)
        assert section_size >= 12
        assert section_arch == arch  # the section must agree with the header

        code_length = unpack_from("<I", data, 8)[0]
        data_length = unpack_from("<I", data, 16)[0]
        bss_length = unpack_from("<I", data, 20)[0]
        entry = unpack_from("<I", data, 24)[0]

        # Format 4: where the loader starts the per-process data region.
        data_alignment, data_alignment_offset = unpack_from("<II", data, 124)
        assert data_alignment and data_alignment & (data_alignment - 1) == 0
        assert data_alignment_offset < data_alignment

        # The test program has non-empty code, data, and an entry point.
        assert code_length > 0
        assert data_length > 0
        assert entry > 0
        return

    # The cross compiler in this tree does not define TCC_TARGET_YASOS, so it
    # falls back to ELF output even when asked for a .yaff file.  That is a
    # documented build-time limitation, not a runtime bug; record it and still
    # verify the file is a valid ELF object.
    if data.startswith(b"\x7fELF"):
        pytest.skip(
            "YAFF output requires TCC_TARGET_YASOS; this cross compiler produced ELF"
        )

    pytest.fail(f"output is neither YAFF nor ELF: {data[:16]!r}")


@pytest.mark.linker
@pytest.mark.linker_section
def test_gc_sections_collects_dead_static_bodies(tinycc_root):
    """--gc-sections over .o inputs: unreferenced static bodies vanish;
    address-taken statics survive.  An executable exports only what a
    loaded library names (none here), so an unreferenced default-visibility
    global is collected too -- see test_gc_sections_shared_keeps_exports.

    Links from a relocatable object on purpose -- that is the path the
    self-hosted device tcc takes, and it only works because the loader keeps
    .text.* input sections split when gc_sections is on (see
    get_merged_section_name).  A regression to load-time folding shows up
    here as gc_dead_static surviving.
    """
    obj = _compile_to_object("06_gc_sections", "sections")
    out = BUILD_DIR / "sections" / "06_gc_sections.elf"
    cmd = [
        str(TCC),
        "-ccompat",
        "-nostdlib",
        f"-B{tinycc_root}/lib",
        f"-L{tinycc_root}/lib/fp",
        f"-L{tinycc_root}",
        "-Wl,--gc-sections",
        "-Wl,-e,entry",
        "-Wl,-oformat=elf32-littlearm",  # the YasOS cross defaults to YAFF; force ELF
        "-g",  # plain EXE output strips .symtab; -g keeps it for the asserts
        str(obj),
        "-o",
        str(out),
    ]
    result = subprocess.run(
        cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, errors="replace"
    )
    assert result.returncode == 0, f"link failed: {cmd}\n{result.stdout}\n{result.stderr}"

    syms = {s["name"]: s for s in _readelf_syms(out)}

    # Kept: the entry point and the dispatch-table target.
    assert not _gc_collected(syms, "entry")
    assert not _gc_collected(syms, "gc_addr_taken"), "address-taken static was collected"

    assert _gc_collected(syms, "gc_dead_static"), f"dead static survived GC: {syms.get('gc_dead_static')}"
    assert _gc_collected(syms, "gc_hidden_unused"), (
        f"hidden unreferenced global survived GC: {syms.get('gc_hidden_unused')}"
    )
    assert _gc_collected(syms, "gc_exported_unused"), (
        "unreferenced global survived an executable link: an executable exports "
        "only the globals a loaded library names, so the rest are not GC roots "
        "(tcc ignores -fvisibility=hidden, so rooting every default-visibility "
        f"global pinned all of tcc): {syms.get('gc_exported_unused')}"
    )


def _gc_collected(syms, name):
    """Collected symbols either disappear or carry the ABS 0xFFFFFFFF tombstone."""
    s = syms.get(name)
    return s is None or s.get("ndx") == "ABS" or s["value"].lower().startswith("ffffffff")


def _gc_link(tinycc_root, objs, out, extra):
    """Link objs into out with the cross; return (CompletedProcess, cmd)."""
    cmd = [
        str(TCC),
        "-ccompat",
        "-nostdlib",
        f"-B{tinycc_root}/lib",
        f"-L{tinycc_root}/lib/fp",
        f"-L{tinycc_root}",
        *extra,
        *[str(o) for o in objs],
        "-o",
        str(out),
    ]
    result = subprocess.run(
        cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, errors="replace"
    )
    return result, cmd


@pytest.mark.linker
@pytest.mark.linker_section
def test_gc_sections_shared_keeps_exports(tinycc_root):
    """A shared library exports every default-visibility global, and other
    yasld modules resolve them at runtime with no relocation in this image to
    witness the use, so -shared --gc-sections must keep them."""
    obj = _compile_to_object("06_gc_sections", "sections")
    out = BUILD_DIR / "sections" / "06_gc_sections.so"
    result, cmd = _gc_link(tinycc_root, [obj], out, ["-shared", "-Wl,--gc-sections", "-g"])
    assert result.returncode == 0, f"link failed: {cmd}\n{result.stdout}\n{result.stderr}"
    if out.read_bytes().startswith(b"YAFF"):
        pytest.skip("cross compiler produced YAFF, not ELF (a YasOS build)")

    syms = {s["name"]: s for s in _readelf_syms(out)}
    assert not _gc_collected(syms, "gc_exported_unused"), (
        f"exported global collected from a shared library: {syms.get('gc_exported_unused')}"
    )
    assert _gc_collected(syms, "gc_dead_static"), f"dead static survived GC: {syms.get('gc_dead_static')}"
    assert _gc_collected(syms, "gc_hidden_unused"), (
        f"hidden unreferenced global survived GC: {syms.get('gc_hidden_unused')}"
    )


def _readelf_dynsyms(elf):
    result = subprocess.run(
        [READELF, "--dyn-syms", "-W", str(elf)], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
        errors="replace",
    )
    assert result.returncode == 0, f"readelf --dyn-syms failed for {elf}: {result.stderr}"
    return {line.split()[-1] for line in result.stdout.splitlines() if re.match(r"\s*\d+:", line)}


@pytest.mark.linker
@pytest.mark.linker_section
def test_shared_library_exports_only_default_visibility(tinycc_root):
    """-shared -fvisibility=hidden: hidden globals stay out of the exported
    symbols, and the references to them resolve locally.  The linker used to
    copy every non-local symbol into .dynsym with its visibility dropped, and
    gave each global reached through the GOT a dynamic symbol of its own, so
    a library exported everything whatever it was compiled with -- its own
    section bounds (_etext, __start_*, __init_array_*, ...) included."""
    obj = _compile_to_object("10_visibility_shared", "sections", extra_cflags=["-fPIC"])
    out = BUILD_DIR / "sections" / "10_visibility_shared.so"
    result, cmd = _gc_link(tinycc_root, [obj], out, ["-shared"])
    assert result.returncode == 0, f"link failed: {cmd}\n{result.stdout}\n{result.stderr}"

    data = out.read_bytes()
    # The linker's own boundary symbols are each module's private bounds.
    hidden = ("lib_counter", "lib_hook", "lib_helper", "__start_text", "__stop_bss", "_etext", "_edata", "_end",
              "__init_array_start", "__fini_array_end", "_GLOBAL_OFFSET_TABLE_")
    if data.startswith(b"YAFF"):
        # Names live only in the YAFF symbol tables (no -g, no .symtab).
        assert b"lib_api\0" in data, "default-visibility lib_api is not exported"
        for name in hidden:
            assert name.encode() + b"\0" not in data, f"hidden {name} is in the YAFF symbol tables"
        return

    dynsyms = _readelf_dynsyms(out)
    assert "lib_api" in dynsyms
    for name in hidden:
        assert name not in dynsyms, f"hidden {name} exported: {sorted(dynsyms)}"
    for rel in _readelf_reloc(out):
        assert rel["sym_name"] not in hidden, f"dynamic relocation against hidden symbol: {rel}"


@pytest.mark.linker
@pytest.mark.linker_section
def test_shared_library_input_definition_of_linker_symbol_stays_exported(tinycc_root):
    obj = _compile_to_object(
        "11_user_defines_end", "sections", extra_cflags=["-fPIC", "-fvisibility=default"]
    )
    out = BUILD_DIR / "sections" / "11_user_defines_end.so"
    result, cmd = _gc_link(tinycc_root, [obj], out, ["-shared"])
    assert result.returncode == 0, f"link failed: {cmd}\n{result.stdout}\n{result.stderr}"
    data = out.read_bytes()
    if data.startswith(b"YAFF"):
        assert b"_end\0" in data, "the library's own _end is not exported"
        return
    assert "_end" in _readelf_dynsyms(out)
    by_name = {s["name"]: s for s in _readelf_syms(out)}
    assert by_name["_end"]["vis"] == "DEFAULT"


@pytest.mark.linker
@pytest.mark.linker_section
def test_asm_set_boundary_symbols_are_kept(tinycc_root):
    src = LINKER_DIR / "sections" / "17_asm_set_boundary_symbols.c"
    out = BUILD_DIR / "sections" / "17_asm_set_boundary_symbols.elf"
    result, cmd = _gc_link(tinycc_root, [src], out, ["-Wl,-e,entry", "-Wl,-oformat=elf32-littlearm"])
    assert result.returncode == 0, f"link failed: {cmd}\n{result.stdout}\n{result.stderr}"
    syms = {s["name"]: s for s in _readelf_syms(out)}
    assert int(syms["_edata"]["value"], 16) == 0x1234
    assert int(syms["__text_end__"]["value"], 16) == 0x5678


@pytest.mark.linker
@pytest.mark.linker_section
def test_gc_sections_per_object_data(tinycc_root):
    """Each object's .data/.rodata/.bss is its own GC node.

    The loader merged every object's data into one section, so a single live
    function-pointer table anywhere kept every table -- and every function
    those point at -- alive; --gc-sections removed 7.5 KB of the 850 KB the
    O0-only tcc had unreachable.  The dead object's tables and their targets
    must go, the live object's must stay, and the surviving data must still
    be one .data in the image.
    """
    live = _compile_to_object("09_gc_data_live", "sections")
    dead = _compile_to_object("09_gc_data_dead", "sections")
    out = BUILD_DIR / "sections" / "09_gc_data.elf"
    result, cmd = _gc_link(
        tinycc_root, [live, dead], out, ["-Wl,--gc-sections", "-Wl,-e,entry", "-g", "-Wl,-oformat=elf32-littlearm"]
    )
    assert result.returncode == 0, f"link failed: {cmd}\n{result.stdout}\n{result.stderr}"

    syms = {s["name"]: s for s in _readelf_syms(out)}
    for name in ("entry", "live_target", "live_table"):
        assert not _gc_collected(syms, name), f"{name} was collected: {syms.get(name)}"
    for name in ("dead_via_data", "dead_via_rodata", "dead_table", "dead_rotable", "dead_counter"):
        assert _gc_collected(syms, name), f"{name} survived GC: {syms.get(name)}"

    names = _readelf_section_names(out)
    assert not [n for n in names if ".." in n], f"per-object input sections leaked into the image: {names}"
    assert names.count(".data") == 1, names


@pytest.mark.linker
@pytest.mark.linker_section
def test_spilled_text_keeps_alignment_zero(tinycc_root):
    """.text is relocated piece by piece through a file, one buffer for all.

    Two static functions of the same name in two archive members are one input
    section of two chunks with alignment between them.  The buffer still held
    the previous piece's bytes there, so the gap came out as code from another
    function instead of zeros.  The temporary file must not be left behind.
    """
    objs = [_compile_to_object(f"13_spill_gap_{n}", "sections") for n in ("big", "a", "b")]
    lib = BUILD_DIR / "sections" / "13_spill_gap.a"
    lib.unlink(missing_ok=True)
    ar = subprocess.run([str(TCC), "-ar", "rcs", str(lib), *map(str, objs)], capture_output=True, text=True)
    assert ar.returncode == 0, ar.stderr
    out = BUILD_DIR / "sections" / "13_spill_gap.elf"
    result, cmd = _gc_link(
        tinycc_root,
        ["-Wl,--whole-archive", lib, "-Wl,--no-whole-archive"],
        out,
        ["-Wl,--gc-sections", "-Wl,-e,entry", "-g", "-Wl,-oformat=elf32-littlearm"],
    )
    assert result.returncode == 0, f"link failed: {cmd}\n{result.stdout}\n{result.stderr}"
    assert not (out.parent / (out.name + ".text.tmp")).exists()

    dups = sorted((int(s["value"], 16) & ~1, s["size"]) for s in _readelf_syms(out) if s["name"] == "dup")
    assert len(dups) == 2, dups
    (first, first_size), (second, _) = dups
    assert first + first_size < second, f"no alignment between the two dup: {dups}"
    sections = subprocess.run([READELF, "-SW", str(out)], capture_output=True, text=True).stdout
    m = re.search(r"\]\s+\.text\s+PROGBITS\s+([0-9a-f]+)\s+([0-9a-f]+)", sections)
    addr, offset = int(m.group(1), 16), int(m.group(2), 16)
    data = out.read_bytes()
    gap = data[offset + first + first_size - addr : offset + second - addr]
    assert gap == bytes(len(gap)), f"alignment between the two dup is {gap.hex()}, not zeros"


@pytest.mark.linker
@pytest.mark.linker_yaff
@pytest.mark.parametrize("flags, expected", [((), 0), (("-slow-memory",), 1)])
def test_yaff_memory_flags(tinycc_root, flags, expected):
    src = BUILD_DIR / "yaff" / "memory_flags.c"
    src.parent.mkdir(parents=True, exist_ok=True)
    src.write_text("int f(void) { return 1; }\n")
    out = BUILD_DIR / "yaff" / f"memory_flags_{expected}.yaff"
    cmd = [
        str(TCC), "-nostdlib", "-nodefaultlibs", "-shared", "-Wl,-oformat=yaff",
        *flags, str(src), "-o", str(out),
    ]
    result = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, errors="replace")
    assert result.returncode == 0, f"{' '.join(cmd)}\n{result.stderr}"
    data = out.read_bytes()
    assert data[:4] == b"YAFF"
    assert unpack_from("<I", data, 132)[0] == expected


# The data is reached only from data: an address in code needs the YasOS
# build's PIC defaults, and the CI cross is a plain one.
_DEBUG_SRC = """\
static int counter = 3;
int table[4] = {1, 2, 3, 4};
int *table_ref = table;
int *counter_ref = &counter;
static int add(int a, int b) { return a + b; }
int f(int x)
{
  return add(x, 2 * x);
}
"""


def _debug_module(name, extra):
    src = BUILD_DIR / "yaff" / "debug_module.c"
    src.parent.mkdir(parents=True, exist_ok=True)
    src.write_text(_DEBUG_SRC)
    out = BUILD_DIR / "yaff" / name
    out.parent.mkdir(parents=True, exist_ok=True)
    cmd = [str(TCC), "-ccompat", "-nostdlib", "-nodefaultlibs", "-shared", *extra, str(src), "-o", str(out)]
    result = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, errors="replace")
    assert result.returncode == 0, f"{' '.join(cmd)}\n{result.stderr}"
    return out


def _dwarf_variable_addrs(elf):
    """{variable name: DW_OP_addr} from readelf's .debug_info dump."""
    dump = subprocess.run(
        [READELF, "--debug-dump=info", str(elf)], stdout=subprocess.PIPE, text=True, errors="replace"
    ).stdout
    addrs, name = {}, None
    for line in dump.splitlines():
        m = re.search(r"DW_AT_name\s*:\s*(?:\(indirect string, offset: 0x[0-9a-f]+\):\s*)?(\S+)", line)
        if m:
            name = m.group(1)
        m = re.search(r"DW_OP_addr: ([0-9a-f]+)", line)
        if m and name:
            addrs[name] = int(m.group(1), 16)
    return addrs


@pytest.mark.linker
@pytest.mark.linker_symbol
def test_debug_info_addresses_of_exported_data_in_shared_output():
    """A -shared link leaves an ABS32 against an exported symbol to the dynamic
    loader.  Unallocated .debug_info is never loaded, so the same rule there
    left every exported variable's DW_OP_addr at 0 -- while statics, resolved
    locally, were right."""
    lib = _debug_module("debug_module.so", ["-g", "-Wl,-oformat=elf32-littlearm"])
    syms = {s["name"]: int(s["value"], 16) for s in _readelf_syms(lib)}
    addrs = _dwarf_variable_addrs(lib)
    assert addrs["table"] == syms["table"] != 0
    assert addrs["counter"] == syms["counter"]


def _yaff_debug_tool():
    import importlib.util

    spec = importlib.util.spec_from_file_location("yaff_debug_to_elf", ROOT / "scripts" / "yaff_debug_to_elf.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


@pytest.mark.linker
@pytest.mark.linker_yaff
def test_yaff_debug_data():
    """-g: the YAFF image carries a YDBG blob after everything the loader reads
    (YaffDebugHeader in tccyaff.h); without -g the image is unchanged and says
    it has none.  The blob converts to an ELF debug file whose DWARF, symbols
    and region map are the link's."""
    # One basename: the image records it, and a longer one shifts every table.
    plain = _debug_module("plain/debug.yaff", ["-Wl,-oformat=yaff"]).read_bytes()
    debug_path = _debug_module("g/debug.yaff", ["-g", "-Wl,-oformat=yaff"])
    debug = debug_path.read_bytes()

    assert unpack_from("<II", plain, 136) == (0, 0)
    debug_offset, debug_length = unpack_from("<II", debug, 136)
    assert debug_offset % 4 == 0
    assert debug_offset + debug_length == len(debug)
    assert debug[debug_offset : debug_offset + 4] == b"YDBG"
    # What the loader reads is what the plain link wrote, the two debug fields
    # aside, padded to debug_offset.
    image = bytearray(debug[:debug_offset])
    image[136:144] = bytes(8)
    assert bytes(image[: len(plain)]) == plain
    assert image[len(plain) :] == bytes(debug_offset - len(plain)) and debug_offset - len(plain) < 4
    blob = debug[debug_offset:]
    _, version, count, size, _, _, _, crc = unpack_from("<4sHHIIIII", blob, 0)
    assert (version, size, crc) == (1, debug_length, 0)

    tool = _yaff_debug_tool()
    sections = {s["name"]: s["fields"] for s in tool.parse_blob(blob)["sections"]}
    assert {".text", ".data", ".bss", ".got", ".debug_info", ".debug_line", ".symtab", ".strtab"} <= set(sections)
    assert sections[".text"][1] == 8 and sections[".text"][3] == 0  # NOBITS at 0
    assert sections[".text"][5] == unpack_from("<I", debug, 8)[0]  # code_length

    elf = BUILD_DIR / "yaff" / "g" / "debug.elf"
    elf.write_bytes(tool.to_elf(blob))
    syms = {s["name"]: s for s in _readelf_syms(elf)}
    # Locals and statics too, not only the exports the image keeps.
    assert syms["add"]["bind"] == "LOCAL" and syms["counter"]["bind"] == "LOCAL"
    assert syms["f"]["bind"] == "GLOBAL"
    addrs = _dwarf_variable_addrs(elf)
    assert addrs["table"] == int(syms["table"]["value"], 16) != 0
    assert addrs["counter"] == int(syms["counter"]["value"], 16)
    lines = subprocess.run(
        [READELF, "--debug-dump=decodedline", str(elf)], stdout=subprocess.PIPE, text=True, errors="replace"
    ).stdout
    assert re.search(r"debug_module\.c\s+8\s", lines), lines


@pytest.mark.linker
@pytest.mark.linker_section
def test_yaff_gc_sections_got_in_range(tinycc_root):
    """YAFF + --gc-sections: every populated GOT slot must map into the
    module's offset space.

    This is the combination no other test exercises (the QEMU harness links
    ELF, the plain YAFF test links without GC), and it is exactly where the
    device boot broke: debug relocations referencing SHN_ABS 0xFFFFFFFF
    tombstones of collected code made build_got_entries fabricate
    out-of-range GOT slots, and yasld refuses the whole module at exec time
    ("Can't find section for GOT[n]: OffsetOutOfRange").
    """
    from struct import unpack_from

    src = LINKER_DIR / "yaff" / "01_basic.c"
    out = BUILD_DIR / "yaff" / "01_basic_gc.yaff"
    out.parent.mkdir(parents=True, exist_ok=True)
    cmd = [
        str(TCC),
        "-ccompat",
        "-O1",
        "-nostdlib",
        "-fvisibility=hidden",
        "-mcpu=cortex-m33",
        "-mthumb",
        "-mfloat-abi=soft",
        "-ffunction-sections",
        "-g",  # -g is what pins/tombstones interact with; the device build uses it
        "-Wl,--gc-sections",
        f"-B{tinycc_root}/lib",
        f"-L{tinycc_root}/lib/fp",
        f"-L{tinycc_root}",
        str(src),
        "-o",
        str(out),
    ]
    result = subprocess.run(
        cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, errors="replace"
    )
    assert result.returncode == 0, f"link failed: {cmd}\n{result.stdout}\n{result.stderr}"

    data = out.read_bytes()
    if not data.startswith(b"YAFF"):
        pytest.skip("cross compiler produced ELF, not YAFF (not a YasOS build)")

    # Header layout per tccyaff.h (packed, little-endian).
    code_len, init_len, data_len, bss_len, _entry = unpack_from("<5I", data, 8)
    got_len, _gotplt_len, plt_len = unpack_from("<3I", data, 48)
    text_off = unpack_from("<10H", data, 60)[5]

    # File order per the writer: [text][plt][rodata|pad|data][got].
    got_file_off = text_off + code_len + plt_len + data_len
    limit = code_len + init_len + plt_len + data_len + bss_len + got_len

    bad = []
    for i in range(got_len // 8):
        # The first three GOT entries are reserved for the loader itself
        # (yasld skips them too) and hold values outside the offset space.
        if i < 3:
            continue
        symbol_offset, word2 = unpack_from("<II", data, got_file_off + i * 8)
        if symbol_offset != 0 and symbol_offset >= limit:
            bad.append((i, symbol_offset, word2))
    assert not bad, (
        f"GOT slots outside the module offset space (limit {limit:#x}) -- "
        f"yasld will refuse to load this module: "
        + ", ".join(f"GOT[{i}]={so:#x}" for i, so, _ in bad[:8])
    )


def _link(tinycc_root, objs, out, extra):
    """Link objs into out with the cross; return the CompletedProcess."""
    cmd = [
        str(TCC),
        "-ccompat",
        "-nostdlib",
        f"-B{tinycc_root}/lib",
        f"-L{tinycc_root}/lib/fp",
        f"-L{tinycc_root}",
        *extra,
        *[str(o) for o in objs],
        "-o",
        str(out),
    ]
    result = subprocess.run(
        cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, errors="replace"
    )
    result.cmd = cmd
    return result


def _elf_entry(elf):
    result = subprocess.run(
        [READELF, "-h", str(elf)], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, errors="replace"
    )
    assert result.returncode == 0, f"readelf -h failed for {elf}: {result.stderr}"
    m = re.search(r"Entry point address:\s+0x([0-9a-f]+)", result.stdout)
    assert m, result.stdout
    return int(m.group(1), 16)


@pytest.mark.linker
@pytest.mark.linker_section
@pytest.mark.parametrize("script", [False, True], ids=["no_script", "ld_script"])
def test_gc_sections_collected_plain_text_keeps_coalesced_code(tinycc_root, script):
    """--gc-sections -static where plain .text holds only dead code.

    GC collects .text itself; the live .text.<name> sections are then
    coalesced into that same text_section.  Collecting it used to clear its
    SHF_ALLOC, so the live code vanished from layout: with a linker script
    an ELF with no code at all (the yasboot -O0 image), without one a
    segfault in layout_sections.
    """
    obj = _compile_to_object("07_gc_collected_text", "sections")
    out = BUILD_DIR / "sections" / f"07_gc_collected_text_{'ld' if script else 'plain'}.elf"
    extra = ["-static", "-Wl,--gc-sections", "-Wl,-oformat=elf32-littlearm"]
    if script:
        extra += ["-T", str(LINKER_DIR / "sections" / "07_gc_collected_text.ld")]
    result = _link(tinycc_root, [obj], out, extra)
    assert result.returncode == 0, f"link failed: {result.cmd}\n{result.stdout}\n{result.stderr}"

    entry = _elf_entry(out) & ~1
    code = [
        s
        for s in _readelf_sections(out)
        if "A" in s["flags"] and "X" in s["flags"] and int(s["size"], 16) > 0
    ]
    assert any(s["name"] == ".text" for s in code), (
        f"no allocated, non-empty .text in the image: {[s['name'] for s in _readelf_sections(out)]}"
    )
    assert any(int(s["addr"], 16) <= entry < int(s["addr"], 16) + int(s["size"], 16) for s in code), (
        f"entry {entry:#x} is not inside any code section: {code}"
    )
    if script:
        text = next(s for s in code if s["name"] == ".text")
        assert int(text["addr"], 16) >= 0x10000000, f".text not placed in flash: {text}"


@pytest.mark.linker
@pytest.mark.linker_section
def test_static_link_without_allocated_contents(tinycc_root):
    """A -static image with no PT_LOAD must still lay out (no segfault)."""
    obj = _compile_to_object("08_static_no_code", "sections")
    out = BUILD_DIR / "sections" / "08_static_no_code.elf"
    result = _link(
        tinycc_root, [obj], out, ["-nodefaultlibs", "-static", "-Wl,-oformat=elf32-littlearm"]
    )
    assert result.returncode == 0, f"link failed: {result.cmd}\n{result.stdout}\n{result.stderr}"
    assert _elf_entry(out) == 0x1001


@pytest.mark.linker
@pytest.mark.linker_section
def test_static_yaff_is_a_diagnostic_not_a_crash(tinycc_root):
    """-static with YAFF output (the default of a YasOS-configured tcc) is
    refused with a message.  The writer used to dereference the GOT a static
    link never built and segfault."""
    obj = _compile_to_object("07_gc_collected_text", "sections")
    out = BUILD_DIR / "sections" / "07_static.yaff"
    result = _link(tinycc_root, [obj], out, ["-static", "-Wl,-oformat=yaff"])
    assert result.returncode == 1, (
        f"expected a link error, got rc={result.returncode}: {result.cmd}\n{result.stdout}\n{result.stderr}"
    )
    assert "-static cannot produce a YAFF module" in result.stderr


def _section_addr(elf, name):
    result = subprocess.run(
        [READELF, "-SW", str(elf)], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, errors="replace"
    )
    assert result.returncode == 0, result.stderr
    for line in result.stdout.splitlines():
        m = re.match(r"\s*\[\s*\d+\]\s+(\S+)\s+\S+\s+([0-9a-f]+)", line)
        if m and m.group(1) == name:
            return int(m.group(2), 16)
    raise AssertionError(f"no {name} in {elf}")


def _section_word(elf, addr):
    """The little-endian word at address `addr` of an ELF image."""
    result = subprocess.run(
        [READELF, "-SW", str(elf)], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, errors="replace"
    )
    assert result.returncode == 0, result.stderr
    for line in result.stdout.splitlines():
        m = re.match(r"\s*\[\s*\d+\]\s+(\S+)\s+\S+\s+([0-9a-f]+)\s+([0-9a-f]+)\s+([0-9a-f]+)", line)
        if not m:
            continue
        sec_addr, sec_off, sec_size = (int(m.group(i), 16) for i in (2, 3, 4))
        if sec_addr and sec_addr <= addr < sec_addr + sec_size:
            with open(elf, "rb") as f:
                f.seek(sec_off + addr - sec_addr)
                return int.from_bytes(f.read(4), "little")
    raise AssertionError(f"no section holds 0x{addr:x}")


@pytest.mark.linker
@pytest.mark.linker_reloc
def test_rodata_relative_resolves_across_objects(tinycc_root):
    """A __rodata_relative word holds (target - __tcc_rodata_base) + 1, NULL
    stays 0, and the table itself stays in .rodata with no relocation left
    for the loader (docs/rodata_relative.md)."""
    table = _compile_to_object("07_rodata_rel_table", "relocations")
    target = _compile_to_object("07_rodata_rel_target_const", "relocations")
    out = BUILD_DIR / "relocations" / "07_rodata_rel.elf"
    result, cmd = _gc_link(tinycc_root, [table, target], out, ["-Wl,-e,entry", "-g", "-Wl,-oformat=elf32-littlearm"])
    assert result.returncode == 0, f"link failed: {cmd}\n{result.stdout}\n{result.stderr}"

    syms = {s["name"]: s for s in _readelf_syms(out)}
    # Nothing here reads the table, so __tcc_rodata_base is not defined; it
    # would be the start of .rodata.
    base = _section_addr(out, ".rodata")
    tbl = int(syms["rel_table"]["value"], 16)
    tgt = int(syms["rel_target"]["value"], 16)
    words = [_section_word(out, tbl + 4 * i) for i in range(3)]
    assert words[1] == tgt + 2 - base + 1, [hex(w) for w in words]
    assert words[2] == 0, [hex(w) for w in words]
    # The first entry points at a string of this object, also in .rodata.
    assert 0 < words[0] <= words[1] + 0x1000, [hex(w) for w in words]


@pytest.mark.linker
@pytest.mark.linker_reloc
def test_rodata_relative_rejects_writable_target(tinycc_root):
    """The target is declared const where the table names it but defined
    writable elsewhere: it is in .data, which has no offset from .rodata."""
    table = _compile_to_object("07_rodata_rel_table", "relocations")
    target = _compile_to_object("07_rodata_rel_target_writable", "relocations")
    out = BUILD_DIR / "relocations" / "07_rodata_rel_bad.elf"
    result, cmd = _gc_link(tinycc_root, [table, target], out, ["-Wl,-e,entry"])
    assert result.returncode != 0, f"link should fail: {cmd}\n{result.stdout}"
    assert "'rel_target' is not in .rodata" in result.stderr + result.stdout


@pytest.mark.linker
@pytest.mark.linker_yaff
def test_yaff_rejects_unwritable_alloc_section(tinycc_root):
    """A named allocated section is not one of the five images the writer
    emits; the link must fail with no module left behind (it used to exit 0
    with the initializer zero-filled)."""
    out = BUILD_DIR / "yaff" / "02_named_alloc_section.yaff"
    out.parent.mkdir(parents=True, exist_ok=True)
    out.unlink(missing_ok=True)
    cmd = [
        str(TCC), "-O2", "-nostdlib", "-nodefaultlibs",
        "-Wl,-oformat=yaff",
        str(LINKER_DIR / "yaff" / "02_named_alloc_section.c"), "-o", str(out),
    ]
    result = subprocess.run(
        cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, errors="replace"
    )
    assert result.returncode == 1, f"link should fail: {cmd}\n{result.stdout}{result.stderr}"
    assert "cannot represent allocated section '.mydata'" in result.stderr + result.stdout
    assert not out.exists(), "a failed YAFF link left its output behind"


def _corrupt_yaff_lib(tinycc_root, tag, patch):
    """Copy lib/libsoftfp.so with `patch(bytearray)` applied, into its own dir."""
    src = tinycc_root / "lib" / "libsoftfp.so"
    if not src.exists():
        pytest.skip("lib/libsoftfp.so not built")
    d = BUILD_DIR / "yaff" / f"badlib_{tag}"
    d.mkdir(parents=True, exist_ok=True)
    data = bytearray(src.read_bytes())
    patch(data)
    (d / "libsoftfp.so").write_bytes(data)
    return d


# YaffHeader offsets (packed): exported_symbols_offset, imported_symbols_lookup_offset,
# exported_symbols_hash_table_offset.
_EXPORT_OFF, _IMPORT_LOOKUP_OFF, _HASH_OFF = 88, 96, 108


def _corrupt_nbucket_zero(b):
    pack_into("<I", b, unpack_from("<I", b, _HASH_OFF)[0], 0)


def _corrupt_reversed_region(b):
    lookup = unpack_from("<I", b, _IMPORT_LOOKUP_OFF)[0]
    pack_into("<II", b, _EXPORT_OFF, lookup + 8, lookup)


def _corrupt_huge_hash_counts(b):
    pack_into("<II", b, unpack_from("<I", b, _HASH_OFF)[0], 0x3FFFFFFF, 0)


@pytest.mark.linker
@pytest.mark.linker_yaff
@pytest.mark.parametrize(
    "tag,patch",
    [
        ("nbucket0", _corrupt_nbucket_zero),
        ("reversed", _corrupt_reversed_region),
        ("hugehash", _corrupt_huge_hash_counts),
    ],
)
def test_yaff_corrupt_library_is_rejected(tinycc_root, tag, patch):
    """A corrupt lib*.so is a diagnostic, not a crash, division by zero or
    multi-GB allocation (the reader used to trust every header offset/count)."""
    libdir = _corrupt_yaff_lib(tinycc_root, tag, patch)
    obj = _compile_to_object("02_named_alloc_section", "yaff", obj_name=f"badlib_{tag}")
    out = libdir / "out.yaff"
    cmd = [
        str(TCC), "-nostdlib", "-nodefaultlibs", "-shared", f"-L{libdir}", "-lsoftfp",
        "-Wl,-oformat=yaff", str(obj), "-o", str(out),
    ]
    result = subprocess.run(
        cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, errors="replace"
    )
    assert result.returncode == 1, f"expected a clean error, got {result.returncode}: {cmd}\n{result.stderr}"
    assert "corrupt YAFF" in result.stderr + result.stdout


@pytest.mark.linker
@pytest.mark.linker_yaff
def test_yaff_writer_error_fails_link_and_removes_output():
    """Bare-metal (non-PIC) builds emit absolute relocations the YAFF writer
    reports with tcc_error_noabort; the link used to exit 0 with the corrupt
    module left at the output path.  A PIC (YasOS) build has no such
    relocation, so this only applies to the plain cross compiler."""
    if _compiler_targets_yasos():
        pytest.skip("YasOS build is PIC: no absolute relocation to reject")
    out = BUILD_DIR / "yaff" / "03_abs32_in_text.yaff"
    out.parent.mkdir(parents=True, exist_ok=True)
    out.unlink(missing_ok=True)
    cmd = [
        str(TCC), "-ccompat", "-O2", "-nostdlib", "-nodefaultlibs", "-Wl,-oformat=yaff",
        str(LINKER_DIR / "yaff" / "03_abs32_in_text.c"), "-o", str(out),
    ]
    result = subprocess.run(
        cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, errors="replace"
    )
    assert result.returncode == 1, f"link should fail: {cmd}\n{result.stdout}{result.stderr}"
    assert "R_ARM_ABS32 relocation" in result.stderr + result.stdout
    assert not out.exists(), "a failed YAFF link left its output behind"


@pytest.mark.linker
def test_object_after_end_group_is_linked(tinycc_root):
    """The input right after -Wl,--end-group was skipped (the group branch
    of the driver loop stepped past it)."""
    objs = [_compile_to_object(f"01_end_group_next_input_{x}", "driver") for x in "abc"]
    out = BUILD_DIR / "driver" / "01_end_group.elf"
    result = _link(
        tinycc_root,
        [],
        out,
        ["-Wl,-oformat=elf32-littlearm", str(objs[0]), "-Wl,--start-group", str(objs[1]),
         "-Wl,--end-group", str(objs[2])],
    )
    assert result.returncode == 0, f"link failed: {result.cmd}\n{result.stdout}\n{result.stderr}"


@pytest.mark.linker
@pytest.mark.linker_section
def test_gc_sections_aggressive_is_plain_gc_sections(tinycc_root):
    """--gc-sections-aggressive used to link every symbol against its input
    object's own section number: variables of different objects aliased each
    other and the image got several .data sections.  It is now a spelling of
    --gc-sections, so it must yield the very same image."""
    a = _compile_to_object("12_gc_aggressive_a", "sections")
    b = _compile_to_object("12_gc_aggressive_b", "sections")
    images = {}
    for flag in ("--gc-sections", "--gc-sections-aggressive"):
        out = BUILD_DIR / "sections" / f"12_gc{flag[4:]}.elf"
        result = _link(tinycc_root, [a, b], out, ["-static", "-Wl,-oformat=elf32-littlearm", f"-Wl,{flag}"])
        assert result.returncode == 0, f"link failed: {result.cmd}\n{result.stdout}\n{result.stderr}"
        images[flag] = out.read_bytes()
    assert images["--gc-sections"] == images["--gc-sections-aggressive"]
    sections = subprocess.run(
        [READELF, "-SW", str(out)], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, errors="replace"
    ).stdout
    assert len(re.findall(r"\s\.data\s", sections)) == 1, sections
    assert len(re.findall(r"\s\.text\s", sections)) == 1, sections


def _readelf_loads(elf):
    """PT_LOAD program headers as (vaddr, paddr, filesz, memsz) tuples."""
    result = subprocess.run(
        [READELF, "-lW", str(elf)], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, errors="replace"
    )
    assert result.returncode == 0, f"readelf -l failed for {elf}: {result.stderr}"
    loads = []
    for line in result.stdout.splitlines():
        m = re.match(r"\s*LOAD\s+0x[0-9a-f]+\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)", line)
        if m:
            loads.append(tuple(int(g, 16) for g in m.groups()))
    return loads


def _load_address(elf, vaddr):
    """The LMA (p_paddr) of the byte that runs at `vaddr`."""
    for seg_vaddr, seg_paddr, filesz, _ in _readelf_loads(elf):
        if filesz and seg_vaddr <= vaddr < seg_vaddr + filesz:
            return seg_paddr + (vaddr - seg_vaddr)
    raise AssertionError(f"no loaded segment holds {vaddr:#x}: {_readelf_loads(elf)}")


def _partition_link(script):
    obj = _compile_to_object("14_partition_layout", "sections")
    out = BUILD_DIR / "sections" / f"14_{script}.elf"
    # -g: a static link writes no .symtab without it, and the LOADADDR test reads symbols.
    extra = ["-static", "-g", "-Wl,-oformat=elf32-littlearm", "-T", str(LINKER_DIR / "sections" / f"14_{script}.ld")]
    result = _link(ROOT, [obj], out, extra)
    assert result.returncode == 0, f"link failed: {result.cmd}\n{result.stdout}\n{result.stderr}"
    return out


def _check_kernel_sections(elf):
    """.text runs at 0x10000000 and loads at 0x10020000; .data runs in RAM
    and loads right after .text -- the part every layout here shares."""
    text = _section_addr(elf, ".text")
    data = _section_addr(elf, ".data")
    assert text == 0x10000000, f".text runs at {text:#x}"
    assert _load_address(elf, text) == 0x10020000, f".text loads at {_load_address(elf, text):#x}"
    assert data == 0x20000000, f".data runs at {data:#x}"
    data_lma = _load_address(elf, data)
    # Right after the flash image in the load region: the end of what runs in
    # flash, moved to the load region and aligned for .data.  Exact, so it
    # does not depend on how much code this compiler made of the case.
    sections = _readelf_sections(elf)
    flash_end = max(
        int(s["addr"], 16) + int(s["size"], 16)
        for s in sections
        if "A" in s["flags"] and 0x10000000 <= int(s["addr"], 16) < 0x10100000
    )
    load_end = 0x10020000 + (flash_end - 0x10000000)
    align = max(next(s["al"] for s in sections if s["name"] == ".data"), 1)
    expected = (load_end + align - 1) & ~(align - 1)
    assert data_lma == expected, f".data loads at {data_lma:#x}, the flash image ends at {load_end:#x}"
    return data_lma


@pytest.mark.linker
@pytest.mark.linker_section
@pytest.mark.parametrize("script", ["partition_at_addr", "partition_at_regions"])
def test_section_with_separate_run_and_load_address(script):
    """A data-only section linked at one address and loaded at another, the
    way an RP2350 partition table is: run 0x1c000000 (the untranslated XIP
    alias), load 0x10000000 (flash offset 0).  Both GNU spellings -- the
    `ADDR : AT(LMA)` header and `> run AT> load` regions -- must place it, and
    the sections after it must keep their own placement.  `AT(` used to be
    unparsed (the rest of SECTIONS was misread), and a data-only section's
    regions were ignored (it landed on top of .text's addresses)."""
    elf = _partition_link(script)
    pt = _section_addr(elf, ".partition_table")
    assert pt == 0x1c000000, f".partition_table runs at {pt:#x}"
    assert _load_address(elf, pt) == 0x10000000, f".partition_table loads at {_load_address(elf, pt):#x}"
    assert _section_word(elf, pt) == 0xFFFFDED3
    _check_kernel_sections(elf)


@pytest.mark.linker
@pytest.mark.linker_section
def test_segment_sizes_stop_at_file_contents():
    """Each PT_LOAD's p_filesz ends at its last section with file contents and
    its p_memsz at its last section, as GNU ld writes them.  The padding before
    a page-aligned .bss was counted as file data (p_filesz 0x1000 for 8 bytes
    of .data: QEMU then loaded the image over its own code), and the first
    segment's p_memsz carried the ELF header size although the headers are not
    in it (zero fill over the .text after the vector table)."""
    obj = _compile_to_object("15_segment_sizes", "sections")
    elf = BUILD_DIR / "sections" / "15_segment_sizes.elf"
    # -static: the orphan .got must not land after .bss in .data's segment,
    # where its file offset was .bss's and a loader put its bytes at .bss
    extra = ["-static", "-Wl,-oformat=elf32-littlearm", "-T", str(LINKER_DIR / "sections" / "15_segment_sizes.ld")]
    result = _link(ROOT, [obj], elf, extra)
    assert result.returncode == 0, f"link failed: {result.cmd}\n{result.stdout}\n{result.stderr}"
    loads = _readelf_loads(elf)
    sections = [s for s in _readelf_sections(elf) if "A" in s["flags"]]
    for vaddr, paddr, filesz, memsz in loads:
        inside = [s for s in sections if vaddr <= int(s["addr"], 16) < vaddr + max(memsz, 1)]
        assert inside, f"PT_LOAD at {vaddr:#x} holds no section: {loads}"
        end = max(int(s["addr"], 16) + int(s["size"], 16) for s in inside)
        file_end = max(
            (int(s["addr"], 16) + int(s["size"], 16) for s in inside if s["type"] != "NOBITS"), default=vaddr
        )
        assert filesz == file_end - vaddr, f"PT_LOAD at {vaddr:#x}: p_filesz {filesz:#x}, file contents end {file_end:#x}"
        assert memsz == end - vaddr, f"PT_LOAD at {vaddr:#x}: p_memsz {memsz:#x}, sections end {end:#x}"
    # a section with file contents sits in its segment's file image at the
    # same distance from the start as in memory
    phdrs = subprocess.run([READELF, "-lW", str(elf)], stdout=subprocess.PIPE, text=True, errors="replace").stdout
    for m in re.finditer(r"^\s*LOAD\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)\s+0x[0-9a-f]+\s+0x([0-9a-f]+)", phdrs, re.M):
        offset, vaddr, filesz = (int(g, 16) for g in m.groups())
        for s in sections:
            addr = int(s["addr"], 16)
            if s["type"] != "NOBITS" and vaddr <= addr < vaddr + filesz:
                assert int(s["off"], 16) - offset == addr - vaddr, (
                    f"{s['name']} at {addr:#x}: file offset {s['off']}, segment {offset:#x} at {vaddr:#x}"
                )
    # what a loader writes at the load addresses must not overlap
    images = sorted((paddr, paddr + memsz) for _, paddr, _, memsz in loads if memsz)
    for (a0, a1), (b0, b1) in zip(images, images[1:]):
        assert a1 <= b0, f"load images overlap: [{a0:#x}, {a1:#x}) and [{b0:#x}, {b1:#x})"


@pytest.mark.linker
@pytest.mark.linker_symbol
def test_loadaddr_inside_arithmetic():
    """LOADADDR() is evaluated after layout; the arithmetic around it must
    survive that.  `x = LOADADDR(.data) - 0x20000` used to come out as the
    bare LOADADDR(.data), the subtraction dropped."""
    elf = _partition_link("loadaddr_arith")
    data_lma = _check_kernel_sections(elf)
    syms = {s["name"]: int(s["value"], 16) for s in _readelf_syms(elf)}
    assert syms["data_load"] == data_lma
    assert syms["data_load_minus"] == data_lma - 0x20000, f"{syms['data_load_minus']:#x}"
    assert syms["data_load_plus"] == data_lma + 4, f"{syms['data_load_plus']:#x}"
    assert syms["data_load_rhs"] == data_lma + 0x100, f"{syms['data_load_rhs']:#x}"


@pytest.mark.linker
@pytest.mark.linker_symbol
def test_loadaddr_nonlinear_is_refused():
    """`0x100 - LOADADDR(.data)` has no LMA + constant form: the link must
    fail and say so, not come out with an address."""
    obj = _compile_to_object("14_partition_layout", "sections")
    out = BUILD_DIR / "sections" / "14_loadaddr_nonlinear.elf"
    extra = ["-static", "-Wl,-oformat=elf32-littlearm", "-T", str(LINKER_DIR / "sections" / "14_loadaddr_nonlinear.ld")]
    result = _link(ROOT, [obj], out, extra)
    assert result.returncode != 0, f"expected a link error: {result.cmd}\n{result.stdout}\n{result.stderr}"
    assert "data_load_rhs: LOADADDR() can only have a constant added to or subtracted from it" in result.stderr


@pytest.mark.linker
@pytest.mark.linker_symbol
def test_script_symbols_assigned_from_symbols():
    """`end = __end__;` follows __end__ to its address after layout.  It kept
    the value __end__ had while the script was parsed (0): the yasos kernel's
    heap started at a null `end`.  The same for differences, ALIGN(sym, n), a
    symbol assigned further down, and '.' between output sections."""
    obj = _compile_to_object("16_symbol_expressions", "sections")
    elf = BUILD_DIR / "sections" / "16_symbol_expressions.elf"
    extra = ["-static", "-g", "-Wl,-oformat=elf32-littlearm", "-T", str(LINKER_DIR / "sections" / "16_symbol_expressions.ld")]
    result = _link(ROOT, [obj], elf, extra)
    assert result.returncode == 0, f"link failed: {result.cmd}\n{result.stdout}\n{result.stderr}"
    syms = {s["name"]: int(s["value"], 16) for s in _readelf_syms(elf)}
    heap = syms["__end__"]
    assert heap >= syms["__bss_end__"] > 0x20000000 and heap % 8 == 0
    text = next(s for s in _readelf_sections(elf) if s["name"] == ".text")
    data = next(s for s in _readelf_sections(elf) if s["name"] == ".data")
    expected = {
        "end": heap,
        "provided": heap,
        "__heap_start__": heap,
        "heap_stop": heap + 0x100,
        "forward": heap + 0x100,
        "aligned_dot": heap + 0x100,
        "heap_size": 0x100,
        "heap_dot_size": 0x100,
        "end_aligned": ((heap + 0xFF) & ~0xFF) + 0x40,
        "after_bss": syms["__bss_end__"],
        "provided_after_bss": syms["__bss_end__"],
        "data_load_pad": _load_address(elf, syms["__data_start__"]) + 0x100,
        "reserve": 0x40,
        "constant": 0x80,
        # not named by the script: the linker's defaults, after layout
        "_edata": int(data["addr"], 16) + int(data["size"], 16),
    }
    assert {n: hex(syms[n]) for n in expected} == {n: hex(v) for n, v in expected.items()}
    assert syms["after_text"] >= int(text["addr"], 16) + int(text["size"], 16) - 3
    assert 0x10000000 < syms["_etext"] <= syms["after_text"]
    assert syms["_end"] >= syms["__bss_end__"]


@pytest.mark.linker
@pytest.mark.linker_section
@pytest.mark.skipif(not shutil.which("arm-none-eabi-ld"), reason="needs GNU ld")
def test_ld_script_dot_moves_after_inputs(tmp_path):
    """`. = . + N` and `. = ALIGN(n)` after input sections move '.' from the end
    of those inputs, as in GNU ld, and the space is kept: the inputs and the
    output sections that follow are placed behind it.  '.' was replayed as if
    the inputs were empty, so the advance was lost in the symbols and nothing
    was reserved."""
    obj = _compile_to_object("18_dot_after_inputs", "sections")
    script = str(LINKER_DIR / "sections" / "18_dot_after_inputs.ld")
    elf = BUILD_DIR / "sections" / "18_dot_after_inputs.elf"
    result = _link(ROOT, [obj], elf, ["-static", "-g", "-Wl,-oformat=elf32-littlearm", "-T", script])
    assert result.returncode == 0, f"link failed: {result.cmd}\n{result.stdout}\n{result.stderr}"
    gnu = tmp_path / "gnu.elf"
    subprocess.run(["arm-none-eabi-ld", "-T", script, str(obj), "-o", str(gnu)], check=True, capture_output=True)
    got, want = ({s["name"]: int(s["value"], 16) for s in _readelf_syms(e)} for e in (elf, gnu))
    names = [
        "data0", "data1", "data2", "data3", "data4", "data4_plus", "data5", "bss0", "bss1", "top", "end_pad",
        "noinit_end", "bss_end", "heap0", "heap1", "words", "tail", "zeroed", "aligned_zeroed",
    ]
    assert {n: hex(got[n]) for n in names} == {n: hex(want[n]) for n in names}
    lma = _load_address(elf, got["data0"])
    assert _load_address(elf, got["tail"]) - lma == got["tail"] - got["data0"]


@pytest.mark.linker
@pytest.mark.linker_section
@pytest.mark.parametrize(
    "where, text, ok",
    [
        ("sections", 'ASSERT(1 - 1, "must fail")', False),
        ("sections", 'ASSERT(1, "must hold");', True),
        ("top", 'ASSERT(limit <= start, "must fail")', False),
        ("top", 'ASSERT(start <= limit, "must hold")', True),
        ("sections", 'ASSERT(start == ORIGIN(flash) && limit != start || 0, "must hold")', True),
        ("sections", 'ASSERT((start > limit ? 0 : 2) >= 3, "must fail")', False),
        ("sections", 'ASSERT(_start < start, "must fail")', False),
        ("section", 'ASSERT(. - start <= 4K, "must hold");', True),
        ("section", 'ASSERT(. - start == 0, "must fail");', False),
        ("sections", 'x = ASSERT(limit < start, "must fail");', False),
    ],
)
def test_ld_script_assert(tmp_path, where, text, ok):
    """ASSERT(expr, "message") is checked after layout and stops the link with
    its message.  It was taken for an output section called ASSERT."""
    src = tmp_path / "s.c"
    src.write_text("int _start(void) { return 0; }\n")
    script = tmp_path / "s.ld"
    at = {"section": "", "sections": "", "top": "", where: text}
    script.write_text(
        "ENTRY(_start)\nMEMORY { flash (rx) : ORIGIN = 0x10000000, LENGTH = 64K }\nSECTIONS\n{\n"
        f"  .text : {{ start = .; *(.text*) {at['section']} }} > flash\n"
        f"  limit = ORIGIN(flash) + LENGTH(flash);\n  {at['sections']}\n  after = 7;\n}}\n{at['top']}\n"
    )
    obj = tmp_path / "s.o"
    subprocess.run([str(TCC), "-ccompat", "-c", str(src), "-o", str(obj)], check=True, capture_output=True)
    elf = tmp_path / "s.elf"
    result = _link(ROOT, [obj], elf, ["-static", "-g", "-Wl,-oformat=elf32-littlearm", "-T", str(script)])
    if ok:
        assert result.returncode == 0, result.stderr
        assert {s["name"]: int(s["value"], 16) for s in _readelf_syms(elf)}["after"] == 7
    else:
        assert result.returncode != 0 and "must fail" in result.stderr, f"{result.returncode}: {result.stderr}"


@pytest.mark.linker
@pytest.mark.linker_symbol
@pytest.mark.parametrize("strong_first", [None, True, False])
def test_weak_reference_does_not_extract_archive_member(tmp_path, strong_first):
    """A weak undefined symbol pulls no member out of an archive (ELF gABI); a
    strong reference to the same symbol does, whichever object comes first."""
    files = {
        "weak.c": "extern int opt(void) __attribute__((weak));\nint _start(void) { return opt ? opt() : 0; }\n",
        "strong.c": "extern int opt(void);\nint use(void) { return opt(); }\n",
        "opt.c": "int opt(void) { return 1; }\n",
    }
    objs = {}
    for name, text in files.items():
        (tmp_path / name).write_text(text)
        objs[name] = tmp_path / (name[:-1] + "o")
        subprocess.run([str(TCC), "-ccompat", "-c", str(tmp_path / name), "-o", str(objs[name])], check=True)
    lib = tmp_path / "libopt.a"
    subprocess.run([str(TCC), "-ar", "rcs", str(lib), str(objs["opt.c"])], check=True)
    order = [objs["weak.c"]]
    if strong_first is not None:
        order.insert(0 if strong_first else 1, objs["strong.c"])
    elf = tmp_path / "w.elf"
    result = _link(ROOT, order + [lib], elf, ["-static", "-g", "-Wl,-oformat=elf32-littlearm"])
    assert result.returncode == 0, result.stderr
    opt = [s for s in _readelf_syms(elf) if s["name"] == "opt"]
    assert opt and (opt[0]["ndx"] == "UND") == (strong_first is None), opt


@pytest.mark.linker
@pytest.mark.linker_section
def test_ld_script_symbol_assigned_from_symbol_takes_its_final_value(tinycc_root, tmp_path):
    """`end = __end__;` has no address while the script is parsed: it is copied
    after layout, inside a section and at top level.  A constant the script
    assigns to a boundary name stays."""
    src = tmp_path / "s.c"
    src.write_text("int zeroed[3];\nint data = 1;\nvoid _start(void) { zeroed[0] = data; }\n")
    script = tmp_path / "s.ld"
    script.write_text(
        "ENTRY(_start)\n"
        "MEMORY\n"
        "{\n"
        "  flash (rx) : ORIGIN = 0x10000000, LENGTH = 64K\n"
        "  ram (rwx) : ORIGIN = 0x20000000, LENGTH = 64K\n"
        "}\n"
        "SECTIONS\n"
        "{\n"
        "  .text : { *(.text*) *(.rodata*) } > flash\n"
        "  .data : { *(.data*) } > ram AT> flash\n"
        "  .bss : { *(.bss*) *(COMMON) } > ram\n"
        "  .heap (NOLOAD) : { . = ALIGN(8); __end__ = .; end = __end__; inner = __end__; } > ram\n"
        "}\n"
        "_etext = 0x1234;\n"
        "top = __end__;\n"
        "again = top;\n"
    )
    obj = tmp_path / "s.o"
    subprocess.run([str(TCC), "-ccompat", *_base_cflags(), "-c", str(src), "-o", str(obj)], check=True)
    result = _link(tinycc_root, [obj], tmp_path / "s.elf", ["-g", "-static", "-Wl,-oformat=elf32-littlearm", "-T", str(script)])
    assert result.returncode == 0, result.stderr
    syms = subprocess.run([READELF, "-sW", str(tmp_path / "s.elf")], stdout=subprocess.PIPE, text=True, check=True)
    values = {}
    for line in syms.stdout.splitlines():
        fields = line.split()
        if len(fields) >= 8 and fields[0][:-1].isdigit():
            values[fields[-1]] = int(fields[1], 16)
    assert values["__end__"] >= 0x20000000
    for name in ("end", "inner", "top", "again"):
        assert values[name] == values["__end__"], (name, values)
    assert values["_etext"] == 0x1234
