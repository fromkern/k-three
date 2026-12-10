# Userspace demonstrations

`userspace/` contains C sketches and assembly demos for init, kinit, a shell and
small commands. `make examples` assembles selected `.s` sources; it does not
build the POSIX C sketches with k3cc or provide a complete root filesystem.

`k3linux` is a host simulation which loads an init image, prints a synthetic boot
banner and runs VM/scheduler hooks. Its vector, privilege and scheduling setup
is preliminary. The custom `linux/kernel/vmlinux.s` demo is a different path.
Neither demonstrates booting upstream Linux. Use the tested standalone VM and
K3-OS monitor instructions in README.md for a reproducible introduction.
