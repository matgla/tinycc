"""One QEMU per test process, reused for every guest run.

Starting qemu-system-arm costs ~25 ms of CPU on an idle host and ~65 ms when
every core runs a test worker -- most of an execution test.  So each pytest
worker keeps one QEMU, paused, and drives it through its gdbstub (no gdb
involved): per run it resets the machine, writes the image's PT_LOAD segments,
sets SP/PC from the vector table and continues to a breakpoint on _exit, whose
r0 is the exit status.

What a fresh QEMU gave a run, a reused one gives too:
  * `system_reset` resets the CPU and the devices and copies back every ROM
    blob -- here the `-kernel`, an ELF of zeros over the flash.  A -kernel
    and no loader device: semihosting's command line is the kernel's path,
    so argc is 1 as for a fresh run (925_complex_mixed_widths reads argc);
  * RAM is a file in /dev/shm (the machine's memory backend) whose pages are
    dropped before each run, so it reads as zero as in a new process.  Not a
    ROM blob too: newlib's crt0 takes its stack pointer and heap limit from
    SYS_HEAPINFO, which QEMU derives from the largest gap between ROM blobs in
    RAM -- with RAM free of blobs that gap ends where it ends for a fresh run;
  * output is what semihosting wrote to QEMU's stdout during the run;
  * a run that leaves through SYS_EXIT itself (boot.S's fault handlers) ends
    QEMU as before: the stub reports the status ('W' packet) and the next run
    starts a new QEMU.

Anything else -- arguments (`-append`), an image outside the zeroed ranges, no
_exit symbol -- runs on a fresh QEMU as before (`acquire` returns None).
TCC_IRTEST_PERSISTENT_QEMU=0 turns it off.

A QEMU that does not come up (exits at start, or its gdbstub never answers)
turns it off too, for that machine in this process: a RuntimeWarning carries
QEMU's output and exit status, and every later run takes a fresh QEMU.  The
reuse only saves time, and a fresh QEMU is the reference it imitates; starting
the broken one again for each test is what hung `make test-ir` (two 10 s
connect timeouts per test on every worker).  If QEMU itself is broken, the
fresh runs fail with its own error.

The gdbstub socket lives in a short private directory under $XDG_RUNTIME_DIR
or /tmp, not with the other scratch files under $TMPDIR: an AF_UNIX path holds
107 bytes, and a long TMPDIR made QEMU fail to create the socket.  The RAM file
is unlinked once QEMU has mapped it, so no run, failed start or killed worker
leaves 16 MB behind in /dev/shm.
"""

import atexit
import os
import re
import select
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import time
import warnings
from pathlib import Path

# mps2-an505 as tests/ir_tests/qemu/mps2-an505/linker_script.ld uses it:
# the flash (zeroed by a ROM blob), the board RAM (its memory backend).
FLASH = {"mps2-an505": (0x10000000, 512 << 10)}
RAM = {"mps2-an505": (0x80000000, 16 << 20)}

# boot.S: 86 vectors, then the marker word and &_exit.
_MARKER_OFFSET = 86 * 4
_MARKER = 0x58454354  # "TCEX"

# sizeof(sockaddr_un.sun_path) on Linux, less the terminating NUL.
_SUN_PATH_MAX = 107

_PT_LOAD = 1
_SHT_SYMTAB = 2


try:
    import ctypes
    _libc = ctypes.CDLL(None, use_errno=True)
    _libc_fallocate = _libc.fallocate
    _libc_fallocate.argtypes = [ctypes.c_int, ctypes.c_int, ctypes.c_long, ctypes.c_long]
except (OSError, AttributeError):
    _libc_fallocate = None


def _zero_elf(base, size):
    """An ARM ELF32 executable: one PT_LOAD of `size` zero bytes at `base`."""
    ehsize, phsize = 52, 32
    off = ehsize + phsize
    ident = b"\x7fELF\x01\x01\x01" + bytes(9)
    eh = ident + struct.pack("<HHIIIIIHHHHHH", 2, 40, 1, base, ehsize, 0, 0x05000200,
                             ehsize, phsize, 1, 40, 0, 0)
    ph = struct.pack("<IIIIIIII", _PT_LOAD, off, base, base, size, size, 7, 4)
    return eh + ph + bytes(size)


class ElfImage:
    """The PT_LOAD segments and the symbols a run needs, of an ELF32 LE image."""

    def __init__(self, path):
        data = Path(path).read_bytes()
        if data[:4] != b"\x7fELF" or data[4] != 1 or data[5] != 1:
            raise ValueError("not an ELF32 little-endian image")
        (e_phoff, e_shoff, _flags, _ehsize, e_phentsize, e_phnum, e_shentsize, e_shnum,
         _shstrndx) = struct.unpack_from("<IIIHHHHHH", data, 0x1C)
        self.segments = []  # (address, bytes, memsz)
        for i in range(e_phnum):
            p_type, p_offset, _vaddr, p_paddr, p_filesz, p_memsz, _f, _a = struct.unpack_from(
                "<IIIIIIII", data, e_phoff + i * e_phentsize)
            if p_type == _PT_LOAD and p_memsz:
                self.segments.append((p_paddr, data[p_offset:p_offset + p_filesz], p_memsz))
        self.symbols = {}
        for i in range(e_shnum):
            (_name, sh_type, _fl, _addr, sh_offset, sh_size, sh_link, _info, _al,
             sh_entsize) = struct.unpack_from("<IIIIIIIIII", data, e_shoff + i * e_shentsize)
            if sh_type != _SHT_SYMTAB:
                continue
            str_off = struct.unpack_from("<IIIIIIIIII", data, e_shoff + sh_link * e_shentsize)[4]
            for off in range(sh_offset, sh_offset + sh_size, sh_entsize or 16):
                st_name, st_value = struct.unpack_from("<II", data, off)
                end = data.index(b"\0", str_off + st_name)
                self.symbols.setdefault(data[str_off + st_name:end].decode(errors="replace"), st_value)

    def vector(self, address):
        """The two words at `address` (initial SP, reset PC)."""
        for base, blob, _ in self.segments:
            if base <= address and address + 8 <= base + len(blob):
                return struct.unpack_from("<II", blob, address - base)
        return None


class StartError(RuntimeError):
    """QEMU did not come up: it exited, or its gdbstub never answered."""


def _socket_dir():
    """A new private directory whose `gdb` entry fits sun_path."""
    for base in (os.environ.get("XDG_RUNTIME_DIR"), "/tmp"):
        if not base or not os.path.isdir(base) or not os.access(base, os.W_OK | os.X_OK):
            continue
        d = tempfile.mkdtemp(prefix="tccq", dir=base)
        if len(os.fsencode(os.path.join(d, "gdb"))) <= _SUN_PATH_MAX:
            return Path(d)
        os.rmdir(d)
    raise StartError("no directory short enough for the gdbstub socket")


class _Gdb:
    """The few remote-protocol requests a run needs, ack mode off."""

    def __init__(self, path, timeout=10.0, proc=None):
        deadline = time.monotonic() + timeout
        while True:
            try:
                self.sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
                self.sock.connect(path)
                break
            except OSError as e:
                self.sock.close()
                if proc is not None and proc.poll() is not None:
                    raise StartError(f"qemu-system-arm exited with status {proc.returncode}"
                                     " before its gdbstub came up") from e
                if time.monotonic() > deadline:
                    raise StartError(f"no gdbstub at {path} after {timeout:g} s: {e}") from e
                time.sleep(0.002)
        self.buf = b""
        self.sock.sendall(b"+")
        self.request("QStartNoAckMode", ack=True)

    def _send(self, payload, ack=False):
        data = payload.encode() if isinstance(payload, str) else payload
        self.sock.sendall(b"$" + data + b"#%02x" % (sum(data) & 0xFF))
        if ack:
            self._read_until(lambda: b"+" in self.buf, 10.0)
            self.buf = self.buf[self.buf.index(b"+") + 1:]

    def _read_until(self, done, timeout):
        deadline = time.monotonic() + timeout
        while not done():
            left = deadline - time.monotonic()
            if left <= 0 or not select.select([self.sock], [], [], left)[0]:
                raise TimeoutError("gdbstub did not answer")
            chunk = self.sock.recv(65536)
            if not chunk:
                raise ConnectionError("gdbstub closed")
            self.buf += chunk

    def packet(self, timeout=10.0):
        """The next packet's payload (acks dropped)."""
        def have():
            i = self.buf.find(b"$")
            return i >= 0 and self.buf.find(b"#", i) >= 0 and len(self.buf) >= self.buf.find(b"#", i) + 3
        self._read_until(have, timeout)
        i = self.buf.find(b"$")
        j = self.buf.find(b"#", i)
        payload = self.buf[i + 1:j]
        self.buf = self.buf[j + 3:]
        return payload.decode(errors="replace")

    def poll_packet(self):
        """A packet if one has arrived, else None (never blocks)."""
        while select.select([self.sock], [], [], 0)[0]:
            chunk = self.sock.recv(65536)
            if not chunk:
                raise ConnectionError("gdbstub closed")
            self.buf += chunk
        i = self.buf.find(b"$")
        if i >= 0:
            j = self.buf.find(b"#", i)
            if j >= 0 and len(self.buf) >= j + 3:
                return self.packet()
        return None

    def request(self, payload, ack=False):
        self._send(payload, ack=ack)
        while True:
            reply = self.packet()
            if not reply.startswith("O") or reply == "OK":
                return reply

    def monitor(self, command):
        return self.request("qRcmd," + command.encode().hex())

    def write(self, address, blob):
        step = 1024
        for off in range(0, len(blob), step):
            part = blob[off:off + step]
            reply = self.request("M%x,%x:%s" % (address + off, len(part), part.hex()))
            if reply != "OK":
                raise RuntimeError("memory write at 0x%x: %s" % (address + off, reply))

    def set_reg(self, n, value):
        reply = self.request("P%x=%s" % (n, struct.pack("<I", value & 0xFFFFFFFF).hex()))
        if reply != "OK":
            raise RuntimeError("register %d: %s" % (n, reply))

    def reg(self, n):
        return struct.unpack("<I", bytes.fromhex(self.request("p%x" % n)[:8]))[0]

    def close(self):
        try:
            self.sock.close()
        except OSError:
            pass


class _Machine:
    """A paused QEMU and its gdbstub."""

    def __init__(self, machine, scratch):
        self.machine = machine
        self.dead = False
        self.dir = self.sock_dir = None
        self.ram_fd = self.ram_path = None
        self.out = self.reader = self.proc = self.gdb = None
        try:
            self._start(machine, scratch)
        except BaseException as e:
            output = self._output()
            self.kill()
            if isinstance(e, Exception) and not isinstance(e, StartError):
                e = StartError(f"{type(e).__name__}: {e}")
            if isinstance(e, StartError):
                raise StartError(f"{e}; its output:\n{output}" if output else str(e)) from None
            raise

    def _start(self, machine, scratch):
        self.dir = Path(tempfile.mkdtemp(prefix="qemu_", dir=scratch))
        self.out_path = self.dir / "out"
        fbase, fsize = FLASH[machine]
        z = self.dir / "zero.elf"
        z.write_bytes(_zero_elf(fbase, fsize))
        loaders = ["-kernel", str(z)]
        self.ram_size = RAM[machine][1]
        fd, ram_path = tempfile.mkstemp(prefix="tcc_qemu_ram_", dir="/dev/shm")
        self.ram_fd, self.ram_path = fd, ram_path
        os.ftruncate(fd, self.ram_size)
        ram = ["-object", f"memory-backend-file,id=ram0,size={self.ram_size},mem-path={ram_path},share=on",
               "-machine", f"{machine},memory-backend=ram0"]
        self.sock_dir = _socket_dir()
        sock = self.sock_dir / "gdb"
        self.out = open(self.out_path, "ab")
        self.reader = open(self.out_path, "rb", buffering=0)
        self.proc = subprocess.Popen(
            ["qemu-system-arm", *ram, "-nographic", "-S",
             "-semihosting-config", "enable=on,target=native",
             "-chardev", f"socket,id=gdb0,path={sock},server=on,wait=off", "-gdb", "chardev:gdb0",
             *loaders],
            stdin=subprocess.DEVNULL, stdout=self.out, stderr=subprocess.STDOUT)
        self.gdb = _Gdb(str(sock), proc=self.proc)
        # The stub answered (QStartNoAckMode), so QEMU is past machine init and
        # has the RAM file mapped: drop its name.  zero_ram works on the fd.
        os.unlink(ram_path)
        self.ram_path = None

    def _output(self):
        """What QEMU printed so far (stdout and stderr), for an error."""
        try:
            return self.out_path.read_text(errors="replace").strip()[-4000:]
        except (OSError, AttributeError):
            return ""

    def zero_ram(self):
        """Drop every RAM page: the guest reads zeros again (QEMU is paused)."""
        if _libc_fallocate is not None and _libc_fallocate(self.ram_fd, 3, 0, self.ram_size) == 0:
            return  # FALLOC_FL_PUNCH_HOLE | FALLOC_FL_KEEP_SIZE
        os.pwrite(self.ram_fd, bytes(self.ram_size), 0)

    def kill(self):
        self.dead = True
        if self.ram_fd is not None:
            try:
                os.close(self.ram_fd)
            except OSError:
                pass
            self.ram_fd = None
        if self.ram_path is not None:
            try:
                os.unlink(self.ram_path)
            except OSError:
                pass
            self.ram_path = None
        if self.gdb is not None:
            self.gdb.close()
        if self.proc is not None:
            if self.proc.poll() is None:
                self.proc.kill()
            self.proc.wait()
        for f in (self.out, self.reader):
            if f is not None:
                f.close()
        for d in (self.dir, self.sock_dir):
            if d is not None:
                shutil.rmtree(d, ignore_errors=True)


class _GuestProc:
    """What tests read of a SubprocessSUT's Popen: poll() and kill()."""

    def __init__(self, sut):
        self._sut = sut

    def poll(self):
        return self._sut._poll()

    def kill(self):
        self._sut._abort()

    @property
    def returncode(self):
        return self._sut.exitstatus


class PersistentSUT:
    """One guest run on a reused QEMU, with SubprocessSUT's interface."""

    _POLL_MIN_S = 0.0005
    _POLL_MAX_S = 0.016

    def __init__(self, pool, m, exit_addr):
        self._pool, self._m, self._exit_addr = pool, m, exit_addr
        self._buffer = ""
        self.match = None
        self.exitstatus = None
        self.logfile = None
        self._proc = _GuestProc(self)
        self._finished = False
        self._reusable = False
        self._closed = False

    # -- run state --------------------------------------------------------
    def _finish(self, status, reusable):
        self._finished = True
        self.exitstatus = status
        if reusable:
            # The next image has its _exit elsewhere.
            try:
                reusable = self._m.gdb.request("z0,%x,2" % (self._exit_addr & ~1)) == "OK"
            except (OSError, TimeoutError, ConnectionError):
                reusable = False
        # A machine not to reuse is dropped in close(), once the rest of its
        # output has been read.
        self._reusable = reusable

    def _poll(self):
        """None while the guest runs, else its exit status."""
        if self._finished:
            return self.exitstatus
        try:
            reply = self._m.gdb.poll_packet()
        except (ConnectionError, OSError):
            rc = self._m.proc.wait()
            self._finish(rc, False)
            return self.exitstatus
        if reply is None:
            return None
        if reply.startswith("W") and len(reply) >= 3:
            # SYS_EXIT: QEMU reports the status and exits.
            self._m.proc.wait()
            self._finish(int(reply[1:3], 16), False)
        elif reply.startswith(("T", "S")):
            pc = self._m.gdb.reg(15)
            if pc & ~1 == self._exit_addr & ~1:
                self._finish(self._m.gdb.reg(0) & 0xFF, True)
            else:
                self._finish(-1, False)
        else:
            self._finish(-1, False)
        return self.exitstatus

    def _abort(self, status=-9):
        """End the run as a kill (-9) or SubprocessSUT.close's terminate (-15)."""
        if not self._finished:
            self._finish(status, False)
            self._m.gdb.close()
            if self._m.proc.poll() is None:
                self._m.proc.kill()

    def isalive(self):
        return self._poll() is None

    # -- output -----------------------------------------------------------
    def _read(self, size=4096, bound=True):
        # 4 KB at a time, as SubprocessSUT: the buffer is bounded, and reading
        # everything at once would drop lines expect() has not reached yet.
        data = self._m.reader.read() if size is None else self._m.reader.read(size)
        if data:
            if self.logfile is not None:
                try:
                    self.logfile.write(data)
                    self.logfile.flush()
                except Exception:
                    pass
            from qemu_run import _normalize_newlines
            self._buffer += _normalize_newlines(data)
            if bound and len(self._buffer) > 256_000:
                self._buffer = self._buffer[-128_000:]
        return data

    def expect(self, pattern, timeout=1):
        if isinstance(pattern, (bytes, bytearray)):
            pattern = pattern.decode("utf-8", errors="replace")
        regex = pattern if hasattr(pattern, "search") else re.compile(pattern)
        deadline = time.monotonic() + float(timeout)
        idle = self._POLL_MIN_S
        while True:
            m = regex.search(self._buffer)
            if m is not None:
                self.match = m
                self._buffer = self._buffer[m.end():]
                return m
            exited = self._poll() is not None
            chunk = self._read()
            if chunk:
                idle = self._POLL_MIN_S
                continue
            if exited:
                if self._buffer and not self._buffer.endswith("\n"):
                    self._buffer += "\n"
                m = regex.search(self._buffer)
                if m is not None:
                    self.match = m
                    self._buffer = self._buffer[m.end():]
                    return m
                raise TimeoutError(f"Pattern not found before process exit: {pattern!r}")
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                raise TimeoutError(f"Timeout waiting for pattern: {pattern!r}")
            # The stub's socket turns readable when the guest stops: no sleep
            # past the end of a run.
            select.select([self._m.gdb.sock], [], [], min(idle, remaining))
            idle = min(idle * 2, self._POLL_MAX_S)

    def read_remaining(self):
        self._read(size=None, bound=False)
        text = self._buffer
        self._buffer = ""
        return text

    def wait(self, timeout=None):
        deadline = None if timeout is None else time.monotonic() + timeout
        while self._poll() is None:
            left = None if deadline is None else deadline - time.monotonic()
            if left is not None and left <= 0:
                raise subprocess.TimeoutExpired("qemu (persistent)", timeout)
            select.select([self._m.gdb.sock], [], [], 0.05 if left is None else min(0.05, left))
        return self.exitstatus

    def setwinsize(self, *_a, **_k):
        return

    def close(self):
        if self._closed:
            return
        self._closed = True
        if not self._finished:
            # A test that stops reading: as SubprocessSUT.close, give it a
            # second, then end it.
            try:
                self.wait(timeout=1)
            except subprocess.TimeoutExpired:
                self._abort(-15)
        self._read(size=None, bound=False)
        if self.exitstatus is None:
            self.exitstatus = -1
        if self._reusable:
            self._pool.release(self._m)
        else:
            self._pool.discard(self._m)


class Pool:
    def __init__(self):
        self._free = {}
        self._scratch = None
        self._broken = {}  # machine -> why its QEMU did not start

    def _scratch_dir(self):
        if self._scratch is None:
            self._scratch = tempfile.mkdtemp(prefix="tcc_qemu_pool_")
            atexit.register(self.shutdown)
        return self._scratch

    def discard(self, m):
        if self._free.get(m.machine) is m:
            del self._free[m.machine]
        m.kill()

    def release(self, m):
        if not m.dead:
            self._free[m.machine] = m

    def shutdown(self):
        for m in list(self._free.values()):
            m.kill()
        self._free.clear()
        if self._scratch:
            shutil.rmtree(self._scratch, ignore_errors=True)

    def acquire(self, machine, kernel_file, args=None):
        """A started PersistentSUT, or None: run this one on a fresh QEMU."""
        if args or machine not in FLASH or os.environ.get("TCC_IRTEST_PERSISTENT_QEMU", "1") == "0":
            return None
        if machine in self._broken:
            return None
        try:
            img = ElfImage(kernel_file)
        except (OSError, ValueError, struct.error):
            return None
        ranges = [FLASH[machine], RAM[machine]]
        # boot.S puts "TCEX" and &_exit right after the vector table (the
        # images have no symbol table); a symbol, where there is one, works too.
        exit_addr = img.symbols.get("_exit")
        marker = img.vector(ranges[0][0] + _MARKER_OFFSET)
        if marker is not None and marker[0] == _MARKER:
            exit_addr = marker[1]
        if not exit_addr or not img.segments:
            return None
        for base, _blob, memsz in img.segments:
            if not any(b <= base and base + memsz <= b + s for b, s in ranges):
                return None
        sp_pc = img.vector(ranges[0][0])
        if sp_pc is None:
            return None
        for attempt in (0, 1):
            m = self._free.pop(machine, None)
            try:
                if m is None or m.proc.poll() is not None:
                    if m is not None:
                        m.kill()
                        m = None
                    try:
                        m = _Machine(machine, self._scratch_dir())
                    except StartError as e:
                        self._disable(machine, e)
                        return None
                m.out.truncate(0)
                m.reader.seek(0)
                m.zero_ram()
                if m.gdb.monitor("system_reset") != "OK":
                    raise RuntimeError("system_reset refused")
                for base, blob, _memsz in img.segments:
                    if blob:
                        m.gdb.write(base, blob)
                m.gdb.set_reg(13, sp_pc[0])
                m.gdb.set_reg(15, sp_pc[1] & ~1)
                m.gdb.set_reg(25, 1 << 24)  # xPSR: Thumb
                if m.gdb.request("Z0,%x,2" % (exit_addr & ~1)) != "OK":
                    raise RuntimeError("breakpoint refused")
                m.gdb._send("c")
                sut = PersistentSUT(self, m, exit_addr)
                return sut
            except (OSError, RuntimeError, TimeoutError, ConnectionError):
                if m is not None:
                    m.kill()
                if attempt:
                    return None
        return None

    def _disable(self, machine, err):
        """No reused QEMU for `machine` in this process: fresh ones from now on."""
        self._broken[machine] = str(err)
        msg = (f"qemu_persistent: the reused QEMU for {machine} did not start; this process "
               f"runs every test on a fresh QEMU instead.\n{err}")
        print(msg, file=sys.stderr, flush=True)
        warnings.warn(msg, RuntimeWarning, stacklevel=3)


POOL = Pool()
