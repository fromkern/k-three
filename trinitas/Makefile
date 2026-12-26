# SPDX-License-Identifier: EUPL-1.2
.PHONY: all host test debug native check linux-init rootfs initramfs clean
all: host
host:
	python3 tools/build_host.py
test: host
	python3 tests/run_host.py
	$(MAKE) -C kinit test
debug:
	python3 tools/build_host.py --sanitize
	python3 tests/run_host.py --sanitize
	$(MAKE) -C kinit debug
native:
	python3 tools/build_native.py
	$(MAKE) -C kinit native
linux-init:
	python3 tools/build_linux.py
rootfs:
	python3 tools/rootfs.py
initramfs: rootfs
check: test debug native
clean:
	rm -rf build
	$(MAKE) -C kinit clean
