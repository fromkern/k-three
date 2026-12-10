<!-- SPDX-License-Identifier: EUPL-1.2 -->
# Native Linux math component

The pinned Linux `lib/math/lcm.c` executes unchanged with the native T27 unsigned
word domain. It exercises real unsigned division/multiplication and GNU `b ?: a`.
Its results wrap modulo `3^27`, the native unsigned cardinality.

Linux's binary GCD implementation uses `ffs`, bitwise flags and shifts by powers
of two. Native shifts use powers of three, so those instructions cannot be reused
unchanged. `linux/native/patches/0001-native-gcd.patch` adds a small Euclidean
branch guarded by `__K3_NATIVE_T27__`. The other branch and original GPL notice
remain intact. The patch is specific to the pinned source and is not a claim of
upstream acceptance or a working kernel configuration.

`linux/native/lib/gcd.c` provides an independently linked native component API,
`k3t_gcd`, with the same mathematical domain. It accepts every natural word,
including values represented by negative encoded cells, and defines gcd(0,0)=0.

Run the real-source integration test with:

```sh
make upstream-lcm-test LINUX_SOURCE=/path/to/linux-6.18.67
```

The test verifies both upstream source hashes, applies the patch with `git apply
--check`, compiles complete source files with isolated scalar interface headers,
and links native K3O modules. It compares Linux gcd, k3t_gcd, lcm and lcm_not_zero
against Python arbitrary-precision gcd/lcm for 22 boundary/random pairs at two
placements. One placement puts the real input array across the T27 encoding cut.
It also reverses the patch and verifies byte-identical restoration of gcd.c.

`build/upstream-lcm/result.json` records source/patch hashes, exact scope and
actual guest outputs. The header adapters do not implement upstream headers,
module exports, Kbuild, kernel entry or `start_kernel()`. Kernel integration still
requires the remaining compiler, object and architecture interfaces.
