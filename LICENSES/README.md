# Licensing and provenance inventory

The repository is transitioning from Apache-2.0 to EUPL-1.2. The root LICENSE
contains the intended EUPL-1.2 default, and EUPL-1.2.txt is an identical copy.
This does not establish authority to relicense every historical file.

## Component treatment

| Component | Evidence and treatment |
|---|---|
| Native T27 Linux port sources in linux/native | New kernel-oriented components explicitly marked GPL-2.0-only; no existing file was relicensed |
| New original work | Intended default EUPL-1.2, subject to the contributor's rights |
| Historical unmarked core, tools, examples, docs, assembly and scripts | Previously covered by the committed Apache-2.0 root license; retain that provenance pending rights-holder review |
| Explicit `GPL-2.0` files in linux/arch/k3, userspace C, tests/test_linux.c | Preserve original notices; historical Linux SPDX spelling denotes GPL v2 only, not permission to relicense |
| Four linux/arch/k3/include/uapi/asm headers | Preserve `GPL-2.0 WITH Linux-syscall-note` and the syscall exception |
| Generated Linux patch | Contains copies of mixed-notice architecture files; preserve component notices and review its source inventory before distribution |
| Third-party-derived material | No complete import/attribution ledger exists; source-level provenance is unresolved |

The audit found 74 source/build files containing SPDX notices: 70 GPL-2.0 and four
GPL-2.0 WITH Linux-syscall-note (including Kbuild/Kconfig files; the generated patch also embeds notices). No existing
SPDX identifier was replaced. No individual copyright notice was removed.
Apache-2.0.txt is byte-identical to the root LICENSE at the audited HEAD
`a2cba2c`. GPL-2.0-only.txt and Linux-syscall-note.txt retain the relevant texts.

Git history lists two author identities, primarily naevui. Author names, common
email ownership, and AI-assisted generation do not establish copyright ownership
of all contributed or derived content. The audit did not certify the transition.
Before describing historical files as EUPL-only, establish ownership/import
history and required permissions, then record the decision per component.
Avoid bulk SPDX replacement. Combined GPL and EUPL/Apache artifacts also need
component-specific distribution review; a repository-level label is insufficient.

Reference identifiers and texts: [EUPL-1.2](https://spdx.org/licenses/EUPL-1.2.html),
[Apache-2.0](https://spdx.org/licenses/Apache-2.0.html),
[GPL-2.0-only](https://spdx.org/licenses/GPL-2.0-only.html),
[Linux-syscall-note](https://spdx.org/licenses/Linux-syscall-note.html).
These links identify licenses; they do not verify this project's ownership.
