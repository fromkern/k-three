<!-- SPDX-License-Identifier: EUPL-1.2 -->
# IPv4 bring-up on T27

The first target is an ICMP echo exchange on Linux loopback. The experimental
`network_defconfig` enables `NET` and `INET` on the native initramfs profile.
Linux builds loopback under `NET` even with hardware `NETDEVICES` disabled.
The regular Trinitas image is unchanged. There is no linked network kernel
or guest socket ABI yet.

## Reproduce the checks

Start at the repository root with the [Linux 6.18.67 source and host
dependencies](README.md#build-and-boot). Use a fresh work directory for
each prepare run. The staged source references the upstream tree.

```sh
make tools
work="$PWD/build/net-prepare"
python3 -B linux/scripts/probe-native-prepare.py \
    --upstream build/upstream/linux-6.18.67 --workdir "$work" \
    --config network_defconfig
MAKEFLAGS=-j3 python3 -B tests/test_native_network.py --workdir "$work"
```

The probe records the configuration and `prepare` status in `report.json`.
The test builds upstream objects, checks their T27 definitions and
relocations, then links separate VM test images.

| Kbuild object | Verified at object level |
| --- | --- |
| `net/ipv4/ping.o` | Send and receive callbacks, route lookup, packet construction, checksum and receive queue references |
| `net/ipv4/protocol.o` | Protocol and offload tables, IRQ-protected registration and network synchronization calls |
| `drivers/net/loopback.o` | Transmit callback, Ethernet protocol dispatch and receive queue references |
| `lib/kobject_uevent.o` | Compiles with the Netlink port and group records |

The VM runs each test at two load addresses on opposite sides of the signed
T27 boundary with host syscalls disabled. Linux skb helpers construct an
IPv4 echo request in guest memory. The host compares its octets and the
IP, ICMP and TCP checksums with independent calculations. The test packet
never enters a transmit queue.

* Each wire octet occupies one cell. Identifiers are 16-bit host-order
  records in the socket and network-order records in ICMP headers.
* RCU bucket markers and socket user-data flags leave all 27 pointer
  trits available. Tests cover bucket migration, socket cloning and
  IRQ-protected updates on the single CPU.
* Tests also exercise BPF encodings, route metrics, neighbour hashes,
  TTL updates, fragmentation, UDP port selection, mapped addresses,
  54-trit counters and fixed-width record conversions. IPv6 is disabled.

## Remaining build failures

Inspect the failing upstream targets in the same tree with the following command.

```sh
make -C "$work/source" O="$work/out" ARCH=k3 \
    CC="$PWD/tools/k3-linux-cc" LD="$PWD/tools/k3-linux-ld" -j3 -k \
    kernel/bpf/core.o lib/nlattr.o lib/crypto/sha256.o \
    net/socket.o net/core/skbuff.o net/core/dev.o net/core/sock.o \
    net/core/datagram.o net/ipv4/icmp.o net/ipv4/ip_input.o \
    net/ipv4/ip_output.o net/ipv4/route.o net/ipv4/af_inet.o
```

BPF immediate limits, Netlink mask validation and SHA-256 word operations
still fail to compile. The socket and device paths share XDP flag failures.
Other blockers include SCTP record alignment, INET listener hash indices,
IPv4 input hashing, FIB flags and PIM header decoding. A working ping
requires these providers, the native socket syscalls, an initialized
loopback interface and a verified echo request and reply in the guest.
