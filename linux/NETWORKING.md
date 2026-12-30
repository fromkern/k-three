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
MAKEFLAGS=-j5 python3 -B tests/test_native_network.py --workdir "$work"
```

The probe records the configuration and `prepare` status in `report.json`.
The test builds upstream objects, checks their T27 definitions and
relocations, then links separate VM test images. It checks 16 references
against global definitions in other objects. This checks individual
dependencies before the kernel link.

| Kbuild object | Verified at object level |
| --- | --- |
| `net/ipv4/ping.o` | Send and receive callbacks, route lookup, packet construction, checksum and receive queue references |
| `net/ipv4/protocol.o` | Protocol and offload tables, IRQ-protected registration and network synchronization calls |
| `drivers/net/loopback.o` | Transmit callback, Ethernet protocol dispatch and receive queue references |
| `net/ethernet/eth.o` | Ethernet header operations, `eth_type_trans` and GRO callbacks |
| `net/socket.o`, `net/core/datagram.o` | Socket entry functions, descriptor installation, receive, copy and iterator rollback |
| `net/ipv4/ip_input.o`, `net/ipv4/icmp.o` | IP delivery, ICMP dispatch, reply construction and ping receive callbacks |
| `lib/nlattr.o`, `net/netlink/policy.o`, `lib/kobject_uevent.o` | Netlink range validation, policy serialization and uevent records |
| `lib/dim/{dim,net_dim,rdma_dim}.o` | Interrupt moderation, time sampling and workqueue references |

The VM runs 40 checks at each of two load addresses on opposite sides of
the signed T27 boundary with host syscalls disabled. Linux skb helpers build an
IPv4 echo request in guest memory. The host compares its octets and the
IP, ICMP and TCP checksums with independent calculations. The test packet
never enters a transmit queue. The VM also runs Linux `dim_calc_stats()`,
`mac_pton()` and the SHA-256 implementation with native Kbuild objects.

* Each wire octet occupies one cell. Identifiers are 16-bit host-order
  records in the socket and network-order records in ICMP headers.
* RCU bucket markers and socket user-data flags leave all 27 pointer
  trits available. Tests cover bucket migration, socket cloning and
  IRQ-protected updates on the single CPU.
* Tests also exercise BPF encodings, route metrics, neighbour hashes,
  TTL updates, fragmentation, UDP port selection, mapped addresses,
  54-trit counters and fixed-width record conversions. IPv6 is disabled.
* Socket and message flag arguments retain their numeric Linux selectors.
  Page-backed fragments use 729-cell page arithmetic. Netlink bounds retain
  all eight octets for signed and unsigned comparisons.
* DIM samples cumulative 54-trit counts into device counter windows. Tests
  cover rollover, reversed timestamps, sub-microsecond samples and rate
  rounding. GRO checks cover fixed and incrementing IPv4 IDs, rollover,
  DF, TTL, traffic class and an IPv6 pseudo-header checksum.

## Remaining build failures

Inspect the failing upstream targets in the same tree with the following command.

```sh
make -C "$work/source" O="$work/out" ARCH=k3 \
    CC="$PWD/tools/k3-linux-cc" LD="$PWD/tools/k3-linux-ld" -j3 -k \
    kernel/bpf/core.o net/core/skbuff.o net/core/dev.o net/core/sock.o \
    net/sched/sch_generic.o net/netlink/af_netlink.o net/netlink/genetlink.o \
    net/ipv4/ip_output.o net/ipv4/route.o net/ipv4/af_inet.o
make -C "$work/source" O="$work/out" ARCH=k3 \
    CC="$PWD/tools/k3-linux-cc" LD="$PWD/tools/k3-linux-ld" -j3 vmlinux
```

* The BPF interpreter still uses computed jumps, scalar register operations
  and binary opcode masks. The tested instruction fixups cover relocation only.
* TCP ECN mode updates block `sock.o`, `ip_output.o` and `af_inet.o`.
  Routing hits a nexthop notification bitfield. The skb implementation
  encounters SCTP alignment, and device code hits a watchdog time literal.
* The scheduler still passes a VLAN counter record to a scalar per-CPU
  operation. Generic Netlink compares binary operation flags. Netlink
  port allocation still needs a signed range and a bounded random draw.

The guest syscall dispatcher still needs socket entry points. A verified
ping requires a linked network kernel, a configured loopback interface
and a matching echo request and reply through the guest Linux stack.
