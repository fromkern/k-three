<!-- SPDX-License-Identifier: EUPL-1.2 -->
# Native compiler driver and Kbuild integration

`tools/k3-linux-cc` preprocesses C or assembly and invokes the actual native
`k3cc` / `k3asm` backends. `tools/k3-linux-ld` invokes the existing K3O linker.
The target is `k3-unknown-linux-t27`, with native 27-trit words, full ternary
logical addresses and the `t27-word-v1` ABI. These tools do not emit host machine
code or binary-width C types. An explicit native ELF64 transport is available;
see [wide characters and ELF](18-wide-characters-elf.md).

## Implemented interfaces

- `-E`, `-S` and `-c`; C, preprocessed C, assembly and assembly-with-cpp input,
  including stdin. Compilation emits library units with actual K3O linkage.
- Include/define options, forced includes, macro dumps, compiler/target version
  queries, and native assembler version forwarding. Compiler and tool identities
  remain distinct from GCC, GNU as/BFD and LLVM.
- `-MMD`/`-MD`, `-MF`, `-MT`/`-MQ`, `-MP` and Kbuild's `-Wp,-MMD,file` form.
  Dependencies come from actual preprocessing, not an invented source list.
- Output and dependency files are staged after successful compilation. Existing
  files survive source, option, semantic and staging failures. Publication of
  multiple files is not a filesystem transaction if a final rename fails.
- Explicit target type macros, freestanding mode and suppressed host backend
  feature queries. No host GCC/Clang identity or builtin-support claim leaks into
  target preprocessing. Reserved target macros cannot be overridden on the CLI.

Host `cc` is used only as the preprocessor and to build upstream host tools.
Its directive arithmetic still follows host C rules. Radix-sensitive `#if`
expressions require adaptation or a native preprocessor; this is not a complete
native C preprocessing implementation. Host include search paths are disabled.
Accepted optimization levels are requests only: the backend has no optimizer.
Unsupported semantic, instrumentation, ABI and code-generation flags fail.
`--k3-capabilities` explicitly distinguishes ELF transport support from the
unfinished kernel ELF ABI and GNU/kernel compatibility.

## Actual upstream object build

```sh
make native-kbuild-test LINUX_SOURCE=/path/to/linux-6.18.67
make native-kbuild-debug LINUX_SOURCE=/path/to/linux-6.18.67
```

The probe verifies pinned upstream file hashes, then uses the real
`scripts/Makefile.build`, `Makefile.lib`, `Makefile.compiler`, `Kbuild.include`
and host `fixdep`. It compiles native GCD, page and bitmap components plus an
executable harness. Upstream `compiler_types.h` is forcibly included by the
unchanged Kbuild object rule; a narrow selector adds the native compiler header.
The probe explicitly defines `__KERNEL__`, so its kernel declarations,
`compiler_attributes.h` and `compiler-context-analysis.h` are actually parsed
by the native frontend. Runtime checks exercise upstream ftrace union aliases,
and unchanged `linux/kbuild.h` macros produce ten verified native layout
constants through the actual assembly and sed-offsets rules. Earlier probes
without `__KERNEL__` did not validate the kernel-only declarations. Union and anonymous-member layouts use
native word extents. These are real upstream header dependencies.

The probe checks that unchanged inputs preserve object timestamps, changing the
native type header rebuilds all dependents, and linked results execute at two
placements. It verifies native compiler/assembler/linker version recognition
and reverses the compiler selector/tool-registration patches byte for byte.
The native character/frame policy is separately exercised by the full prepare probe. Evidence is recorded in
`build/native-kbuild/result.json` and the corresponding debug directory.

This is an isolated Kbuild object-rule integration. It also runs the real upstream ELF/mk_elfconfig stage and records the
subsequent module-tool failure separately. It does not establish a configured
kernel build, a complete modpost executable, vmlinux linking or `start_kernel()`.

## Top-level configuration and remaining blockers

```sh
python3 linux/scripts/probe-native-prepare.py \
  --upstream /path/to/linux-6.18.67 --workdir /tmp/new-k3-prepare
```

This creates a persistent scratch source/output tree. Unchanged source paths
are read-only links; patched directories and `arch/k3` are isolated copies.
The real `defconfig` and `prepare` commands use native CC and LD. Logs and a JSON
report retain the actual stage exits. No failure is converted into boot evidence.

Native tool version/Kconfig registration allows actual ARCH=k3 defconfig to
complete. Real bounds.s/bounds.h and architecture asm-offsets now generate.
Thirty-seven kernel and architecture objects build through configured upstream Kbuild recipes and
execute in an independent native primitive harness. Full prepare still fails in
kernel/sched/rq-offsets.s. Maple Boolean flags now use native trit positions;
height is a separate native ordinal, initialized/copied/reset with the tree.
[Native wide arithmetic](30-native-wide-math.md) and [native timestamps](31-native-time.md)
replace the former binary limit calculations. The fixed lexer window can now
recycle complete declarations. The [scheduler work](32-native-printk-sched.md)
and [MM integration](33-native-kernel-layout.md) move the first reported
rq-offsets failure to the binary complement in linux/signal.h.
Maple pointer tags, node alignment/allocator contracts
and full RCU traversal remain unported; flag metadata success is not a working tree. See [Maple metadata](29-native-maple-metadata.md).
Native multiword task flags and stateless reporting components are verified.
Initial-task constants, fork, kthread and selected scheduler consumers use
explicit flag records; the complete caller audit remains open. Native scalar
variadic calls and all five va_list operations are implemented and tested across
register/stack and ELF translation-unit boundaries. The compiler checks ordinary literal
printf conversions on direct calls with visible attributes, stages cold bodies
after normal code, and guards noreturn calls against a returning callee.
Sectioned objects preserve .init.text and .init.data with distinct ELF flags.
GNU case ranges split at the natural word encoding cut when necessary.
Kbuild compiles the canonical task layout in COMPILE_OFFSETS mode.
The guest verifies task flags and reschedule operations on this type.
See [native task flags](28-native-task-flags.md).
The native random.h adapter compiles but its real upstream entropy-provider
link remains incomplete. See [native randomness](27-native-randomness.md).
Native bitmap operations now use 27 logical trits and word-unit storage. Perf UAPI now uses explicit octet field codecs, without a
binary CPU endian definition. The
modpost/219 device-marker checks remain valid; module ingestion still rejects
experimental transports until native metadata/readers exist. See
[native Linux bitmaps](26-native-linux-bitmaps.md).

The generic patches add native compiler selection and separate native tool
version/configuration identities. Other compiler paths and upstream license
notices are preserved. Identification is not a claim of kernel readiness.

Host compiler staging honors `TMPDIR` with private files unlinked before use.
For the complete regression suite, choose a writable temporary directory outside
both project and upstream trees: installer/patch tests deliberately reject
in-tree targets. This host scratch placement does not change guest storage or ABI.
