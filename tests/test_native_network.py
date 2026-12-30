#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Exercise the Linux Internet checksum object and wire layouts in the K3 VM.

Requires a network_defconfig workdir from probe-native-prepare.py. This checks
packet construction in memory, not a socket, network transfer, or Linux boot.
"""
import argparse
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
ASM = os.environ.get("K3ASM", ROOT / "build/k3asm")
VM = os.environ.get("K3VM", ROOT / "build/k3vm")
STACK = 2743 * 729  # End of the one stack page mapped by --stack.


def checksum(data):
    data += bytes(len(data) % 2)
    total = sum(n for (n,) in struct.iter_unpack("!H", data))
    while total >> 16:
        total = (total & 65535) + (total >> 16)
    return 65535 - total


def expected_packets():
    addresses = bytes([127, 0, 0, 1, 127, 0, 0, 2])
    icmp = struct.pack("!BBHHH", 8, 0, 0, 0xabcd, 0x102) + bytes([255, 128, 1, 0, 27])
    ip = struct.pack("!BBHHHBBH", 0x45, 0, 20 + len(icmp), 0x4567, 0x4000, 64, 1, 0) + addresses
    tcp = struct.pack("!HHIIHHHH", 12345, 443, 0, 0, 0x5002, 65535, 0, 0)
    pseudo = addresses + struct.pack("!BBH", 0, 6, len(tcp))

    def fill(packet, offset, prefix=b""):
        word = struct.pack("!H", checksum(prefix + packet))
        return packet[:offset] + word + packet[offset + 2:]

    return {"g_frame": fill(ip, 10) + fill(icmp, 2), "g_segment": fill(tcp, 16, pseudo)}


def run(*args):
    result = subprocess.run(args, capture_output=True, text=True, timeout=180)
    if result.returncode:
        raise RuntimeError(f"{args[0]} failed ({result.returncode})\n"
                           f"{result.stdout[-400:]}\n{result.stderr[-1500:]}")
    return result.stdout


def build(work):
    source, out = work / "source", work / "out"
    report = json.loads((work / "report.json").read_text())
    if [(s["stage"], s["exit"]) for s in report["stages"]] != [
        ("network_defconfig", 0), ("prepare", 0)
    ]:
        raise ValueError("expected a prepared network_defconfig shadow")
    options = set((out / ".config").read_text().splitlines())
    if not {"CONFIG_NET=y", "CONFIG_INET=y", "CONFIG_GENERIC_CSUM=y"} <= options:
        raise ValueError("missing Linux IPv4 or generic checksum support")
    objects = []
    for name in ("k3-net-wire", "k3-net-metadata", "k3-net-device", "k3-net-netlink",
                 "k3-net-lookup", "k3-net-neighbour", "k3-net-dst", "k3-net-bpf",
                 "k3-net-socket", "k3-net-program"):
        unit = source / "arch/k3/lib" / (name + ".c")
        if unit.resolve() != unit or unit.is_symlink():
            raise ValueError("expected a private architecture directory")
        shutil.copyfile(ROOT / "tests/linux" / unit.name, unit)
        objects.append(f"arch/k3/lib/{name}.o")
    objects.extend(["lib/checksum.o", "arch/k3/lib/alloc_math.o", "arch/k3/lib/bitops.o",
                    "arch/k3/lib/wire_bits.o", "arch/k3/lib/math54.o",
                    "arch/k3/lib/atomic_linux.o", "arch/k3/lib/irqflags.o",
                    "arch/k3/lib/div54.o", "arch/k3/lib/preempt.o",
                    "arch/k3/lib/native/atomic.o", "arch/k3/lib/native/control.o"])
    run("make", "-C", source, f"O={out}", "ARCH=k3", f"CC={ROOT}/tools/k3-linux-cc",
        f"LD={ROOT}/tools/k3-linux-ld", *objects)
    return {Path(target).stem: out / target for target in objects}


def execute(objects, tmp, test, packets):
    entry, start = tmp / "entry.s", tmp / "entry.o"
    entry.write_text(f".global _start\n.extern fn_{test}\n_start: call fn_{test}\nhalt\n")
    run(ASM, "-r", entry, "-o", start)
    image, symbols = tmp / "wire.k3b", tmp / "wire.json"
    for base in (1000000, (3 ** 27 - 1) // 2 + 1000):
        run(sys.executable, ROOT / "tools/k3ld.py", "--assembler", ASM, "--base", str(base),
            "--map", symbols, start, *objects, "-o", image)
        exports = json.loads(symbols.read_text())["exports"]
        dump = run(VM, "--control", "--no-syscalls", "--stack", str(STACK), "-d", "-m", image)
        for line in ("r0 = 0\n", f"r7 = {STACK}\n", "status=halted "):
            if line not in dump:
                raise AssertionError(dump[:140] + dump[-100:])
        memory = {int(k): int(v) for k, v in re.findall(r"mem\[(\d+)\] = (-?\d+)", dump)}
        for name, expected in packets.items():
            actual = bytes(memory.get(exports[name] + i, 0) for i in range(len(expected)))
            if actual != expected:
                raise AssertionError(f"{name}: {actual.hex()} != {expected.hex()}")
        print(f"base {base}: {test} passed")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--workdir", required=True, type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="k3-net-wire-") as directory:
        objects = build(args.workdir.resolve())
        tmp = Path(directory)
        atomic = [objects[key] for key in ("atomic_linux", "irqflags", "atomic", "control")]
        execute([objects["k3-net-wire"], objects["checksum"]], tmp,
                "k3_net_wire", expected_packets())
        execute([objects["k3-net-metadata"]], tmp, "k3_net_metadata", {})
        execute([objects["k3-net-device"], objects["div54"], *atomic], tmp, "k3_net_device", {})
        execute([objects["k3-net-netlink"], objects["wire_bits"]], tmp, "k3_net_netlink", {})
        execute([objects["k3-net-lookup"]], tmp, "k3_net_lookup", {})
        execute([objects["k3-net-lookup"]], tmp, "k3_net_mask", {})
        execute([objects["k3-net-neighbour"], objects["alloc_math"], objects["bitops"], *atomic],
                tmp, "k3_net_neighbour", {})
        route = [objects["k3-net-dst"], objects["math54"], objects["div54"],
                 objects["wire_bits"], *atomic]
        execute(route, tmp, "k3_net_dst", {})
        execute(route, tmp, "k3_net_fib", {})
        execute([objects["k3-net-bpf"]], tmp, "k3_net_bpf", {})
        execute([objects["k3-net-bpf"]], tmp, "k3_net_btf", {})
        execute([objects["k3-net-program"]], tmp, "k3_net_program", {})
        execute([objects["k3-net-socket"], objects["preempt"], objects["bitops"], *atomic],
                tmp, "k3_net_socket", {})
