# Filesystem experiments

K3-OS host syscalls use host stdio/filesystem operations, not a guest VFS.
The assembly tree includes ROMFS/VFS demonstrations and many subsystem stubs.
A subsystem filename or success return does not establish filesystem support.

`tools/scripts/k3_mkromfs.py` emits a text word image with magic 7290, a
16-word superblock, one 16-word inode per file, and padded file data. It packs
assembled sh/echo/cat/kbox demos during `make examples`. Its permissive parser
and missing-file handling require further work before using arbitrary inputs.

`core/io.c` has a separate 256-by-64-word RAM disk simulation. Attaching the
generated image path does not populate it; persistent attachment and ROMFS/DMA
sector agreement are unfinished. No ext2, XFS, Btrfs or network filesystem
implementation is established by this repository's named placeholders.
