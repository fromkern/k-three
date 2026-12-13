<!-- SPDX-License-Identifier: EUPL-1.2 -->
# Reproducible root filesystem

make rootfs or make initramfs produces build/rootfs, build/initramfs.cpio and
build/rootfs-manifest.json. The tree includes standard mountpoint directories,
Trinitas identity, locked root account/group, shell environment, service examples
and all ten kinit targets. The copied console service names /bin/ksh. No default
password or automatic root session is included.

This is a **configuration-only, nonbootable artifact**. There is no /init,
/sbin/kinit, shell executable or native Linux executable payload. The manifest
sets bootable=false and native_executables=[] with the concrete ABI blocker.
--require-bootable rejects the request explicitly. Test harnesses and host ELF
programs are never installed as native commands. Target files describe service
dependencies; they do not themselves perform mounts or shutdown operations.

The uncompressed archive uses Linux's external newc octet format, explicit ASCII
hex u32 fields, deterministic sorted paths/inodes, uid/gid0 and an explicit epoch
(default0, --epoch accepts an external u32 timestamp). These archive metadata
choices provide reproducibility, not a claimed live boot timestamp. Archive
padding is the external format's four/512-octet rule. Text file contents are
external UTF-8. Directory/file permissions are fixed; /tmp is1777 and /root700.
This does not redefine native chars or alignment. Rootfs templates have no
executable permission. Tests independently parse the framing and verify identical
archives and manifests on repeated generation and reject oversized external fields.

The builder owns only build/rootfs(.staging), build/initramfs.cpio and its
manifest. It does not modify the parent initramfs infrastructure. Native payload
installation remains deliberately absent until the kernel can actually load
T27 Linux executables with a verified startup and syscall ABI. The next integration
step is to define a checked native executable manifest/loader contract, then add
installation, /init entry, mounts, console and real PID1 boot tests.
