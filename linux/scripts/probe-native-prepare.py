#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Run actual ARCH=k3 configuration/prepare in an isolated upstream shadow tree.

The source tree remains read-only. Unchanged directories are symlinked; include,
init, scripts, lib and selected core/RNG source files are copied before applying explicit
native compiler patches.
The report preserves real failure status, without substituting successful output.
"""
from pathlib import Path
import argparse
import hashlib
import os
import json
import shutil
import subprocess
import sys

ROOT=Path(__file__).resolve().parents[2]


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--upstream',type=Path,required=True)
    parser.add_argument('--workdir',type=Path,required=True,help='new persistent scratch directory')
    parser.add_argument('--timeout',type=int,default=300)
    parser.add_argument('--config',choices=('defconfig','boot_defconfig','trinitas_defconfig','network_defconfig'),default='defconfig')
    args=parser.parse_args()
    created=False
    report={'is_linux_boot':False,'is_upstream_kernel_build':False,'stages':[]}
    try:
        upstream=args.upstream.resolve();workdir=args.workdir.resolve()
        if not (upstream/'init/main.c').is_file() or not (upstream/'kernel/fork.c').is_file():
            raise ValueError('requires a full local upstream Linux tree')
        if args.timeout<=0:raise ValueError('timeout must be positive')
        if workdir==upstream or upstream in workdir.parents:
            raise ValueError('workdir must be outside the upstream source tree')
        workdir.mkdir(parents=True,exist_ok=False);created=True
        source=workdir/'source';source.mkdir();output=workdir/'out';output.mkdir()
        report['upstream']=str(upstream)
        report['upstream_makefile_sha256']=hashlib.sha256((upstream/'Makefile').read_bytes()).hexdigest()
        report['source_strategy']='read-only upstream links; isolated include/init/scripts/lib, fork/kthread and RNG provider sources, native arch overlay'
        for path in upstream.iterdir():
            if path.name in ('.git','.config','arch'):continue
            if path.name=='net' and args.config=='network_defconfig':
                (source/'net').mkdir()
                for item in path.iterdir():
                    target=source/'net'/item.name
                    if item.name in ('core','ipv4','ethernet','netlink'):
                        shutil.copytree(item,target,symlinks=True)
                    elif item.name=='socket.c':
                        shutil.copyfile(item,target)
                    else:
                        target.symlink_to(item,target_is_directory=item.is_dir())
            elif path.name=='drivers':
                # Copy patch targets locally. Never write
                # through the original upstream drivers symlink.
                (source/'drivers').mkdir()
                for driver in path.iterdir():
                    target=source/'drivers'/driver.name
                    network=driver.name=='net' and args.config=='network_defconfig'
                    if driver.name not in ('char','base') and not network:
                        target.symlink_to(driver,target_is_directory=driver.is_dir())
                        continue
                    target.mkdir()
                    for item in driver.iterdir():
                        if (driver.name,item.name) in {('net','loopback.c'),('char','mem.c'),('base','topology.c'),
                            ('char','random.c'),('base','core.c'),('base','dd.c'),('base','base.h'),
                            ('base','map.c'),('base','devres.c'),('base','platform.c'),('base','cpu.c'),
                            ('base','cacheinfo.c'),('base','swnode.c'),('base','property.c')}:
                            shutil.copy2(item,target/item.name)
                        else:(target/item.name).symlink_to(item,target_is_directory=item.is_dir())
            elif path.name=='fs':
                (source/'fs').mkdir()
                for item in path.iterdir():
                    if item.name in ('Makefile','kernel_read_file.c','statfs.c','remap_range.c','fcntl.c','sync.c','splice.c','d_path.c','file_attr.c','readdir.c','fs-writeback.c','select.c','attr.c','bad_inode.c','utimes.c','stack.c','pnode.c','pnode.h','xattr.c','ioctl.c','fs_types.c','libfs.c','stat.c','anon_inodes.c','pipe.c','namei.c','filesystems.c','fs_context.c','fsopen.c','fs_parser.c','mnt_idmapping.c','dcache.c','mount.h','super.c','fhandle.c','nsfs.c','pidfs.c','namespace.c','init.c','char_dev.c','read_write.c','signalfd.c','inode.c','eventpoll.c','seq_file.c','file.c','open.c','file_table.c','fs_struct.c','exec.c','internal.h'):shutil.copy2(item,source/'fs'/item.name)
                    elif item.name in ('proc','ramfs'):shutil.copytree(item,source/'fs'/item.name,symlinks=True)
                    else:(source/'fs'/item.name).symlink_to(item,target_is_directory=item.is_dir())
            elif path.name=='kernel':
                # Isolate changed core callers/headers; never mutate upstream.
                target=source/'kernel';target.mkdir()
                for item in path.iterdir():
                    if item.name in ('Makefile','iomem.c','irq_work.c','up.c','nsproxy.c','nscommon.c','nstree.c','params.c','panic.c','softirq.c','pid.c','sys.c','cred.c','fork.c','exit.c','kthread.c','cpu.c','resource.c','sysctl.c','user.c','capability.c','signal.c','ptrace.c','umh.c','ksysfs.c','groups.c','regset.c','ucount.c','async.c','smpboot.c','reboot.c','notifier.c','range.c','task_work.c','extable.c','workqueue_internal.h','workqueue.c'):shutil.copy2(item,target/item.name)
                    elif item.name in ('printk','time','rcu','irq','locking','power','dma'):shutil.copytree(item,target/item.name,symlinks=True)
                    elif item.name=='bpf' and args.config=='network_defconfig':
                        shutil.copytree(item,target/item.name,symlinks=True)
                    elif item.name=='sched':
                        scheduler=target/'sched';scheduler.mkdir()
                        for header in item.iterdir():
                            if header.name in ('Makefile','syscalls.c','deadline.c','topology.c','loadavg.c','cpudeadline.h','cpudeadline.c','rt.c','sched-pelt.h','pelt.c','build_policy.c','debug.c','stats.h','ext.h','fair.c','pelt.h','sched.h','core.c','idle.c','build_utility.c','wait.c','clock.c','cputime.c'):shutil.copy2(header,scheduler/header.name)
                            else:(scheduler/header.name).symlink_to(header,target_is_directory=header.is_dir())
                    else:(target/item.name).symlink_to(item,target_is_directory=item.is_dir())
            elif path.name in ('include','init','scripts','lib','mm','security'):shutil.copytree(path,source/path.name,symlinks=path.name=='scripts')
            elif path.name in ('Makefile','.gitattributes'):shutil.copy2(path,source/path.name)
            else:(source/path.name).symlink_to(path,target_is_directory=path.is_dir())
        (source/'arch').mkdir()
        for path in (upstream/'arch').iterdir():
            if path.name!='k3':(source/'arch'/path.name).symlink_to(path,target_is_directory=path.is_dir())
        shutil.copytree(ROOT/'linux/arch/k3',source/'arch/k3')
        shutil.copytree(ROOT/'linux/native/include/k3',source/'arch/k3/include/k3')
        for name in ('control.c','atomic.c','page.c','string.c','uaccess.c'):
            shutil.copyfile(ROOT/'linux/native/lib'/name,source/'arch/k3/lib/native'/name)
        report['patches']=[]
        (workdir/'patches').mkdir()

        def apply_patch(name):
            original_patch=ROOT/'linux/native/patches'/name
            patch=workdir/'patches'/name
            shutil.copy2(original_patch,patch)
            for options in (['--check'],['--whitespace=error']):
                # A shadow inside the checkout must not inherit its Git prefix.
                # Otherwise git apply skips new files in mixed-format diffs.
                subprocess.run(['git','apply',*options,str(patch)],cwd=source,check=True,
                               env=dict(os.environ, GIT_CEILING_DIRECTORIES=str(workdir)))
            report['patches'].append({'name':name,'sha256':hashlib.sha256(patch.read_bytes()).hexdigest()})

        for name in ('0001-native-gcd.patch','0002-native-compiler-selector.patch','0003-native-compiler-version.patch','0004-native-character-abi.patch','0005-uuid-type-dependencies.patch','0006-native-kernel-types.patch','0007-native-device-layout.patch','0008-modpost-transport-contract.patch','0009-native-bitops-selection.patch','0010-bounds-enum-dependencies.patch','0011-native-signal-math-dependencies.patch','0012-native-page-irq-geometry.patch','0013-native-align-pfn.patch','0014-native-size-limits.patch','0015-native-swab-boundary.patch','0016-native-perf-wire-fields.patch','0017-native-allocation-metadata.patch','0018-native-bitmap-scans.patch','0019-native-bitmap-operations.patch','0020-native-random-interface.patch','0021-native-call-irq-flags.patch','0022-native-task-flags.patch','0023-native-prandom-boundary.patch','0024-native-record-alignment-rcu.patch','0025-native-job-control-storage.patch','0026-native-task-flag-scopes.patch','0027-native-maple-flag-metadata.patch','0028-native-fork-kthread-flags.patch','0029-native-wide-arithmetic-selection.patch','0030-native-time.patch','0031-native-printk-geometry.patch','0032-native-thread-reads.patch','0033-native-sched-cputime.patch','0034-native-error-identities.patch','0035-native-guard-errors.patch','0036-native-hex-octets.patch','0037-native-kstrtox.patch','0038-native-scale.patch','0039-native-nodemask-dependencies.patch','0040-native-random-bit.patch','0041-native-cpumask.patch','0042-native-preempt-model.patch','0043-native-rseq-dependency.patch','0044-native-trace-dependencies.patch','0045-native-scheduler-layout.patch','0046-native-reschedule.patch','0047-native-deadline.patch','0048-native-maple-init.patch','0049-native-timex.patch','0050-native-jiffies.patch','0051-native-timekeeping.patch','0052-native-untraced-reschedule.patch','0053-native-page-batches.patch','0054-native-mm-inherit.patch','0055-srcu-index.patch','0056-native-mm-counters.patch','0057-native-folio-layout.patch','0058-native-mm-atomics.patch','0059-native-seqcount.patch','0060-native-notifier.patch','0061-native-tiny-srcu.patch','0062-native-signal-sets.patch','0063-native-rq-layout.patch','0064-native-capability.patch','0065-native-netns-dependencies.patch','0066-native-preempt-guards.patch','0067-native-vtime-flags.patch','0068-native-xarray-entries.patch','0069-native-folio-unlock.patch','0070-native-boot-deps.patch','0071-native-console.patch','0072-native-kdev.patch','0073-native-workqueue.patch','0074-native-unmasked-addresses.patch','0075-native-ida-limits.patch','0076-native-rate-clock.patch','0077-native-radix-iterator.patch','0078-native-uevent-sequence.patch','0079-native-debug.patch','0080-native-printk-range.patch','0081-native-rootfs.patch','0082-native-mount.patch','0083-native-namespace.patch','0084-native-ring.patch','0085-native-clone-args.patch','0086-native-hrtimer.patch','0087-native-vma.patch','0088-native-sections.patch','0089-native-signal-time.patch','0090-native-ioport.patch','0091-native-ioprio.patch','0092-native-slab.patch','0093-native-wakeup.patch','0094-native-qtree.patch','0095-native-kernfs.patch','0096-native-cell-search.patch','0097-native-inode-time.patch','0098-native-mode.patch','0099-native-fmode.patch','0100-native-file-ref.patch','0101-native-fd.patch','0102-native-inode-block.patch','0103-native-file-offsets.patch','0104-native-exec.patch','0105-native-nommu.patch','0106-native-epoll.patch','0107-native-inet.patch','0108-native-seq.patch','0109-native-init-task.patch','0110-native-security.patch','0111-native-head.patch','0112-native-syscall-trace.patch','0113-native-memblock-pfn.patch','0114-native-highmem.patch','0115-native-init-acpi.patch','0116-native-sched-clock.patch','0117-native-printk-tty.patch','0118-native-init-tracing.patch','0119-native-security-net.patch','0120-native-init-mm.patch','0121-native-bvec.patch','0122-native-context-switches.patch','0123-native-builtin-boot.patch','0124-native-pagemap.patch','0125-native-log-header.patch','0126-native-irqd.patch','0127-native-clocksource.patch','0128-native-sched-deps.patch','0129-native-devkmsg.patch','0130-native-dummychip.patch','0131-native-stats.patch','0132-native-rq-clock.patch','0133-native-irq-deps.patch','0134-native-log-migration.patch','0135-native-boot-task-flags.patch','0136-native-root-cgroup.patch','0137-native-scoped-guard.patch','0138-native-memcg-id.patch','0139-native-sched-probes.patch','0140-native-rmap.patch','0141-native-builtin-params.patch','0142-native-log-time.patch','0143-native-sched-runtime.patch','0144-native-printk-store.patch','0145-native-boot-config.patch','0146-native-console-seq.patch','0147-native-nbcon-owner.patch','0148-native-boot-net-perf.patch','0149-native-printk-workers.patch','0150-native-worker-flags.patch','0151-native-builtin-main.patch','0152-native-rq-avg.patch','0153-native-sched-rng.patch','0154-native-rq-clock-flags.patch','0155-native-entropy-block.patch','0156-native-initcall-time.patch','0157-native-param-level.patch','0158-native-util-marker.patch','0159-native-sched-workers.patch','0160-native-ramfs-deps.patch','0161-native-ratelimit-string.patch','0162-native-version-notes.patch','0163-native-mman.patch','0164-native-nommu-pmd.patch','0165-native-vma-recency.patch','0166-native-page-consumers.patch','0167-native-softirq-flags.patch','0168-native-fs-refs.patch','0169-native-disabled-deps.patch','0170-native-pid-marker.patch','0171-native-boot-events.patch','0172-native-tty-config.patch','0173-native-optional-services.patch','0174-native-bpf-events.patch','0175-native-sg-links.patch','0176-native-sg-callbacks.patch','0177-native-nommu-folio.patch','0178-native-page-siblings.patch','0179-native-nommu-walk.patch','0180-native-irq-owner.patch','0181-native-pidfd-lifetime.patch','0182-native-mempool.patch','0183-native-cache-alloc.patch','0184-native-mempool-deps.patch','0185-native-cache-interfaces.patch','0186-native-percpu-scalar.patch','0187-native-builtin-strings.patch','0188-native-irq-regs.patch','0189-native-cell-compare.patch','0190-native-char-classes.patch','0191-native-credential-flags.patch','0192-native-security-context-length.patch','0193-native-restart-block.patch','0194-native-jobctl.patch','0195-native-signal-selectors.patch','0196-native-siginfo-sentinels.patch','0197-native-signal-diagnostics.patch','0198-native-sigchld.patch','0199-native-exec-generation.patch','0200-native-signal-lifetimes.patch','0201-native-hrtimeout.patch','0202-native-sleep-range.patch','0203-native-altstack.patch','0204-native-fork-selectors.patch','0205-native-clone-args.patch','0206-native-unshare-selectors.patch','0207-native-fork-dependencies.patch','0208-native-fork-builtin.patch','0209-native-fork-rss.patch','0210-native-nsproxy.patch','0211-native-ns-type.patch','0212-native-ns-cookie-init.patch','0213-native-nstree.patch','0214-native-rbtree.patch','0215-native-fdtable.patch','0216-native-fmode-release.patch','0217-native-block-operation.patch','0218-native-filemap-alignment.patch','0219-native-writeback-counters.patch','0220-native-cache-ranges.patch','0221-native-errseq.patch','0222-native-folio-read-range.patch','0223-native-read-batches.patch','0224-native-filemap-read.patch','0225-native-cache-io.patch','0226-native-filemap-seek.patch','0227-native-buffer-count.patch','0228-native-wait-flags.patch','0229-native-folio-order.patch','0230-native-wait-selectors.patch','0231-native-exit-dependencies.patch','0232-native-exit.patch','0233-native-vfs-notification-types.patch','0234-native-scalar-io.patch','0235-native-file-lifetime.patch','0236-native-pid-queries.patch','0237-native-mutex-owner.patch','0238-native-mm-release.patch','0239-native-thread-budget.patch','0240-native-fork-flags.patch','0241-native-parser.patch','0242-native-cpu-init.patch','0243-native-fadvise.patch','0244-native-resource-tree.patch','0245-native-oom-accounting.patch','0246-native-identity.patch','0247-native-capability.patch','0248-native-sched-capacity.patch','0249-native-sched-features.patch','0250-native-maccess.patch','0251-native-block-geometry.patch','0252-native-folio-compat.patch','0253-native-ptrace-selectors.patch','0254-native-ptrace-core.patch','0255-native-umh.patch','0256-native-writeback.patch','0257-native-readahead.patch','0258-native-user-string.patch','0259-native-process-control.patch','0260-native-swap-lru.patch','0261-native-printk-refcount.patch','0262-native-truncate.patch','0263-native-workqueue-core.patch','0264-native-exception-search.patch','0265-native-kernel-params.patch','0266-native-cond-syscall.patch','0267-native-notifiers-kernel-attributes.patch','0268-native-reboot-shrinker.patch','0269-native-vmscan.patch','0270-native-async-tiny-shmem.patch','0271-native-open-flags.patch','0272-native-ucount-rcuref.patch','0273-native-user-length-regset.patch','0274-native-mm-util.patch','0275-native-builtin-groups-vmstat.patch','0276-native-scheduler-yield.patch','0277-native-pelt.patch','0278-native-scheduler-accounting.patch','0279-native-runqueue-clock.patch','0280-native-wchan.patch','0281-native-slab-large.patch','0282-native-scheduler-classes.patch','0283-native-kmalloc-caches.patch','0284-native-eevdf.patch','0285-native-fair-placement.patch','0286-native-static-keys-semaphores.patch','0287-native-slub-transactions.patch','0288-native-scheduler-utility.patch','0289-native-blake2s.patch','0290-native-deadline-params.patch','0291-native-tick-accounting.patch','0292-native-deadline-accounting.patch','0293-native-sched-attributes.patch','0294-native-irq-pool.patch','0295-native-random-event-uapi.patch','0296-native-crng-chacha.patch','0297-native-rwsem.patch','0298-native-percpu.patch','0299-native-mm-init.patch','0300-native-percpu-locks-slab-common.patch','0301-native-memory-report-qos.patch','0302-native-irq-workingset.patch','0303-native-page-types-diagnostics.patch','0304-native-threaded-irq-gup.patch','0305-native-memblock-cursors.patch','0306-native-irq-detection-resend.patch','0307-native-nommu-vmas.patch','0308-native-rcu-grace-periods.patch','0309-native-initcall-ids.patch','0310-native-page-allocator.patch','0311-native-rwx-config.patch','0312-native-page-fragments.patch','0313-native-kernel-format-allocation.patch','0314-native-delay-calibration.patch','0315-native-exec.patch','0316-native-dma.patch','0317-native-string-helpers-up.patch','0318-native-vfs-offsets.patch','0319-native-clock-and-chardev.patch','0320-native-init-vfs.patch','0321-native-driver-model.patch','0322-native-device-resources.patch','0323-native-usercopy.patch','0324-native-irq-work.patch','0325-native-iomem.patch','0326-native-super.patch','0327-native-wheel.patch','0328-native-hrtimer.patch','0329-native-printf-core.patch','0330-native-timerqueue.patch','0331-native-simple-numbers.patch','0332-native-dcache.patch','0333-native-iversion.patch','0334-native-maple-links.patch','0335-native-radix-links.patch','0336-native-seq-positions.patch','0337-native-periodic-clockevents.patch','0338-native-jiffies-clock.patch','0339-native-clocksource.patch','0340-native-time-read.patch','0341-native-time-snapshots.patch','0342-native-time-writer.patch','0343-native-time-latch.patch','0344-native-time-correlation.patch','0345-native-time-init.patch','0346-native-time-advance.patch','0347-native-ntp.patch','0348-native-nsfs.patch','0349-native-pidfs.patch','0350-native-timer-list.patch','0351-native-inode.patch','0352-native-mount-flags.patch','0353-native-ramfs.patch','0354-native-timeconv.patch','0355-native-fs-context.patch','0356-native-namei-access.patch','0357-native-timecounter.patch','0358-native-driver-probe.patch','0359-native-alarmtimer.patch','0360-native-debug-keys.patch','0361-native-pipes.patch','0362-native-statx.patch','0363-native-basic-clocks.patch','0364-native-init-stat.patch','0365-native-commoncap.patch','0366-native-path-walk.patch','0367-native-format.patch','0368-native-scan.patch','0369-native-libfs.patch','0370-native-inode-operation-flags.patch','0371-native-file-types.patch','0372-native-fcntl.patch','0373-native-ioctl.patch','0374-native-d-path.patch','0375-native-idr.patch','0376-native-file-attr.patch','0377-native-readdir.patch','0378-native-writeback.patch','0379-native-iov-iter.patch','0380-native-select.patch','0381-native-setattr.patch','0382-native-static-exports.patch','0383-native-device-links.patch','0384-native-inode-timestamps.patch','0385-native-mount-propagation.patch','0386-native-configured-providers.patch','0387-native-xattr.patch','0388-native-xarray.patch','0389-native-splice.patch','0390-native-panic-diagnostics.patch','0391-native-sync.patch','0392-native-writeback-proportions.patch','0393-native-rlimit-provider.patch','0394-native-mount-ids.patch','0395-native-hex-seq.patch','0396-native-namespace.patch','0397-native-scatterlist.patch','0398-native-remap-range.patch','0399-native-uuid.patch','0400-native-fwnode.patch','0401-native-bitmap-str.patch','0402-native-platform-devices.patch','0403-native-extended-format.patch','0404-native-boot-memory.patch','0405-native-libmath.patch','0406-native-fs-sizes.patch','0407-native-archive-codecs.patch','0408-native-bulk-mmio.patch','0409-native-percpu-slots.patch','0410-native-zero-counts.patch','0411-native-clockevent.patch','0412-native-radix-node-identity.patch','0413-native-compound-page-link.patch','0414-native-objpool-sequences.patch','0415-native-kprobe-flags.patch','0416-native-xarray-conflict.patch','0417-native-system-queries.patch','0418-native-directory-syscalls.patch','0419-native-hwprobe.patch','0420-native-file-syscalls.patch','0421-native-vfs-error-pointers.patch','0422-native-list-sort-windows-pio-prandom.patch','0423-native-fifo-and-memory-devices.patch','0424-native-radix-and-fixed-point.patch','0425-native-wide-atomics-rhashtable.patch','0426-native-buildid-siphash.patch','0427-native-kernel-link-lifetimes.patch','0428-native-vmlinux-elf-contract.patch','0429-native-device-attribute-permissions.patch','0430-native-process-syscalls.patch','0431-native-uart-jobs.patch','0432-native-dup.patch'):
            apply_patch(name)
        if args.config == 'network_defconfig':
            for name in (
                '0433-native-packet-fields.patch',
                '0434-native-ipv4-prefixes.patch',
                '0435-native-internet-checksum.patch',
                '0436-native-net-flow.patch',
                '0437-native-link-headers.patch',
                '0438-native-sockptr.patch',
                '0439-native-cacheline-groups.patch',
                '0440-native-netdev-features.patch',
                '0441-native-dst-count.patch',
                '0442-native-flow-keys.patch',
                '0443-native-netmem.patch',
                '0444-native-skb-storage.patch',
                '0445-native-netdev-headroom.patch',
                '0446-native-ip-length.patch',
                '0447-native-sendpages.patch',
                '0448-native-scm-dependencies.patch',
                '0449-native-net-geometry.patch',
                '0450-native-dql-and-prefetch.patch',
                '0451-native-xmit-state.patch',
                '0452-native-netdev-stats.patch',
                '0453-native-global-poll-time.patch',
                '0454-native-netlink-fields.patch',
                '0455-native-jhash-keys.patch',
                '0456-native-inet-masks.patch',
                '0457-native-neighbour-lookup.patch',
                '0458-native-route-metrics.patch',
                '0459-native-fib-ports.patch',
                '0460-native-bpf-uapi.patch',
                '0461-native-sha2-initial-words.patch',
                '0462-native-bpf-pointers.patch',
                '0463-native-btf-fields.patch',
                '0464-native-bpf-stream-limit.patch',
                '0465-native-rqspinlock-word.patch',
                '0466-native-socket-data.patch',
                '0467-native-l3-fib-table.patch',
                '0468-native-bpf-program.patch',
                '0469-native-ethernet.patch',
                '0470-native-ethtool-cookie.patch',
                '0471-native-compat-ipc-layout.patch',
                '0472-native-ethtool-stats.patch',
                '0473-native-inet-ack.patch',
                '0474-native-inet-address-fields.patch',
                '0475-native-flow-stats.patch',
                '0476-native-request-socket.patch',
                '0477-native-vlan-header.patch',
                '0478-native-qdisc-fields.patch',
                '0479-native-net-stats-layout.patch',
                '0480-native-socket-filter.patch',
                '0481-native-skb-vlan.patch',
                '0482-native-inet-options.patch',
                '0483-native-bridge-state.patch',
                '0484-native-tnum-predicates.patch',
                '0485-native-unaligned-octets.patch',
                '0486-native-verifier-metadata.patch',
                '0487-native-udp-hash.patch',
                '0488-native-ptp-type.patch',
                '0489-native-timewait-fields.patch',
                '0490-native-compat-group-layout.patch',
                '0491-native-tcp-header-length.patch',
                '0492-native-dispatch-address.patch',
                '0493-native-classid-value.patch',
                '0494-native-netfilter-verdict.patch',
                '0495-native-loopback.patch',
                '0496-native-virtio-feature-records.patch',
                '0497-native-uevent-group.patch',
                '0498-native-inet6-addresses.patch',
                '0499-native-neighbour-hashes.patch',
                '0500-native-route-keys.patch',
                '0501-native-ipv4-packet-path.patch',
                '0502-native-protocol-registration.patch',
                '0503-native-rcu-bucket-markers.patch',
                '0504-native-udp-flow.patch',
                '0505-native-ping-sockets.patch',
                '0506-native-record-fields.patch',
                '0507-native-virtio-octets.patch',
                '0508-native-sha2-octets.patch',
                '0509-native-xdp-frames.patch',
                '0510-native-inet-buckets.patch',
                '0511-native-ip-ecn.patch',
                '0512-native-xfrm-selectors.patch',
                '0513-native-socket-flags.patch',
                '0514-native-bpf-relocations.patch',
                '0515-native-icmpv4.patch',
                '0516-native-datagram.patch',
                '0517-native-nlattr.patch',
                '0518-native-dim.patch',
                '0519-native-mac-pton.patch',
                '0520-native-ethernet.patch',
                '0521-native-netlink-policy.patch',
            ):
                apply_patch(name)
        if args.config in ('trinitas_defconfig','network_defconfig'):
            apply_patch('0522-native-activity.patch')
            configs = source/'arch/k3/configs'
            config = (configs/'boot_defconfig').read_text() + '\nCONFIG_K3_INITRAMFS=y\n'
            if args.config == 'network_defconfig':
                config += (configs/'network.fragment').read_text()
            (configs/args.config).write_text(config)
        for stage in (args.config,'prepare'):
            command=['make','-C',str(source),'O='+str(output),'ARCH=k3',
                     'CC='+str(ROOT/'tools/k3-linux-cc'),'LD='+str(ROOT/'tools/k3-linux-ld'),'-j2',stage]
            logfile=workdir/(stage+'.log')
            with logfile.open('w') as stream:
                try:result=subprocess.run(command,stdout=stream,stderr=subprocess.STDOUT,timeout=args.timeout,check=False);code=result.returncode
                except subprocess.TimeoutExpired:code=124
            report['stages'].append({'stage':stage,'command':command,'exit':code,'log':str(logfile)})
            (workdir/'report.json').write_text(json.dumps(report,indent=2)+'\n')
            print(stage+': exit '+str(code)+'; '+str(logfile),flush=True)
            if code:return code if code>0 else 1
        return 0
    except (OSError,ValueError,subprocess.SubprocessError) as error:
        report['error']=str(error);print('probe-native-prepare: '+str(error),file=sys.stderr);return 1
    finally:
        if created:
            (workdir/'report.json').write_text(json.dumps(report,indent=2)+'\n')


if __name__=='__main__':sys.exit(main())
