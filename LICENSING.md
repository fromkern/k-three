<!-- SPDX-License-Identifier: EUPL-1.2 -->
# Licensing

K-THREE's primary project license is **EUPL-1.2** for new original project work.
The canonical repository is https://github.com/fromkern/k-three.

The root LICENSE and LICENSES/EUPL-1.2.txt are byte-identical copies of the
[official Commission UTF-8 attachment](https://interoperable-europe.ec.europa.eu/sites/default/files/release/documentation/2017-12/EUPL%20v1.2%20EN.txt).
The text, including its encoding and line endings, has not been edited. The
[Commission release page](https://interoperable-europe.ec.europa.eu/collection/eupl/solution/eupl-freeopen-source-software-licence-european-union/release/v12)
and [official decision](https://eur-lex.europa.eu/eli/dec_impl/2017/863/oj/eng)
identify the license. No extra conditions have been inserted into the license.

## Per-file terms

| Material | Treatment |
|---|---|
| New original project files without an existing component notice | EUPL-1.2, explicitly listed in REUSE.toml |
| Historical unmarked files present at a2cba2c | Apache-2.0 retained from the root license at that commit; ownership/import review remains open |
| Files with GPL component notices | GPL-2.0-only retained; original identifiers retained; canonical equivalent metadata in REUSE.toml |
| Four linux/arch/k3/include/uapi/asm headers | GPL-2.0-only WITH Linux-syscall-note; the exception is not extended to other files |
| Historical linux/patches artifact | Preserved byte for byte, including embedded legacy GPL identifiers and original author attribution |
| Third-party material | Its own notices and exceptions take precedence; a project default is not permission to relicense it |

REUSE.toml provides explicit fallback license metadata, with `closest` precedence
so existing file notices remain authoritative. GPL headers and the historical patch use
canonical equivalent metadata for deprecated identifiers, while
preserving its original bytes and the scope of each component notice. It does not override third-party
notices or assert missing copyright ownership. Newly rewritten README/licensing
documents carry an explicit EUPL-1.2 notice.

LICENSES contains only license/exception texts under SPDX filenames. The historical
patch has a specific canonical REUSE annotation, so no deprecated duplicate
license filename is needed. The previous LICENSES/README.md guide was moved here to keep that directory restricted to texts.

## Unresolved provenance and distribution

No source-file copyright-holder notices were present in the audited checkout.
Git author names and a repository URL do not establish a complete chain of rights.
No copyright holder has been invented to make a linter pass. Historical imported
or derived material still needs an attribution/import ledger. Missing ownership
records prevent a claim of complete REUSE compliance or completed legacy
relicensing.

The Makefile links GPL-2.0-only simulation objects with historical Apache-2.0
core objects in k3linux and related tests. This is a potential combined-binary
licensing conflict, not a claim that merely storing separate components together
is prohibited. The [Apache Software Foundation compatibility guidance](https://www.apache.org/licenses/GPL-compatibility.html)
identifies the GPLv2 incompatibility. No additional permission or compatible dual
license was found. EUPL's compatibility clause does not erase restrictions on
separately Apache-licensed material. Resolve provenance and the necessary grants
before distributing affected combined binaries.

## Contributions

Use EUPL-1.2 for new original project files unless an existing component's terms
require otherwise. Include an SPDX license identifier and the actual copyright
holder's notice when known. Preserve upstream notices, license texts and
exceptions in imported/derived files. Do not replace an existing license with
the project default merely because a file is modified.

Run `reuse --no-multiprocessing lint` to inspect metadata. Missing copyright-holder metadata currently prevents a passing check. Do not label the repository REUSE-compliant
until those gaps have been resolved and the lint check passes.
