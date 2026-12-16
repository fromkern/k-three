# SPDX-License-Identifier: GPL-2.0
#
# arch/k3/Makefile - Linux Architecture Makefile for K-Three (Kord-Three)
#

KBUILD_DEFCONFIG := defconfig

# Configuration and documentation targets can run on the host. Compilation must
# use a real K3 target compiler; defining __K3__ here used to disguise host GCC
# output as architecture objects. This check establishes identity, not ABI
# completeness or kernel support.
ifdef need-compiler
ifndef config-build
k3-toolchain-ok := $(shell $(CONFIG_SHELL) $(srctree)/arch/k3/scripts/check-toolchain.sh $(CC) && echo y)
ifneq ($(k3-toolchain-ok),y)
$(error ARCH=k3 requires a K3 target compiler; see Documentation/k3/10-upstream-patching.md in the K-THREE repository)
endif
endif
endif

# Architecture compiler flags
KBUILD_CFLAGS += -pipe

# Memory layout and stack conventions
KBUILD_CFLAGS += -fno-builtin -ffreestanding

# Kernel entry point and core object directories
# scripts/head-object-list.txt orders head.o first in vmlinux.a.
# arch/k3/fs/procfs.c is a host VM adapter built by the repository Makefile.
# Linux procfs is selected by CONFIG_PROC_FS under fs/proc/.
core-y += arch/k3/kernel/
libs-y += arch/k3/lib/

# Linker script
KBUILD_LDS := arch/k3/kernel/vmlinux.lds

all: vmlinux

boot := arch/k3/boot
