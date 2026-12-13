<!-- SPDX-License-Identifier: EUPL-1.2 -->
# kfetch

Minimal real system information reporting. The current executable is a host Linux
reference adapter built from `src/host_main.c`. It identifies itself as such,
reads actual uname fields, procfs uptime/load information and sysconf physical
page queries, checks errors and labels binary host page storage as octets.
It neither detects T27 hardware through constants nor substitutes mock values
when a kernel query fails.

Native information collection depends on verified K-THREE Linux uname, procfs
open/read/close and memory/page query interfaces with documented native layouts.
The existing simulation's hardcoded uname/sysinfo paths are not accepted as real
system information. Until those interfaces exist, no native Linux kfetch binary
is claimed. See the Trinitas progress report for integration status.

Functional reference checks are included in `kutils/tests/test_host.py` and compare
reported kernel/machine values against the running host's actual queries.
