<!-- SPDX-License-Identifier: EUPL-1.2 -->
# IPv4 on T27

## KNet loopback

KNet is a small synchronous IPv4 and ICMP Echo implementation in the
guest kernel. The regular Trinitas `vmlinux` build includes it with
`CONFIG_K3_INITRAMFS`. The VM supplies the CPU, memory and console.
Packet processing stays inside the guest. There is no external interface,
host network service, UDP, TCP or Linux socket ABI.

Use the [Linux build prerequisites](README.md#build-and-boot) and a new
work directory. An existing image built before KNet needs rebuilding.

```sh
linux/scripts/build-trinitas.sh --vmlinux build/upstream/linux-6.18.67 build/knet-linux
make boot-knet
```

At the Trinitas `ksh$` prompt try the built-in applet and its separate
`/bin/kbox` process. Stop the VM with Ctrl-].

```sh
ping 127.0.0.1
ping -v -c 3 -s 27 127.0.0.2
run ping 127.0.0.1
```

[ping](user/ping.c) accepts a numeric IPv4 address. It sends one request
by default with 56 payload octets. `-c` selects 1 to 81 requests and
`-s` selects 0 to 701 payload octets. Each exchange checks the IPv4 and
ICMP checksums, both addresses, identifier, sequence and payload. The
elapsed time comes from the guest clock. `time<1 tick` means both
samples fell in the same tick. Verbose counters include both directions,
so one successful request gives two loopback transmissions and receptions.
Exit status is 0 on success, 1 on I/O, route or validation failure and 2
on invalid arguments.

### Guest interface

* [KNet](arch/k3/kernel/knet.c) registers a mode 0600 character device
  at `/dev/knet`. Open it read/write. One write submits one complete IPv4
  datagram with source 127.0.0.1 and destination 127.0.0.1 through
  127.255.255.254. Other networks return `ENETUNREACH`.
* Each wire octet occupies one cell valued 0 through 255. IPv4 and ICMP
  fields use network order. Lengths, pointers and the four counters in
  [KNET_STATS](arch/k3/include/uapi/asm/k3_knet.h) use native T27 words.
  IPv4 headers have 20 octets. Fragments and IP options are unsupported.
  The MTU is 729 cells.
* Each open file description owns a mutex and one packet buffer. Loopback
  delivers the request to IPv4 input. ICMP builds an Echo Reply in the
  owned buffer and sends it through routing, loopback and input again.
  One read consumes the complete response. Empty reads and writes with
  an unread reply return `EAGAIN`. A short read buffer returns `EMSGSIZE`
  and preserves the reply. Statistics are per open file description.

### Guest regression

Use a new output directory. The test repacks the ELF, checks the image and
symbol maps, drives ksh over UART and checks the order of guest instruction
fetches. A separate T27X executable on disposable T27FS media exercises
the raw interface using independent packet vectors. It checks malformed
traffic, descriptor isolation, backpressure and short reads.

```sh
python3 -B tests/test_linux_processes.py --knet --out build/knet-linux/out \
    --output build/knet-evidence
```

## Upstream Linux networking

The separate experimental `network_defconfig` enables Linux `NET` and
`INET` on the native initramfs profile. Linux builds loopback under
`NET` even with hardware `NETDEVICES` disabled. The following probes
cover the unfinished upstream stack independently of KNet.

### Reproduce the checks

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

### Remaining upstream build failures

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

The guest syscall dispatcher still needs socket entry points. Verifying
an upstream Linux ping socket requires linking this configuration,
configuring Linux's loopback interface and tracing a complete ICMP
exchange through that socket. The KNet device has a separate packet path.
