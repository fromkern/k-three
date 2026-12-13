<!-- SPDX-License-Identifier: EUPL-1.2 -->
# kctl control protocol, version 1

The implemented pieces are request framing, command validation and authorization
policy. Transport, dispatch, response generation and a running native daemon
endpoint are unavailable. `kctl` currently builds as a host validation frontend;
valid commands exit 3 with an explicit unavailable diagnostic. Invalid commands
exit 2. Help exits 0. No command prints fabricated service state or claims an
administrative operation succeeded.

A request is printable ASCII characters stored in native word-character cells:

```
KINIT 1\n
start\n
console.service\n
```

Here `\n` denotes one line-feed character; the request is exactly three lines,
with no extra empty line. A no-service command has an empty third line. A
terminating NUL is permitted in the caller's storage after the message, but is
excluded from the transmitted length. The header is eight characters. Messages
must have fewer than 128 characters. There are no binary byte-order fields,
packed C structs, pointer values or binary masks in the protocol. A future
external octet transport must explicitly map these ASCII characters to octets.

The decoder receives an exact length. It rejects unknown versions and commands,
truncation, trailing input, embedded NUL, extra arguments, missing service names
and names longer than 47 characters. Names use ASCII letters, digits, dot,
underscore and hyphen; dot and hyphen cannot be the first character. This is an
identifier, never a filesystem path or shell expression. The caller must resolve
it through the loaded service registry. No configuration or IPC value is passed
to a shell.

Commands with one required service: start, stop, restart, enable, disable,
dependencies, logs. Commands without a service: status, list, reload, failed,
reboot, poweroff, rescue.

`ki_ipc_decode` publishes the request only after complete validation. The
transport must then call `ki_ipc_authorize` with an authenticated kernel peer uid,
not a uid supplied by the message. Unknown or out-of-range identities fail.
Only uid zero may mutate state or read service logs. Status, list, failed and
dependencies permit any authenticated uid. Authorization validation also rejects
malformed requests constructed without the decoder.

Required kernel interfaces before enabling transport: a local connection or
message endpoint, bounded receive with exact length/truncation reporting,
nonblocking multiplexing, and trustworthy peer credentials. Native syscall
numbers, address layout and credential/size units must be agreed with the Linux
port. No guessed socket structures or host SYS_* numbers are used. A response
protocol with request correlation and explicit operation result is still needed.
The current protocol alone does not provide transaction replay prevention.
