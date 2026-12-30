#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Build Linux loopback and exercise packet and socket helpers in the K3 VM.

Requires a network_defconfig workdir from probe-native-prepare.py. This checks
packet construction in memory, not a socket, network transfer, or Linux boot.
"""
import argparse
import hashlib
import hmac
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
                 "k3-net-socket", "k3-net-program", "k3-net-ether", "k3-net-compat",
                 "k3-net-queue", "k3-net-filter", "k3-net-formats", "k3-net-address",
                 "k3-net-discovery", "k3-net-route", "k3-net-ipv4", "k3-net-buckets",
                 "k3-net-udp", "k3-net-ping", "k3-net-fields", "k3-net-sha2", "k3-net-xdp",
                 "k3-net-inet", "k3-net-ecn",
                 "k3-net-selectors", "k3-net-sockflags", "k3-net-fixup", "k3-net-icmp",
                 "k3-net-datagram", "k3-net-nla", "k3-net-dim", "k3-net-mac", "k3-net-gro"):
        unit = source / "arch/k3/lib" / (name + ".c")
        if unit.resolve() != unit or unit.is_symlink():
            raise ValueError("expected a private architecture directory")
        shutil.copyfile(ROOT / "tests/linux" / unit.name, unit)
        objects.append(f"arch/k3/lib/{name}.o")
    objects.extend(["drivers/net/loopback.o", "net/ipv4/protocol.o", "net/ipv4/ping.o",
                    "net/ethernet/eth.o", "net/socket.o", "net/core/datagram.o",
                    "net/ipv4/ip_input.o", "net/ipv4/icmp.o",
                    "lib/dim/dim.o", "lib/dim/net_dim.o", "lib/dim/rdma_dim.o",
                    "net/netlink/policy.o", "lib/net_utils.o", "lib/hex_tables.o",
                    "lib/nlattr.o", "lib/kobject_uevent.o", "lib/crypto/sha256.o",
                    "lib/checksum.o", "arch/k3/lib/bitmap_native.o",
                    "arch/k3/lib/alloc_math.o", "arch/k3/lib/bitops.o",
                    "arch/k3/lib/swab_native.o", "arch/k3/lib/wire_bits.o", "arch/k3/lib/math54.o",
                    "arch/k3/lib/atomic_linux.o", "arch/k3/lib/irqflags.o",
                    "arch/k3/lib/div54.o", "arch/k3/lib/preempt.o",
                    "arch/k3/lib/native/atomic.o", "arch/k3/lib/native/control.o"])
    run("make", "-C", source, f"O={out}", "ARCH=k3", f"CC={ROOT}/tools/k3-linux-cc",
        f"LD={ROOT}/tools/k3-linux-ld", *objects)
    return {Path(target).stem: out / target for target in objects}


def check_network_objects(objects):
    # The VM units have no replacements for the receive queue, Ethernet
    # dispatcher or RCU synchronization. Inspect their Kbuild callers here.
    sys.path.insert(0, str(ROOT / "tools"))
    from k3ld import read_object
    exports = {}
    imports = {}

    def read_unit(name):
        obj = read_object(objects[name])
        exports[name] = {s["name"] for s in obj["symbols"] if s["global"]}
        local = {s["name"] for s in obj["symbols"]}
        imports[name] = {(r["type"], r["symbol"]) for r in obj["relocations"]
                         if r["symbol"] and r["symbol"] not in local}
        return obj

    obj = read_unit("loopback")
    definitions = {s["name"] for s in obj["symbols"]}
    for symbol in ("fn_loopback_xmit", "fn_dev_lstats_read", "g_loopback_net_ops"):
        if symbol not in definitions:
            raise AssertionError(f"missing loopback definition {symbol}")
    edges = {(r["type"], r["symbol"]) for r in obj["relocations"]}
    for edge in (("WRAP27", "fn_loopback_xmit"), ("REL17", "fn___netif_rx"),
                 ("REL17", "fn_eth_type_trans")):
        if edge not in edges:
            raise AssertionError(f"missing loopback relocation {edge}")
    print("loopback.o definitions and relocations verified")

    obj = read_unit("protocol")
    definitions = {s["name"] for s in obj["symbols"] if s["global"]}
    for name in ("g_inet_protos", "g_inet_offloads", "fn_inet_add_protocol",
                 "fn_inet_del_protocol", "fn_inet_add_offload", "fn_inet_del_offload"):
        if name not in definitions:
            raise AssertionError(f"missing protocol definition {name}")
    edges = [(r["type"], r["symbol"]) for r in obj["relocations"]]
    for table in ("g_inet_protos", "g_inet_offloads"):
        if edges.count(("ABS27", table)) < 2:
            raise AssertionError(f"incomplete references to {table}")
    for symbol, count in (("fn_synchronize_net", 2), ("fn_arch_local_irq_save", 4),
                          ("fn_arch_local_irq_restore", 4)):
        if edges.count(("REL17", symbol)) < count:
            raise AssertionError(f"incomplete protocol synchronization via {symbol}")
    print("protocol.o registration and synchronization relocations verified")

    obj = read_unit("ping")
    definitions = {s["name"] for s in obj["symbols"]}
    for name in ("g_ping_prot", "fn_ping_init", "fn_ping_get_port", "fn_ping_rcv",
                 "fn_ping_v4_sendmsg", "fn_ping_recvmsg", "fn_ping_getfrag"):
        if name not in definitions:
            raise AssertionError(f"missing ICMP datagram definition {name}")
    edges = {(r["type"], r["symbol"]) for r in obj["relocations"]}
    for edge in (("WRAP27", "fn_ping_v4_sendmsg"), ("WRAP27", "fn_ping_recvmsg"),
                 ("ABS27", "fn_ping_getfrag"), ("REL17", "fn_ip_route_output_flow"),
                 ("REL17", "fn_ip_append_data"), ("REL17", "fn_csum_partial"),
                 ("REL17", "fn_ip_push_pending_frames"), ("REL17", "fn_sock_queue_rcv_skb_reason")):
        if edge not in edges:
            raise AssertionError(f"missing ICMP datagram relocation {edge}")
    print("ping.o socket callbacks and IPv4 data path relocations verified")

    def check_path(unit, names, refs):
        obj = read_unit(unit)
        missing = set(names) - {s["name"] for s in obj["symbols"]}
        if missing:
            raise AssertionError(f"{unit}.o missing definitions {sorted(missing)}")
        edges = {(r["type"], r["symbol"]) for r in obj["relocations"]}
        if not set(refs) <= edges:
            raise AssertionError(f"{unit}.o missing relocations {sorted(set(refs) - edges)}")
        print(f"{unit}.o definitions and relocations verified")

    check_path("eth", ("fn_eth_type_trans", "fn_eth_header", "fn_ether_setup",
                       "fn_eth_gro_receive", "fn_eth_gro_complete"),
               (("WRAP27", "fn_eth_header"), ("WRAP27", "fn_eth_gro_receive"),
                ("WRAP27", "fn_eth_gro_complete"), ("REL17", "fn_dev_add_offload"),
                ("REL17", "fn_skb_copy_bits"), ("REL17", "fn___skb_flow_dissect")))
    check_path("socket", ("fn_sys_socket", "fn_sys_sendto", "fn_sys_recvfrom",
                          "fn_sock_init", "g_socket_file_ops"),
               (("WRAP27", "fn_sock_init"), ("ABS27", "g_socket_file_ops"),
                ("REL17", "fn_sock_create"), ("REL17", "fn_fd_install"),
                ("REL17", "fn_sock_sendmsg_nosec"), ("REL17", "fn_sock_recvmsg")))
    check_path("ip_input", ("fn_ip_rcv", "fn_ip_local_deliver", "fn_ip_protocol_deliver_rcu"),
               (("ABS27", "g_inet_protos"), ("ABS27", "fn_ip_local_deliver_finish"),
                ("REL17", "fn_raw_local_deliver"), ("REL17", "fn___icmp_send")))
    check_path("icmp", ("fn_icmp_rcv", "fn_icmp_echo", "fn_icmp_reply",
                        "fn_icmp_push_reply", "fn_icmp_init", "g_icmp_pointers"),
               (("WRAP27", "fn_icmp_echo"), ("WRAP27", "fn_ping_rcv"),
                ("REL17", "fn_icmp_reply"), ("REL17", "fn_icmp_push_reply"),
                ("REL17", "fn_ip_append_data"), ("REL17", "fn_ip_push_pending_frames"),
                ("REL17", "fn_k3_get_random_below")))
    check_path("datagram", ("fn_skb_recv_datagram", "fn___skb_try_recv_datagram",
                            "fn_skb_copy_datagram_iter", "fn_skb_copy_and_csum_datagram_msg",
                            "fn_datagram_poll_queue"),
               (("REL17", "fn_schedule_timeout"), ("REL17", "fn_iov_iter_revert"),
                ("ABS27", "fn_copy_to_user_iter_csum"), ("ABS27", "fn_memcpy_to_iter_csum"),
                ("REL17", "fn_csum_partial"), ("REL17", "fn___skb_datagram_iter")))
    check_path("nlattr", ("fn___nla_parse", "fn___nla_validate", "fn___nla_reserve",
                          "fn_nla_get_range_signed", "fn_nla_get_range_unsigned"),
               (("REL17", "fn___nla_validate_parse"), ("REL17", "fn_k3_nla_bitfield_ok"),
                ("REL17", "fn_k3_nla_mask_ok"), ("REL17", "fn_k3_nla_compare"),
                ("REL17", "fn_skb_put")))
    check_path("policy", ("fn_netlink_policy_dump_write", "fn_netlink_policy_dump_write_attr"),
               (("REL17", "fn_k3_nla_compare"), ("REL17", "fn_nla_put_64bit")))
    for name in ("net_dim", "rdma_dim"):
        check_path(name, ("fn_" + name,),
                   (("REL17", "fn_dim_calc_stats"), ("REL17", "fn_queue_work_on"),
                    ("REL17", "fn_ktime_get")))

    # These edges must cross real translation units. A private definition
    # with the right spelling cannot satisfy the kernel linker.
    for caller, provider, kind, symbol in (
        ("policy", "nlattr", "REL17", "fn_nla_get_range_signed"),
        ("policy", "nlattr", "REL17", "fn_nla_get_range_unsigned"),
        ("policy", "nlattr", "REL17", "fn_nla_put"),
        ("policy", "nlattr", "REL17", "fn_nla_put_64bit"),
        ("loopback", "eth", "REL17", "fn_eth_type_trans"),
        ("loopback", "eth", "ABS27", "g_eth_header_ops"),
        ("loopback", "eth", "WRAP27", "fn_eth_mac_addr"),
        ("ip_input", "protocol", "ABS27", "g_inet_protos"),
        ("ip_input", "icmp", "REL17", "fn___icmp_send"),
        ("icmp", "ping", "WRAP27", "fn_ping_rcv"),
        ("icmp", "ping", "REL17", "fn_ping_err"),
        ("ping", "icmp", "ABS27", "g_icmp_err_convert"),
        ("ping", "socket", "REL17", "fn___sock_recv_timestamp"),
        ("ping", "datagram", "REL17", "fn_skb_recv_datagram"),
        ("ping", "datagram", "REL17", "fn_skb_copy_datagram_iter"),
        ("ping", "datagram", "REL17", "fn_skb_free_datagram"),
    ):
        if (kind, symbol) not in imports[caller] or symbol not in exports[provider]:
            raise AssertionError(f"missing {kind} reference {caller} -> {provider} for {symbol}")
    print("cross-object loopback, ICMP, socket and Netlink references verified")


def execute(objects, tmp, test, packets, *, vm_args=()):
    entry, start = tmp / "entry.s", tmp / "entry.o"
    entry.write_text(f".global _start\n.extern fn_{test}\n_start: call fn_{test}\nhalt\n")
    run(ASM, "-r", entry, "-o", start)
    image, symbols = tmp / "wire.k3b", tmp / "wire.json"
    for base in (1000000, (3 ** 27 - 1) // 2 + 1000):
        run(sys.executable, ROOT / "tools/k3ld.py", "--assembler", ASM, "--base", str(base),
            "--map", symbols, start, *objects, "-o", image)
        exports = json.loads(symbols.read_text())["exports"]
        dump = run(VM, "--control", "--no-syscalls", *vm_args, "--stack", str(STACK), "-d", "-m", image)
        for line in ("r0 = 0\n", f"r7 = {STACK}\n", "status=halted "):
            if line not in dump:
                raise AssertionError(dump[:140] + dump[-100:])
        memory = {int(k): int(v) for k, v in re.findall(r"mem\[(\d+)\] = (-?\d+)", dump)}
        for name, expected in packets.items():
            actual = bytes(memory.get(exports[name] + i, 0) for i in range(len(expected)))
            if actual != expected:
                raise AssertionError(f"{name}: {actual.hex()} != {expected.hex()}")
        print(f"base {base}: {test} passed")


def check_sha2(objects, tmp):
    # The same instruction ceiling used by test_prandom.py for native
    # multi-block processing. Packet tests retain the VM default.
    data = bytes((i * 197 + 11) % 256 for i in range(129))
    cases = {
        "abc": {"g_digest": hashlib.sha256(b"abc").digest()},
        "split": {"g_digest": hashlib.sha256(data).digest(),
                  "g_digest224": hashlib.sha224(data[:56]).digest()},
        "pair": {"g_digest": hashlib.sha256(data[:55]).digest(),
                 "g_digest2": hashlib.sha256(data[:32] + data[55:78]).digest(),
                 "g_digest224": hashlib.sha224(b"").digest()},
        "mac": {"g_digest": hmac.digest(data[:65], data[65:73], "sha256"),
                "g_digest224": hmac.digest(data[:20], data[20:52], "sha224")},
    }
    for name, expected in cases.items():
        execute([objects["k3-net-sha2"], objects["sha256"]], tmp, "k3_sha_" + name,
                expected, vm_args=("-s", "100000000"))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--workdir", required=True, type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="k3-net-wire-") as directory:
        objects = build(args.workdir.resolve())
        check_network_objects(objects)
        tmp = Path(directory)
        check_sha2(objects, tmp)
        atomic = [objects[key] for key in ("atomic_linux", "irqflags", "atomic", "control")]
        execute([objects["k3-net-wire"], objects["checksum"]], tmp,
                "k3_net_wire", expected_packets())
        execute([objects["k3-net-metadata"]], tmp, "k3_net_metadata", {})
        execute([objects["k3-net-xdp"]], tmp, "k3_net_xdp", {})
        execute([objects["k3-net-selectors"], objects["bitmap_native"],
                 objects["preempt"], objects["bitops"], *atomic], tmp, "k3_net_selectors", {})
        execute([objects["k3-net-sockflags"], objects["wire_bits"]], tmp, "k3_net_sockflags", {})
        execute([objects["k3-net-fixup"]], tmp, "k3_net_fixup", {})
        execute([objects["k3-net-icmp"]], tmp, "k3_net_icmp", {})
        execute([objects["k3-net-datagram"]], tmp, "k3_net_datagram", {})
        execute([objects["k3-net-nla"]], tmp, "k3_net_nla", {})
        execute([objects["k3-net-dim"], objects["dim"], objects["math54"], objects["div54"]],
                tmp, "k3_net_dim", {})
        execute([objects["k3-net-mac"], objects["net_utils"], objects["hex_tables"]],
                tmp, "k3_net_mac", {})
        execute([objects["k3-net-gro"], objects["checksum"]], tmp, "k3_net_gro", {})
        execute([objects["k3-net-inet"], objects["alloc_math"], objects["bitops"], *atomic],
                tmp, "k3_net_inet", {})
        execute([objects["k3-net-ecn"], objects["checksum"], objects["wire_bits"]],
                tmp, "k3_net_ecn", {})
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
        execute([objects["k3-net-ether"]], tmp, "k3_net_ether", {})
        execute([objects["k3-net-compat"], objects["wire_bits"]], tmp, "k3_net_compat", {})
        execute([objects["k3-net-formats"]], tmp, "k3_net_formats", {})
        execute([objects["k3-net-address"]], tmp, "k3_net_address", {})
        execute([objects["k3-net-discovery"]], tmp, "k3_net_discovery", {})
        execute([objects["k3-net-route"]], tmp, "k3_net_route", {})
        execute([objects["k3-net-buckets"]], tmp, "k3_net_buckets", {})
        execute([objects["k3-net-ping"], *atomic], tmp, "k3_net_ping", {})
        execute([objects["k3-net-fields"], objects["wire_bits"], objects["swab_native"]],
                tmp, "k3_net_fields", {})
        counters = [objects["math54"], objects["div54"], objects["preempt"],
                    objects["bitops"], *atomic]
        execute([objects["k3-net-queue"], *counters], tmp, "k3_net_queue", {})
        execute([objects["k3-net-filter"], objects["bitmap_native"], *counters],
                tmp, "k3_net_filter", {})
