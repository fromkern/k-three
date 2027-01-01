CC ?= cc
CFLAGS ?= -O2
CPPFLAGS ?=
INCLUDES := -I. -Icore -Itools -Ilinux -Iinclude
WARNFLAGS := -Wall -Wextra -Wpedantic
STD := -std=c11

BUILD := build

LIB := $(BUILD)/libk3.a

TOOLS := $(BUILD)/k3asm $(BUILD)/k3vm $(BUILD)/k3dis $(BUILD)/k3dbg $(BUILD)/k3forth $(BUILD)/k3linux $(BUILD)/k3cc
DEBUG_TOOLS := $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug \
               $(BUILD)/k3dis_debug $(BUILD)/k3dbg_debug $(BUILD)/k3forth_debug $(BUILD)/k3cc_debug

TEST_TERNARY := $(BUILD)/test_ternary
TEST_VM := $(BUILD)/test_vm
TEST_ISA := $(BUILD)/test_isa
TEST_PACKED := $(BUILD)/test_packed
TEST_SYSCALL := $(BUILD)/test_syscall
TEST_IMAGE := $(BUILD)/test_image
TEST_IO := $(BUILD)/test_io
TEST_LINUX := $(BUILD)/test_linux
TEST_TERNARY_DEBUG := $(BUILD)/test_ternary_debug
TEST_VM_DEBUG := $(BUILD)/test_vm_debug
TEST_ISA_DEBUG := $(BUILD)/test_isa_debug
TEST_PACKED_DEBUG := $(BUILD)/test_packed_debug
TEST_SYSCALL_DEBUG := $(BUILD)/test_syscall_debug
TEST_IMAGE_DEBUG := $(BUILD)/test_image_debug
TEST_IO_DEBUG := $(BUILD)/test_io_debug
TEST_LINUX_DEBUG := $(BUILD)/test_linux_debug

LIB_OBJS := $(BUILD)/control.o $(BUILD)/memory.o $(BUILD)/ternary.o $(BUILD)/vm.o $(BUILD)/isa.o $(BUILD)/packed.o $(BUILD)/syscall.o $(BUILD)/image.o $(BUILD)/io.o $(BUILD)/disk.o

TOOL_OBJS := $(BUILD)/k3asm.o $(BUILD)/k3vm.o $(BUILD)/k3dis.o \
             $(BUILD)/k3dbg.o $(BUILD)/image.o $(BUILD)/disasm.o

TEST_TERNARY_OBJS := $(BUILD)/test_ternary.o
TEST_VM_OBJS := $(BUILD)/test_vm.o
TEST_ISA_OBJS := $(BUILD)/test_isa.o
TEST_PACKED_OBJS := $(BUILD)/test_packed.o
TEST_SYSCALL_OBJS := $(BUILD)/test_syscall.o
TEST_IMAGE_OBJS := $(BUILD)/test_image.o
TEST_IO_OBJS := $(BUILD)/test_io.o
TEST_LINUX_OBJS := $(BUILD)/test_linux.o $(BUILD)/sched.o $(BUILD)/sys_k3.o $(BUILD)/procfs.o $(BUILD)/traps.o $(BUILD)/init_task.o $(BUILD)/irq.o $(BUILD)/signal.o

DEBUG_TERNARY_OBJS := $(BUILD)/ternary_debug.o $(BUILD)/test_ternary_debug.o
DEBUG_VM_OBJS := $(BUILD)/ternary_debug.o $(BUILD)/control_debug.o $(BUILD)/memory_debug.o $(BUILD)/vm_debug.o \
                 $(BUILD)/isa_debug.o $(BUILD)/packed_debug.o \
                 $(BUILD)/syscall_debug.o $(BUILD)/image_debug.o $(BUILD)/io_debug.o $(BUILD)/disk_debug.o $(BUILD)/test_vm_debug.o
DEBUG_ISA_OBJS := $(BUILD)/ternary_debug.o $(BUILD)/isa_debug.o \
                  $(BUILD)/test_isa_debug.o
DEBUG_PACKED_OBJS := $(BUILD)/ternary_debug.o $(BUILD)/packed_debug.o \
                    $(BUILD)/test_packed_debug.o
DEBUG_SYSCALL_OBJS := $(BUILD)/ternary_debug.o $(BUILD)/control_debug.o $(BUILD)/memory_debug.o $(BUILD)/vm_debug.o \
                      $(BUILD)/isa_debug.o $(BUILD)/packed_debug.o \
                      $(BUILD)/syscall_debug.o $(BUILD)/image_debug.o $(BUILD)/io_debug.o $(BUILD)/disk_debug.o $(BUILD)/test_syscall_debug.o
DEBUG_IMAGE_OBJS := $(BUILD)/memory_debug.o $(BUILD)/ternary_debug.o $(BUILD)/packed_debug.o \
                    $(BUILD)/image_debug.o $(BUILD)/test_image_debug.o
DEBUG_IO_OBJS := $(BUILD)/ternary_debug.o $(BUILD)/control_debug.o $(BUILD)/memory_debug.o $(BUILD)/vm_debug.o \
                 $(BUILD)/isa_debug.o $(BUILD)/packed_debug.o \
                 $(BUILD)/syscall_debug.o $(BUILD)/image_debug.o $(BUILD)/io_debug.o $(BUILD)/disk_debug.o $(BUILD)/test_io_debug.o
DEBUG_LINUX_OBJS := $(BUILD)/ternary_debug.o $(BUILD)/control_debug.o $(BUILD)/memory_debug.o $(BUILD)/vm_debug.o $(BUILD)/isa_debug.o $(BUILD)/packed_debug.o \
                    $(BUILD)/syscall_debug.o $(BUILD)/image_debug.o $(BUILD)/io_debug.o $(BUILD)/disk_debug.o \
                    $(BUILD)/sched_debug.o $(BUILD)/sys_k3_debug.o $(BUILD)/procfs_debug.o \
                    $(BUILD)/traps_debug.o $(BUILD)/init_task_debug.o $(BUILD)/irq_debug.o $(BUILD)/signal_debug.o $(BUILD)/test_linux_debug.o

DEBUG_FLAGS := -O0 -g3 -fsanitize=address,undefined \
               -fno-omit-frame-pointer

ASAN_ENV := ASAN_OPTIONS=detect_leaks=1 \
            UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1

.PHONY: native-atomic-test native-atomic-debug native-u64-test native-u64-debug native-uaccess-test native-uaccess-debug native-control-test native-control-debug objects-test objects-debug native-scheduler native-scheduler-test native-scheduler-debug native-string-test native-string-debug native-boot native-boot-test native-boot-debug native-buddy-test native-buddy-debug linux-tools-test u32-runtime-test u32-runtime-debug native-port-test native-port-debug native-bitmap-test native-bitmap-debug all tools examples test debug clean

all: $(LIB) $(TOOLS)

tools: $(TOOLS)

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/control.o: core/control.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/control_debug.o: core/control.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/memory.o: core/memory.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/memory_debug.o: core/memory.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/ternary.o: core/ternary.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/vm.o: core/vm.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/isa.o: core/isa.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/packed.o: core/packed.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/syscall.o: core/syscall.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/io.o: core/io.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/disk.o: core/disk.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/ternary_debug.o: core/ternary.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/vm_debug.o: core/vm.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/isa_debug.o: core/isa.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/packed_debug.o: core/packed.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/syscall_debug.o: core/syscall.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/io_debug.o: core/io.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/disk_debug.o: core/disk.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/image_debug.o: core/image.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/test_ternary.o: tests/test_ternary.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/test_vm.o: tests/test_vm.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/test_isa.o: tests/test_isa.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/test_packed.o: tests/test_packed.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/test_syscall.o: tests/test_syscall.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/test_image.o: tests/test_image.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/test_io.o: tests/test_io.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/test_linux.o: tests/test_linux.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/test_ternary_debug.o: tests/test_ternary.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/test_vm_debug.o: tests/test_vm.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/test_isa_debug.o: tests/test_isa.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/test_packed_debug.o: tests/test_packed.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/test_syscall_debug.o: tests/test_syscall.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/test_image_debug.o: tests/test_image.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/test_io_debug.o: tests/test_io.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/test_linux_debug.o: tests/test_linux.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/k3asm.o: tools/k3asm.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/k3vm.o: tools/k3vm.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/k3dis.o: tools/k3dis.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/k3dbg.o: tools/k3dbg.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/k3forth.o: tools/k3forth.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/image.o: core/image.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/disasm.o: core/disasm.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(LIB): $(LIB_OBJS)
	$(AR) rcs $@ $^

$(BUILD)/k3asm: $(BUILD)/k3asm.o $(BUILD)/image.o $(LIB)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $^ -o $@

$(BUILD)/k3vm: $(BUILD)/k3vm.o $(BUILD)/image.o $(BUILD)/disasm.o $(LIB)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $^ -o $@

$(BUILD)/k3dis: $(BUILD)/k3dis.o $(BUILD)/image.o $(BUILD)/disasm.o $(LIB)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $^ -o $@

$(BUILD)/k3dbg: $(BUILD)/k3dbg.o $(BUILD)/image.o $(BUILD)/disasm.o $(LIB)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $^ -o $@

$(BUILD)/k3forth: $(BUILD)/k3forth.o $(BUILD)/image.o $(LIB)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $^ -o $@

$(BUILD)/k3cc: tools/k3cc.c $(wildcard tools/k3cc_*.inc) runtime/uword.c core/image.h core/memory.h core/ternary.h | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $< -o $@

$(BUILD)/boot.o: linux/arch/k3/boot.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/setup.o: linux/arch/k3/kernel/setup.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/process.o: linux/arch/k3/kernel/process.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/sched.o: linux/arch/k3/kernel/sched.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/sys_k3.o: linux/arch/k3/kernel/sys_k3.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/procfs.o: linux/arch/k3/fs/procfs.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/traps.o: linux/arch/k3/kernel/traps.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/init_task.o: linux/arch/k3/kernel/init_task.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/irq.o: linux/arch/k3/kernel/irq.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/signal.o: linux/arch/k3/kernel/signal.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/setup_debug.o: linux/arch/k3/kernel/setup.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/process_debug.o: linux/arch/k3/kernel/process.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/sched_debug.o: linux/arch/k3/kernel/sched.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/sys_k3_debug.o: linux/arch/k3/kernel/sys_k3.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/procfs_debug.o: linux/arch/k3/fs/procfs.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/traps_debug.o: linux/arch/k3/kernel/traps.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/init_task_debug.o: linux/arch/k3/kernel/init_task.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/irq_debug.o: linux/arch/k3/kernel/irq.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/signal_debug.o: linux/arch/k3/kernel/signal.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $(INCLUDES) -MMD -MP -c $< -o $@

$(BUILD)/k3linux: $(BUILD)/boot.o $(BUILD)/setup.o $(BUILD)/process.o $(BUILD)/sched.o $(BUILD)/sys_k3.o $(BUILD)/procfs.o $(BUILD)/traps.o $(BUILD)/init_task.o $(BUILD)/irq.o $(BUILD)/signal.o $(LIB)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $^ -o $@

$(TEST_TERNARY): $(TEST_TERNARY_OBJS) $(LIB)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $^ -o $@

$(TEST_VM): $(TEST_VM_OBJS) $(LIB)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $^ -o $@

$(TEST_ISA): $(TEST_ISA_OBJS) $(LIB)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $^ -o $@

$(TEST_PACKED): $(TEST_PACKED_OBJS) $(LIB)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $^ -o $@

$(TEST_SYSCALL): $(TEST_SYSCALL_OBJS) $(LIB)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $^ -o $@

$(TEST_IMAGE): $(TEST_IMAGE_OBJS) $(LIB)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $^ -o $@

$(TEST_IO): $(TEST_IO_OBJS) $(LIB)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $^ -o $@

$(TEST_LINUX): $(TEST_LINUX_OBJS) $(LIB)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $^ -o $@

$(TEST_TERNARY_DEBUG): $(DEBUG_TERNARY_OBJS)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $^ -o $@

$(TEST_VM_DEBUG): $(DEBUG_VM_OBJS)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $^ -o $@

$(TEST_ISA_DEBUG): $(DEBUG_ISA_OBJS)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $^ -o $@

$(TEST_PACKED_DEBUG): $(DEBUG_PACKED_OBJS)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $^ -o $@

$(TEST_SYSCALL_DEBUG): $(DEBUG_SYSCALL_OBJS)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $^ -o $@

$(TEST_IMAGE_DEBUG): $(DEBUG_IMAGE_OBJS)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $^ -o $@

$(TEST_IO_DEBUG): $(DEBUG_IO_OBJS)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $^ -o $@

$(TEST_LINUX_DEBUG): $(DEBUG_LINUX_OBJS)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $^ -o $@

$(DEBUG_TOOLS): $(wildcard core/*.h)

$(BUILD)/k3asm_debug: core/image.h tools/k3asm.c tools/k3cc_initcalls.inc core/image.c core/ternary.c core/packed.c core/memory.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $(INCLUDES) $(filter %.c,$^) -o $@

$(BUILD)/k3vm_debug: core/image.h tools/k3vm.c core/vm.c core/control.c core/memory.c core/isa.c core/ternary.c core/packed.c core/syscall.c core/image.c core/io.c core/disk.c core/disasm.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $(INCLUDES) $(filter %.c,$^) -o $@

$(BUILD)/k3dis_debug: core/image.h tools/k3dis.c core/isa.c core/ternary.c core/packed.c core/image.c core/disasm.c core/memory.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $(INCLUDES) $(filter %.c,$^) -o $@

$(BUILD)/k3dbg_debug: core/image.h tools/k3dbg.c core/vm.c core/control.c core/memory.c core/isa.c core/ternary.c core/packed.c core/syscall.c core/image.c core/io.c core/disk.c core/disasm.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $(INCLUDES) $(filter %.c,$^) -o $@

$(BUILD)/k3forth_debug: core/image.h tools/k3forth.c core/vm.c core/control.c core/memory.c core/isa.c core/ternary.c core/packed.c core/syscall.c core/image.c core/io.c core/disk.c | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $(INCLUDES) $(filter %.c,$^) -o $@

$(BUILD)/k3cc_debug: tools/k3cc.c $(wildcard tools/k3cc_*.inc) runtime/uword.c core/image.h core/memory.h core/ternary.h | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $(INCLUDES) $< -o $@

examples: $(TOOLS)
	@mkdir -p $(BUILD)/examples
	@set -e; for src in examples/*.s; do \
		name=$$(basename $$src .s); \
		echo "AS $$src"; \
		$(BUILD)/k3asm $$src -o $(BUILD)/examples/$$name.k3 -l $(BUILD)/examples/$$name.lst; \
	done
	@mkdir -p $(BUILD)/userspace
	@if [ -f userspace/init.s ]; then \
		echo "AS userspace/init.s"; \
		$(BUILD)/k3asm userspace/init.s -o $(BUILD)/userspace/init.k3; \
	fi
	@if [ -f userspace/kinit.s ]; then \
		echo "AS userspace/kinit.s"; \
		$(BUILD)/k3asm userspace/kinit.s -o $(BUILD)/userspace/kinit.k3; \
	fi
	@if [ -f userspace/sh.s ]; then \
		echo "AS userspace/sh.s"; \
		$(BUILD)/k3asm userspace/sh.s -o $(BUILD)/userspace/sh.k3; \
	fi
	@if [ -f userspace/echo.s ]; then \
		echo "AS userspace/echo.s"; \
		$(BUILD)/k3asm userspace/echo.s -o $(BUILD)/userspace/echo.k3; \
	fi
	@if [ -f userspace/cat.s ]; then \
		echo "AS userspace/cat.s"; \
		$(BUILD)/k3asm userspace/cat.s -o $(BUILD)/userspace/cat.k3; \
	fi
	@if [ -f userspace/kbox.s ]; then \
		echo "AS userspace/kbox.s"; \
		$(BUILD)/k3asm userspace/kbox.s -o $(BUILD)/userspace/kbox.k3; \
	fi
	@if [ -f linux/kernel/vmlinux.s ]; then \
		echo "AS linux/kernel/vmlinux.s"; \
		$(BUILD)/k3asm linux/kernel/vmlinux.s -o $(BUILD)/vmlinux.k3 -l $(BUILD)/vmlinux.lst; \
	fi
	@echo "MKROMFS $(BUILD)/disk.img"; \
	python3 tools/scripts/k3_mkromfs.py

$(BUILD)/test_control: tests/test_control.c $(LIB)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $(INCLUDES) $< $(LIB) -o $@

$(BUILD)/test_control_debug: tests/test_control.c core/vm.c core/control.c core/memory.c core/ternary.c core/isa.c $(wildcard core/*.h) | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $(INCLUDES) $(filter %.c,$^) -o $@

$(BUILD)/test_memory: tests/test_memory.c $(LIB)
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $(INCLUDES) $< $(LIB) -o $@

$(BUILD)/test_memory_debug: tests/test_memory.c core/vm.c core/control.c core/memory.c core/io.c core/disk.c core/packed.c core/ternary.c core/isa.c $(wildcard core/*.h) | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $(INCLUDES) $(filter %.c,$^) -o $@

$(BUILD)/math_probe: tests/math_probe.c $(LIB) core/ternary.h
	$(CC) $(STD) $(WARNFLAGS) $(CFLAGS) $(CPPFLAGS) $(INCLUDES) $< $(LIB) -o $@

$(BUILD)/math_probe_debug: tests/math_probe.c $(BUILD)/ternary_debug.o core/ternary.h
	$(CC) $(STD) $(WARNFLAGS) $(DEBUG_FLAGS) $(CPPFLAGS) $(INCLUDES) $< $(BUILD)/ternary_debug.o -o $@

KWM_TREE_SRC := tests/linux/kwm_tree_stress.c linux/user/kwm.c linux/user/kwm_tree.c \
                linux/user/kwm_storage.c trinitas/klibc/src/string.c
KWM_TREE_FLAGS := -ffunction-sections -fdata-sections -Wl,--gc-sections \
                  -Ilinux/user -Ilinux/arch/k3/include/uapi -Itrinitas/klibc/include
.PHONY: kwm-tree-test kwm-tree-debug
kwm-tree-test: | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(CPPFLAGS) $(CFLAGS) $(KWM_TREE_FLAGS) $(KWM_TREE_SRC) -o $(BUILD)/kwm_tree_test
	$(BUILD)/kwm_tree_test

kwm-tree-debug: | $(BUILD)
	$(CC) $(STD) $(WARNFLAGS) $(CPPFLAGS) $(DEBUG_FLAGS) $(KWM_TREE_FLAGS) $(KWM_TREE_SRC) -o $(BUILD)/kwm_tree_debug
	$(ASAN_ENV) $(BUILD)/kwm_tree_debug

test: kwm-tree-test
debug: kwm-tree-debug

linux-tools-test:
	python3 tests/test_linux_tools.py
	python3 tests/test_t27_initramfs.py
	python3 tests/test_k3display.py
	python3 tests/test_k3disk.py

u32-runtime-test: $(BUILD)/k3asm $(BUILD)/k3vm
	K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_u32_runtime.py

u32-runtime-debug: $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_u32_runtime.py

native-port-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_native_port.py

native-port-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_native_port.py

native-atomic-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_native_atomic.py

native-atomic-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_native_atomic.py

native-u64-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_native_u64.py

native-u64-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_native_u64.py

native-uaccess-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_native_uaccess.py

native-uaccess-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_native_uaccess.py

native-control-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_native_control.py

native-control-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_native_control.py

wrap-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_wrap.py

wrap-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_wrap.py

asm-codegen-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_asm_codegen.py

asm-codegen-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_asm_codegen.py

wide-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_wide.py

wide-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_wide.py

elf-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_elf.py

elf-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_elf.py

unions-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_unions.py

unions-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_unions.py

cc-driver-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_cc_driver.py

cc-driver-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_cc_driver.py

statements-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_statement_expr.py

statements-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_statement_expr.py

initializers-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_initializers.py

initializers-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_initializers.py

consteval-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_consteval.py

consteval-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_consteval.py

unsigned-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_unsigned.py

unsigned-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_unsigned.py

types-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_types.py

types-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_types.py

objects-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_objects.py

objects-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_objects.py

native-scheduler: $(BUILD)/k3cc $(BUILD)/k3asm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) python3 linux/native/boot/build.py --scheduler --output $(BUILD)/native-scheduler

native-scheduler-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_native_scheduler.py

native-scheduler-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_native_scheduler.py

native-string-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_native_string.py

native-string-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_native_string.py

native-boot: $(BUILD)/k3cc $(BUILD)/k3asm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) python3 linux/native/boot/build.py --output $(BUILD)/native-boot

.PHONY: boot-vmlinux boot-trinitas boot-kwm boot-services boot-knet
boot-knet: VMLINUX_WORK ?= $(BUILD)/knet-linux
boot-knet: K3_UART_VM = $(if $(filter 1,$(KNET_NAT)),python3 -B tools/k3net.py,$(BUILD)/k3vm)
boot-vmlinux: VMLINUX_WORK ?= $(BUILD)/trinity/final
# Foreground the VM in its own process group so its Ctrl-] interrupt
# reaches the guest terminal handler without also interrupting make.
# Job control uses the shell's original stderr to find the terminal.
# Give it the input tty and pass the caller's stderr to K3VM through fd 3.
define run_linux_uart
	@echo 'Starting Linux on K3VM. Wait for ksh$$ and press Ctrl-] to stop the VM.'
	@$(SHELL) -c 'if test -t 0; then set -m; fi; \
		"$$@" 2>&3 3>&- || { status=$$?; test $$status -eq 130 || exit $$status; }' \
		k3-uart $(or $(K3_UART_VM),$(BUILD)/k3vm) --control --memory-limit 134217728 --uart-terminal -s 0 \
		$(if $(2),--disk "$(2)") "$(1)" 3>&2 2<&0
endef

SERVICES_WORK ?= $(BUILD)/trinity/units
# Keep user data outside the disposable kernel build tree.
SERVICES_DISK ?= k-three.k3d
boot-services: $(BUILD)/k3vm
	@test -f "$(SERVICES_WORK)/out/ksh.map.json" && test -f "$(SERVICES_WORK)/out/vmlinux.k3b" || { \
		echo 'Build first with linux/scripts/build-trinitas.sh --services /path/to/linux-6.18.67 "$(SERVICES_WORK)"' >&2; exit 1; }
	$(call run_linux_uart,$(SERVICES_WORK)/out/vmlinux.k3b,$(SERVICES_DISK))

boot-vmlinux boot-knet: $(BUILD)/k3vm
	@test -f "$(VMLINUX_WORK)/out/vmlinux.k3b" || { \
		echo 'Build first with linux/scripts/build-trinitas.sh --vmlinux /path/to/linux-6.18.67 "$(VMLINUX_WORK)"' >&2; exit 1; }
	$(call run_linux_uart,$(VMLINUX_WORK)/out/vmlinux.k3b)

KWM_WIDE ?= 1
# Prefer a dedicated desktop build without changing the UART image.
boot-kwm: VMLINUX_WORK ?= $(if $(wildcard $(BUILD)/kwm-linux/out/vmlinux.k3b),$(BUILD)/kwm-linux,$(BUILD)/trinity/final)
boot-kwm: $(BUILD)/k3vm
	@test -f "$(VMLINUX_WORK)/out/kwm.map.json" && test -f "$(VMLINUX_WORK)/out/vmlinux.k3b" || { \
		echo 'Build first with linux/scripts/build-trinitas.sh --vmlinux /path/to/linux-6.18.67 "$(BUILD)/kwm-linux"' >&2; exit 1; }
	@echo 'Type tde, i3, kwm or kweb at ksh$$ to open the desktop. Ctrl-] stops K3VM.'
	python3 -B tools/k3display.py $(if $(filter 1,$(KNET_NAT)),--net) $(if $(filter 1,$(KWM_WIDE)),--wide) $(if $(and $(wildcard $(VMLINUX_WORK)/out/ksh.map.json),$(SERVICES_DISK)),--disk "$(SERVICES_DISK)") "$(VMLINUX_WORK)/out/vmlinux.k3b"

TRINITAS_WORK ?= $(BUILD)/linux-trinitas
boot-trinitas: $(BUILD)/k3vm
	@test -f "$(TRINITAS_WORK)/image/selected.k3b" || { \
		echo 'Build first with linux/scripts/build-trinitas.sh /path/to/linux-6.18.67 "$(TRINITAS_WORK)"' >&2; exit 1; }
	$(call run_linux_uart,$(TRINITAS_WORK)/image/selected.k3b)

native-boot-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_native_boot.py

native-boot-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_native_boot.py

native-buddy-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_native_buddy.py

native-buddy-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_native_buddy.py

native-bitmap-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_native_bitmap.py

native-bitmap-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_native_bitmap.py

test: kstrtox-test err-identity-test cputime-test log-geometry-test time54-test compiler-tmp-test math54-test variadic-test task-flags-test prandom-test generic-atomic-test lattice-test random-math-test linux-bitmap-test perf-wire-test mmio-geometry-test div54-test kernel-bitops-test diagnostics-test elf-sections-test linux-types-test wrap-test asm-codegen-test wide-test elf-test unions-test cc-driver-test statements-test initializers-test consteval-test unsigned-test types-test native-atomic-test native-u64-test native-uaccess-test native-control-test objects-test native-scheduler-test native-string-test native-boot-test native-buddy-test native-bitmap-test native-port-test u32-runtime-test linux-tools-test $(BUILD)/test_control memory-tools-test $(BUILD)/test_memory $(BUILD)/math_probe $(TEST_TERNARY) $(TEST_VM) $(TEST_ISA) $(TEST_PACKED) $(TEST_SYSCALL) $(TEST_IMAGE) $(TEST_IO) $(TEST_LINUX) examples
	K3MATH=$(abspath $(BUILD)/math_probe) python3 tests/test_math_reference.py
	./$(TEST_TERNARY)
	./$(TEST_VM)
	./$(BUILD)/test_memory
	./$(BUILD)/test_control
	./$(TEST_ISA)
	./$(TEST_PACKED)
	./$(TEST_SYSCALL)
	./$(TEST_IMAGE)
	./$(TEST_IO)
	./$(TEST_LINUX)
	K3ASM=$(abspath $(BUILD)/k3asm) K3DIS=$(abspath $(BUILD)/k3dis) \
	TMP=$(abspath $(BUILD)/asm-tests) sh tests/test_asm.sh
	K3ASM=$(abspath $(BUILD)/k3asm) K3DIS=$(abspath $(BUILD)/k3dis) \
	TMP=$(abspath $(BUILD)/asm-ext-tests) sh tests/test_asm_extended.sh
	K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) \
	OUT=$(abspath $(BUILD)/examples) sh tests/test_examples.sh
	K3ASM=$(abspath $(BUILD)/k3asm) K3DBG=$(abspath $(BUILD)/k3dbg) \
	TMP=$(abspath $(BUILD)/dbg-tests) sh tests/test_dbg.sh
	K3FORTH=$(abspath $(BUILD)/k3forth) K3ASM=$(abspath $(BUILD)/k3asm) \
	K3VM=$(abspath $(BUILD)/k3vm) TMP=$(abspath $(BUILD)/forth-tests) sh tests/test_forth.sh
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) \
	K3VM=$(abspath $(BUILD)/k3vm) \
	TMP=$(abspath $(BUILD)/c-tests) sh tests/test_c.sh

# Keep CPU-heavy sanitizer oracles within their individual wall-clock bounds.
.NOTPARALLEL: debug

debug: kstrtox-debug err-identity-debug cputime-debug log-geometry-debug time54-debug compiler-tmp-debug math54-debug variadic-debug task-flags-debug prandom-debug generic-atomic-debug lattice-debug random-math-debug linux-bitmap-debug perf-wire-debug mmio-geometry-debug div54-debug kernel-bitops-debug diagnostics-debug elf-sections-debug linux-types-debug wrap-debug asm-codegen-debug wide-debug elf-debug unions-debug cc-driver-debug statements-debug initializers-debug consteval-debug unsigned-debug types-debug native-atomic-debug native-u64-debug native-uaccess-debug native-control-debug objects-debug native-scheduler-debug native-string-debug native-boot-debug native-buddy-debug native-bitmap-debug native-port-debug u32-runtime-debug linux-tools-test $(BUILD)/test_control_debug memory-tools-debug $(BUILD)/test_memory_debug $(BUILD)/math_probe_debug $(TEST_TERNARY_DEBUG) $(TEST_VM_DEBUG) $(TEST_ISA_DEBUG) $(TEST_PACKED_DEBUG) $(TEST_SYSCALL_DEBUG) $(TEST_IMAGE_DEBUG) $(TEST_IO_DEBUG) $(TEST_LINUX_DEBUG) $(DEBUG_TOOLS)
	$(ASAN_ENV) K3MATH=$(abspath $(BUILD)/math_probe_debug) python3 tests/test_math_reference.py
	$(ASAN_ENV) ./$(TEST_TERNARY_DEBUG)
	$(ASAN_ENV) ./$(TEST_VM_DEBUG)
	$(ASAN_ENV) ./$(BUILD)/test_memory_debug
	$(ASAN_ENV) ./$(BUILD)/test_control_debug
	$(ASAN_ENV) ./$(TEST_ISA_DEBUG)
	$(ASAN_ENV) ./$(TEST_PACKED_DEBUG)
	$(ASAN_ENV) ./$(TEST_SYSCALL_DEBUG)
	$(ASAN_ENV) ./$(TEST_IMAGE_DEBUG)
	$(ASAN_ENV) ./$(TEST_IO_DEBUG)
	$(ASAN_ENV) ./$(TEST_LINUX_DEBUG)
	$(ASAN_ENV) K3ASM=$(abspath $(BUILD)/k3asm_debug) \
		K3DIS=$(abspath $(BUILD)/k3dis_debug) \
		TMP=$(abspath $(BUILD)/asm-tests-debug) \
		sh tests/test_asm.sh
	$(ASAN_ENV) K3ASM=$(abspath $(BUILD)/k3asm_debug) \
		K3DIS=$(abspath $(BUILD)/k3dis_debug) \
		K3VM=$(abspath $(BUILD)/k3vm_debug) \
		TMP=$(abspath $(BUILD)/asm-ext-tests-debug) \
		sh tests/test_asm_extended.sh
	$(ASAN_ENV) K3ASM=$(abspath $(BUILD)/k3asm_debug) \
		K3VM=$(abspath $(BUILD)/k3vm_debug) \
		OUT=$(abspath $(BUILD)/examples-debug) \
		sh tests/test_examples.sh
	$(ASAN_ENV) K3ASM=$(abspath $(BUILD)/k3asm_debug) \
		K3DBG=$(abspath $(BUILD)/k3dbg_debug) \
		TMP=$(abspath $(BUILD)/dbg-tests-debug) \
		sh tests/test_dbg.sh
	$(ASAN_ENV) K3FORTH=$(abspath $(BUILD)/k3forth_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) \
	K3VM=$(abspath $(BUILD)/k3vm_debug) TMP=$(abspath $(BUILD)/forth-tests-debug) sh tests/test_forth.sh
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) \
		K3ASM=$(abspath $(BUILD)/k3asm_debug) \
		K3VM=$(abspath $(BUILD)/k3vm_debug) \
		TMP=$(abspath $(BUILD)/c-tests-debug) \
		sh tests/test_c.sh

.PHONY: memory-tools-test memory-tools-debug
memory-tools-test: $(TOOLS)
	K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) K3CC=$(abspath $(BUILD)/k3cc) \
	K3DBG=$(abspath $(BUILD)/k3dbg) K3DIS=$(abspath $(BUILD)/k3dis) K3FORTH=$(abspath $(BUILD)/k3forth) \
	TMP=$(abspath $(BUILD)/memory-tool-tests) sh tests/test_memory_tools.sh

memory-tools-debug: $(DEBUG_TOOLS)
	$(ASAN_ENV) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) K3CC=$(abspath $(BUILD)/k3cc_debug) \
	K3DBG=$(abspath $(BUILD)/k3dbg_debug) K3DIS=$(abspath $(BUILD)/k3dis_debug) K3FORTH=$(abspath $(BUILD)/k3forth_debug) \
	TMP=$(abspath $(BUILD)/memory-tool-tests-debug) sh tests/test_memory_tools.sh

clean:
	rm -rf $(BUILD)
	rm -f k3asm k3vm k3dis k3dbg

# Every compiled translation unit must track architecture header changes.
-include $(wildcard $(BUILD)/*.d)

.PHONY: types-test types-debug upstream-memcat-test upstream-argv-test upstream-components-test

upstream-memcat-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_upstream_memcat.py --upstream "$(LINUX_SOURCE)"

upstream-argv-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_upstream_argv.py --upstream "$(LINUX_SOURCE)"

upstream-lcm-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_upstream_lcm.py --upstream "$(LINUX_SOURCE)"

upstream-components-test: upstream-memcat-test upstream-argv-test upstream-lcm-test

.PHONY: unsigned-test unsigned-debug
.PHONY: statements-test statements-debug initializers-test initializers-debug consteval-test consteval-debug upstream-lcm-test

.PHONY: unions-test unions-debug cc-driver-test cc-driver-debug native-kbuild-test native-kbuild-debug
native-kbuild-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	@test -n "$(LINUX_SOURCE)" || { echo 'Set LINUX_SOURCE to the pinned upstream tree' >&2; exit 1; }
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_native_kbuild.py --upstream "$(LINUX_SOURCE)"

native-kbuild-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	@test -n "$(LINUX_SOURCE)" || { echo 'Set LINUX_SOURCE to the pinned upstream tree' >&2; exit 1; }
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_native_kbuild.py --upstream "$(LINUX_SOURCE)" --output $(BUILD)/native-kbuild-debug

.PHONY: wide-test wide-debug elf-test elf-debug

.PHONY: wrap-test wrap-debug asm-codegen-test asm-codegen-debug

.PHONY: linux-types-test linux-types-debug
linux-types-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_linux_types.py

linux-types-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_linux_types.py

.PHONY: diagnostics-test diagnostics-debug elf-sections-test elf-sections-debug
diagnostics-test: $(BUILD)/k3cc
	K3CC=$(abspath $(BUILD)/k3cc) python3 tests/test_diagnostics.py

diagnostics-debug: $(BUILD)/k3cc_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) python3 tests/test_diagnostics.py

elf-sections-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_elf_sections.py

elf-sections-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_elf_sections.py

.PHONY: kernel-bitops-test kernel-bitops-debug
kernel-bitops-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_kernel_bitops.py

kernel-bitops-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_kernel_bitops.py

.PHONY: div54-test div54-debug
div54-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_div54.py

div54-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_div54.py

.PHONY: mmio-geometry-test mmio-geometry-debug
mmio-geometry-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_mmio_geometry.py

mmio-geometry-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_mmio_geometry.py

.PHONY: perf-wire-test perf-wire-debug
perf-wire-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_perf_wire.py

perf-wire-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_perf_wire.py

.PHONY: linux-bitmap-test linux-bitmap-debug
linux-bitmap-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_linux_bitmap.py

linux-bitmap-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_linux_bitmap.py

.PHONY: lattice-test lattice-debug random-math-test random-math-debug
lattice-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_lattice.py

lattice-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_lattice.py

random-math-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_random_math.py

random-math-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_random_math.py

.PHONY: generic-atomic-test generic-atomic-debug
generic-atomic-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_generic_atomic.py

generic-atomic-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_generic_atomic.py

.PHONY: task-flags-test task-flags-debug prandom-test prandom-debug
task-flags-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_task_flags.py

task-flags-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_task_flags.py

prandom-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_prandom.py

prandom-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_prandom.py

.PHONY: variadic-test variadic-debug
variadic-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_variadic.py

variadic-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_variadic.py

.PHONY: math54-test math54-debug
math54-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_math54.py

math54-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_math54.py

.PHONY: compiler-tmp-test compiler-tmp-debug
compiler-tmp-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_compiler_tmp.py

compiler-tmp-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_compiler_tmp.py

.PHONY: time54-test time54-debug
time54-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_time54.py

time54-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_time54.py

.PHONY: log-geometry-test log-geometry-debug
log-geometry-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_log_geometry.py

log-geometry-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_log_geometry.py

.PHONY: cputime-test cputime-debug
cputime-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_cputime.py

cputime-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_cputime.py

.PHONY: err-identity-test err-identity-debug
err-identity-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_err_identity.py

err-identity-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_err_identity.py

.PHONY: kstrtox-test kstrtox-debug
kstrtox-test: $(BUILD)/k3cc $(BUILD)/k3asm $(BUILD)/k3vm
	K3CC=$(abspath $(BUILD)/k3cc) K3ASM=$(abspath $(BUILD)/k3asm) K3VM=$(abspath $(BUILD)/k3vm) python3 tests/test_kstrtox.py

kstrtox-debug: $(BUILD)/k3cc_debug $(BUILD)/k3asm_debug $(BUILD)/k3vm_debug
	$(ASAN_ENV) K3CC=$(abspath $(BUILD)/k3cc_debug) K3ASM=$(abspath $(BUILD)/k3asm_debug) K3VM=$(abspath $(BUILD)/k3vm_debug) python3 tests/test_kstrtox.py
