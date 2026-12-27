# Contributing to K-THREE

K-THREE is KernLabs' experimental balanced ternary reference computer. Review
[ISA.md](ISA.md) and [LICENSING.md](LICENSING.md) before proposing changes.
The current local implementation uses 27-trit data and instructions, with a
full 3^27-word sparse logical namespace and host-managed paged MMU. Older 9-trit design notes are obsolete.

## Build and test

Use a 64-bit Linux host, GCC or Clang, GNU Make, a POSIX shell, Python 3 and
GNU coreutils `timeout`. No external C libraries are needed.

```sh
make clean
make -j4
make test
make debug
```

The debug target runs ASan, UBSan and leak detection. A ptrace sandbox may
prevent LeakSanitizer from inspecting processes; rerun on a suitable host and
report the distinction. All compiler warnings, failing assertions and unexpected
timeouts need investigation. Do not remove tests to obtain a passing result.

## Changes

Use C11, four-space indentation and `-Wall -Wextra -Wpedantic`. Keep architecture
constants synchronized with ISA.md. Validate bounds before converting wide
register values to host address types; use subtraction-based size checks to
avoid overflow. Add a targeted regression for confirmed behavior changes.
`tests/test_math_reference.py` checks arithmetic against independent Python math.

Document the reason for any architectural change, including ABI, address units,
trap semantics, image versions and memory layout. Distinguish implemented code
from simulation, stubs and plans. Do not claim Linux bootability or hardware
performance without reproducible evidence. The system and host syscalls are
intended for trusted programs and do not isolate guest filesystem access.

Use focused patches and explain the problem, resulting behavior, validation
and remaining limits. Avoid unrelated features or mechanical mass rewrites.
AI-assisted contributions are welcome but require the same review and evidence.

## Licensing

EUPL-1.2 is the primary project license for new original contributions. Existing GPL v2
components and Linux-syscall-note exceptions retain their terms. The migration
from Apache-2.0 needs rights-holder verification; do not relabel historical code
without provenance evidence. See [LICENSING.md](LICENSING.md).


## AI-Assisted Contributions

The use of Anthropic Claude in contributions to this project is strictly prohibited.

- Contributions generated, modified, or reviewed using Claude will not be accepted.
- This restriction applies to all Claude models, including Claude Code and third-party integrations.
- Contributors must disclose any AI tools used in preparing their submissions.
- Pull requests violating this policy will be closed without exception.

Other AI-assisted contributions are permitted, provided they meet the project's quality and security standards.

Use the canonical repository at https://github.com/fromkern/k-three. Keep
existing component notices and record actual copyright holders rather than
guessing from commit authors. See LICENSING.md for unresolved provenance.
