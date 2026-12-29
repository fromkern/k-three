# Filesystem experiments

K3-OS host syscalls use host stdio/filesystem operations, not a guest VFS.
The assembly tree includes ROMFS/VFS demonstrations and many subsystem stubs.
A subsystem filename or success return does not establish filesystem support.

`tools/scripts/k3_mkromfs.py` emits a text word image with magic 7290, a
16-word superblock, one 16-word inode per file, and padded file data. It packs
assembled sh/echo/cat/kbox demos during `make examples`. Its permissive parser
and missing-file handling require further work before using arbitrary inputs.

The native Linux port uses a separate [T27FS volume](38-t27fs.md) on the
6,561-sector MMIO controller. Its K3D backing file contains packed T27 words.
The text ROMFS images above are incompatible with K3D.
