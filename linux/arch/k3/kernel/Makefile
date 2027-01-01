# SPDX-License-Identifier: GPL-2.0-only
#
# arch/k3/kernel/Makefile - Kernel subsystem Makefile for K-Three
#

extra-y := vmlinux.lds

obj-y := head.o entry.o jiffies.o setup.o process.o sched.o traps.o irq.o signal.o \
         sys_k3.o time.o ptrace.o switch.o resume.o clone.o stacktrace.o machine.o
obj-$(CONFIG_MODULES) += k3_ksyms.o
obj-y += user.o
obj-$(CONFIG_K3_INITRAMFS) += console.o k3fb.o knet.o knet_eth.o knet_tcp.o knet_crypto.o binfmt.o unpack.o t27fs.o archive.o
