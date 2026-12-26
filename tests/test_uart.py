# SPDX-License-Identifier: EUPL-1.2
"""Observe UART prompts, raw input, terminal restoration and TRAP isolation."""
import fcntl
import os
from pathlib import Path
import select
import signal
import subprocess
import sys
import termios


def receive(stream, count):
    data = bytearray()
    while len(data) < count:
        ready, _, _ = select.select([stream], [], [], 5)
        assert ready, f"UART stalled after {data!r}"
        chunk = os.read(stream.fileno(), count - len(data))
        assert chunk, f"unexpected EOF after {data!r}"
        data.extend(chunk)
    return bytes(data)


def foreground_terminal():
    os.setsid()
    fcntl.ioctl(0, termios.TIOCSCTTY, 0)


def check(assembler, vm, directory):
    source = directory / "uart.s"
    image = directory / "uart.k3b"
    source.write_text("""
    ldi r1, #6000
    ldi r0, #62
    store r0, [r1]
poll:
    load r0, [r1]
    brn r0, poll
    store r0, [r1]
    jmp poll
""")
    subprocess.run([assembler, source, "-o", image], check=True)
    master, slave = os.openpty()
    try:
        before = termios.tcgetattr(slave)
        with subprocess.Popen([vm, "--uart-terminal", "-q", "-s", "0", image],
                              stdin=slave, stdout=subprocess.PIPE,
                              preexec_fn=foreground_terminal) as proc:
            try:
                assert receive(proc.stdout, 1) == b">"
                assert not termios.tcgetattr(slave)[3] & (termios.ECHO | termios.ICANON)
                for key in (b"k", b"\x03", b"\x04", b"\r", b"\n", b"\xff", b"\0"):
                    os.write(master, key)
                    assert receive(proc.stdout, 1) == key
                os.write(master, b"\x1d")
                assert proc.wait(timeout=5) == 128 + signal.SIGINT
            finally:
                if proc.poll() is None:
                    proc.kill()
        assert before == termios.tcgetattr(slave)
    finally:
        os.close(slave)
        os.close(master)

    # TRAP #0 normally invokes the host halt service. With the callback
    # absent it must trap, even though the UART remains operational.
    source.write_text("    ldi r1, #6000\n    load r0, [r1]\n"
                      "    store r0, [r1]\n    trap #0\n")
    subprocess.run([assembler, source, "-o", image], check=True)
    for option in ("--no-syscalls", "--uart-terminal"):
        result = subprocess.run([vm, option, "-q", image], input=b"K",
                                stdout=subprocess.PIPE, timeout=5)
        assert result.returncode == 2 and result.stdout == b"K", result


if __name__ == "__main__":
    check(sys.argv[1], sys.argv[2], Path(sys.argv[3]))
