<!-- SPDX-License-Identifier: EUPL-1.2 -->
# IPv4 on T27

## KNet on Trinitas

The regular Trinitas `vmlinux` profile includes KNet, a synchronous
guest IPv4 implementation with loopback, ICMP Echo, UDP request/reply
and an outbound TCP client.

`make boot-knet` starts with the Ethernet link disconnected. Network
access is opt-in. Both modes run the same T27 kernel and programs.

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

### External Ethernet

The optional launcher requires a Linux host with `qemu-system-x86_64`,
the user-mode networking backend (libslirp), Unix datagram support and
a usable outbound network. Tested with QEMU 11.1.4. No TAP device, root
privileges or changes to host routes are required. Use a trusted guest.
This exposes outgoing network access, including potentially the host
and local network. The VM is not a security sandbox.

```sh
make boot-knet KNET_NAT=1
```

At `ksh$` the first command tests the local router. The next two send
traffic to a public address. Stop with Ctrl-].

```sh
ping -v 10.0.2.2
ping -v 1.1.1.1
dns example.com 1.1.1.1
```

[K3NIC](../Documentation/k3/04-mmio-peripherals.md#k3nic-ethernet) transfers
complete Ethernet frames through a private Unix datagram socket.
[The launcher](../tools/k3net.py) puts QEMU's network backends on a hub
using `-machine none`. QEMU provides a user-mode NAT gateway and runs
no guest CPU. Its “hub 0 with no nics” warning refers to the absence of
a QEMU-emulated card. K3VM owns the NIC. Outbound ICMP depends on host
ping socket permissions and upstream filtering. No inbound forwarding
is configured.

The [guest driver](arch/k3/kernel/knet_eth.c) uses MAC `02:54:27:27:00:01`
and address `10.0.2.15/24`. It resolves a local neighbor or the default
router `10.0.2.2` with ARP for every exchange. One polled transaction
owns the link at a time. The driver handles ARP requests during that
transaction and checks IPv4 and transport checksums before delivery.
A successful external ping counts one transmitted and one received IP
packet. Timeouts use the device's monotonic millisecond counter. The
guest's instruction-driven clock has a different resolution, so the
printed ping time is unsuitable for measuring wall-clock network latency.

[dns](user/dns.c) issues a recursive A query using UDP port 53 and
defaults to 1.1.1.1. It checks the server, ports, query ID and question,
bounds compressed names and accepts the first matching A record, including
an in-order CNAME chain. Addresses may change between queries. The client
supports classic replies up to 512 DNS octets. It has no TCP fallback
or DNSSEC validation. KNet has no listening sockets, DHCP, IPv6 or
general Linux socket ABI.

### HTTP downloads

Boot with `make boot-knet KNET_NAT=1`. In Trinitas, use a directory
where `index.html` does not exist.

```sh
wget http://example.com
cat index.html
```

[The wget applet](user/wget.c) sends an HTTP/1.1 GET with the Host header,
identity encoding and a request to close the connection. It accepts a
numeric IPv4 host or uses the guest DNS resolver at 1.1.1.1. Optional
ports and paths are supported. The default output is always `index.html`.
Use `wget -O another.html http://example.com/` for a different name or
`-O -` for stdout. Existing files are preserved. Files on the default
RAM filesystem last until shutdown.

Only HTTP 200 downloads are supported. The parser handles
Content-Length, chunked transfer coding and close-delimited bodies.
It rejects ambiguous framing, encoded content and incomplete fixed-length
or chunked responses. It attempts to remove a partial file on failure.
The size limits are 1,457 octets per header line, 19,683 octets for the
header block and 531,441 octets for the decoded body. There is no
automatic redirect handling, resumable download or decompression.

### HTTPS

Start with `make boot-knet KNET_NAT=1` and use an unused output path.

```sh
wget https://example.com
cat index.html
```

The [TLS 1.3 client](user/tls13.c) runs in ksh and kbox. It builds a
ClientHello with SNI, processes fragmented handshake messages, derives
traffic keys, verifies CertificateVerify and Finished, and protects
HTTP records with per-direction keys and sequence numbers. It requests
connection closure and requires authenticated close_notify before
reporting a saved file. The profile uses X25519, AES-128-GCM/SHA-256
and ECDSA P-256 or RSA-PSS/SHA-256 server signatures. HTTPS requires
a DNS name. There is no TLS 1.2 fallback, HTTP downgrade, client
authentication, key update, resumption or early data. The handshake
transcript is bounded to 19,683 octets.

The launcher attaches a trusted
[K3Crypto device](../Documentation/k3/04-mmio-peripherals.md#k3crypto-primitive-accelerator)
when Python `cryptography` with the X.509 verification API is available
(tested with 51.0.1). Rebuild K3VM and the guest together. The reference
device uses host OS randomness, cryptographic primitives, the host clock
and a PEM CA bundle from the default OpenSSL trust paths. It checks the
server chain, validity and DNS identity. It receives keys and plaintext,
so the host must be trusted. No host HTTP client or host TLS connection
is involved. An unavailable device, unsupported profile, invalid certificate,
bad signature or record authentication failure prevents a successful
download. These checks do not include online revocation checking. This
experimental client has not undergone a security audit.

### TCP

The [TCP client](arch/k3/kernel/knet_tcp.c) runs in the guest kernel.
The guest builds the SYN, ACK, payload and FIN segments and verifies
the remote tuple, sequence numbers and checksums. The user-mode NAT
gateway relays the connection to the outside network. An Ethernet capture
at K3NIC shows the guest side of this connection. The Python launcher
does not issue HTTP requests or create guest files.

One outbound stream reserves the polled Ethernet interface at a time.
The client uses cumulative ACKs, a 2,920-cell receive window and one
unacknowledged outbound segment of up to 536 octets, reduced for a
smaller peer MSS. A circular receive buffer keeps out-of-order octets
within the window, acknowledges the contiguous prefix, and orders FIN
after missing data. A peer FIN still allows local writes. Zero-window
probes use one real byte and the same bounded retry policy as ordinary
data. The client can retransmit unacknowledged data twice with increasing
timeouts. It has no persistent TIME_WAIT tracking or background receive
worker. DNS and plain HTTP have no cryptographic authentication.

### Guest interface

* [KNet](arch/k3/kernel/knet.c) registers a mode 0600 character device
  at `/dev/knet`. Open it read/write. In raw mode one write submits one IPv4
  datagram. For loopback use source 127.0.0.1 and destination 127.0.0.1
  through 127.255.255.254. External packets must use source 10.0.2.15.
  With the link detached, external requests return `ENETUNREACH`.
* Each wire octet occupies one cell valued 0 through 255. IPv4 and ICMP
  fields use network order. Lengths, pointers and the four counters in
  [KNET_STATS](arch/k3/include/uapi/asm/k3_knet.h) use native T27 words.
  IPv4 headers have 20 octets. Fragments and IP options are unsupported.
  Raw datagrams are limited to 729 cells. The `KNET_FLOW` ioctl draws a
  16-bit identifier and a port from 49152 through 65535. These are
  suggestions without a port reservation. With K3Crypto attached, DNS
  IDs, ephemeral ports and TCP initial sequence numbers use its OS random
  source. Without it the guest provider can repeat across boots. TLS
  always requires the accelerator. Failure of an attached provider
  propagates to the caller.
  UDP requests require a checksum. IPv4 UDP responses may omit it.
* Each raw file description owns a mutex and one packet buffer. Loopback
  delivers the request to IPv4 input. ICMP builds an Echo Reply in the
  owned buffer and sends it through routing, loopback and input again.
  One read consumes the complete response. Empty reads and writes with
  an unread reply return `EAGAIN`. A short read buffer returns `EMSGSIZE`
  and preserves the reply. Statistics are per open file description.
* `KNET_CONNECT` takes a pointer to `struct knet_peer` containing a
  numeric IPv4 address and port in native words. On success, the file
  description switches from datagrams to a connected TCP stream. Read
  and write may return partial counts. Read returns zero at orderly EOF.
  Final release closes the connection. Other external exchanges return
  `EBUSY` while the stream owns the interface. The TCP receive path accepts
  up to 1,500 IPv4 octets in a 1,514-octet Ethernet frame, independently
  of the raw API limit. The advertised receive MSS is 1,460 octets.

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

The offline DNS and HTTP parser tests cover both T27 pointer polarities,
truncated records, compression loops, mismatched questions, CNAMEs,
invalid URLs and conflicting HTTP body lengths. The gateway
test compares the guest output and symbol trace with an independent
Ethernet capture. By default it only contacts the private router. Add
`--ping` and `--dns` to request one external ping and one example.com
lookup at 1.1.1.1. The two flags work independently.

```sh
python3 -B tests/test_knet_native.py --workdir build/knet-linux
python3 -B tests/test_knet_gateway.py --out build/knet-linux/out \
    --output build/knet-gateway --ping --dns
```

The local HTTP test uses an ephemeral host loopback server behind
the gateway to exercise chunked and close-delimited downloads, cleanup
on truncation and protection against overwriting files. The live test
performs an actual DNS query and HTTP GET for example.com. It compares
the file read back through `cat` with the response reconstructed from
the captured TCP stream. It also verifies the three-way handshake, segment
checksums, sequence continuity, both FIN acknowledgments and execution
in the expected guest privilege modes. Use a fresh evidence directory
for each run.

```sh
python3 -B tests/test_knet_http.py --local --out build/knet-linux/out \
    --output build/knet-http-local
python3 -B tests/test_knet_http.py --out build/knet-linux/out \
    --output build/knet-http-live
```

The native parser suite also checks TCP reordering, overlap, zero and
255 octets, FIN behind a gap, window bounds and sequence wrap. For the
optional accelerator, run the offline crypto tests followed by two
opt-in network tests. The HTTPS test checks guest PC traces, SNI,
encrypted records, TCP closure and file readback. The plaintext cannot
be compared directly to encrypted packets. The rejection test uses a
private, unrelated trust root for one run and checks that the guest sends
no HTTP request and creates no file.

```sh
python3 -B tests/test_k3crypto.py
python3 -B tests/test_knet_http.py --https --out build/knet-linux/out \
    --output build/knet-https
python3 -B tests/test_knet_http.py --reject-chain --out build/knet-linux/out \
    --output build/knet-https-reject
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
