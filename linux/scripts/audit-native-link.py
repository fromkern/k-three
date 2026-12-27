#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Audit production Kbuild inputs without linking test providers into Linux."""
import argparse
from collections import defaultdict
import hashlib
import json
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(Path(__file__).resolve().parent))
from k3_boot_inputs import PROVIDER_STAGES
sys.path.insert(0, str(ROOT / 'tools'))
from k3ld import active_sets, kernel_layout, initial_stack, link, read_object

# Keep the scope explicit. This is a diagnostic link of the boot dependencies,
# independent of Kbuild's complete vmlinux target.
TARGETS = [
    'arch/k3/kernel/head.o', 'arch/k3/kernel/jiffies.o', 'arch/k3/kernel/entry.o',
    'arch/k3/kernel/process.o', 'arch/k3/kernel/switch.o', 'arch/k3/kernel/resume.o',
    'arch/k3/kernel/clone.o', 'arch/k3/kernel/user.o', 'arch/k3/kernel/stacktrace.o', 'arch/k3/kernel/sched.o',
    'arch/k3/kernel/setup.o', 'arch/k3/kernel/traps.o',
    'arch/k3/kernel/irq.o', 'arch/k3/kernel/signal.o',
    'arch/k3/kernel/time.o', 'arch/k3/kernel/sys_k3.o',
    'arch/k3/kernel/ptrace.o', 'arch/k3/kernel/machine.o',
    'init/main.o', 'init/calibrate.o', 'init/do_mounts.o', 'init/version.o', 'init/version-timestamp.o', 'init/init_task.o',
    # K3 builds the upstream yield operations and runqueue locks separately.
    'kernel/sched/wchan.o', 'mm/kmalloc_boot.o', 'mm/slub.o', 'mm/slab_large.o',
    'kernel/sched/cputime.o', 'kernel/sched/cpudeadline.o', 'lib/crypto/blake2s.o', 'lib/crypto/chacha-block-generic.o', 'kernel/sched/runtime.o','kernel/sched/rt_policy.o', 'kernel/sched/stop_task.o',
    'kernel/sched/clock.o', 'kernel/sched/idle.o',
    'kernel/sched/pelt.o', 'kernel/sched/features.o', 'kernel/sched/yield.o', 'kernel/sched/rq_lock.o',
    'kernel/sched/core.o', 'kernel/sched/fair.o',
    'kernel/sched/build_policy.o', 'kernel/sched/syscalls.o', 'kernel/sched/build_utility.o',
    'mm/init-mm.o', 'mm/maccess.o', 'mm/filemap.o', 'mm/swap.o', 'mm/truncate.o', 'mm/readahead.o', 'mm/fadvise.o', 'mm/oom_kill.o', 'kernel/resource.o', 'kernel/user.o', 'kernel/sysctl.o', 'kernel/capability.o', 'lib/errseq.o', 'kernel/nsproxy.o', 'kernel/nscommon.o', 'kernel/nstree.o', 'lib/rbtree.o', 'kernel/pid.o', 'kernel/cred.o',
    'mm/dmapool.o', 'kernel/dma/mapping.o', 'kernel/dma/direct.o',
    'arch/k3/lib/format.o', 'arch/k3/lib/simple.o', 'lib/timerqueue.o',
    'arch/k3/lib/iversion.o', 'lib/xarray.o', 'lib/maple_tree.o', 'lib/radix-tree.o', 'fs/seq_file.o', 'fs/dcache.o', 'fs/super.o', 'fs/inode.o', 'fs/stat.o', 'security/commoncap.o', 'fs/anon_inodes.o', 'fs/pipe.o', 'lib/iov_iter.o', 'fs/fs-writeback.o', 'fs/bad_inode.o', 'lib/argv_split.o', 'fs/fs_pin.o', 'fs/utimes.o', 'fs/stack.o', 'fs/sync.o', 'fs/splice.o', 'fs/xattr.o', 'fs/fsopen.o', 'fs/namespace.o', 'fs/pnode.o', 'fs/attr.o', 'fs/select.o', 'fs/readdir.o', 'fs/d_path.o', 'lib/idr.o', 'fs/file_attr.o', 'lib/plist.o', 'fs/fs_types.o', 'fs/fcntl.o', 'fs/ioctl.o', 'fs/libfs.o', 'fs/namei.o', 'fs/namei_access.o', 'lib/lockref.o', 'lib/hex_tables.o', 'lib/vsprintf.o', 'lib/hexdump.o', 'lib/seq_buf.o', 'lib/debug_locks.o', 'fs/filesystems.o', 'fs/fs_context.o', 'fs/fs_parser.o', 'fs/mnt_idmapping.o', 'fs/ramfs/inode.o', 'fs/ramfs/file-nommu.o', 'fs/nsfs.o', 'fs/pidfs.o', 'arch/k3/lib/clock_ratio.o', 'arch/k3/lib/time_read.o', 'kernel/time/timekeeping.o', 'kernel/time/ntp.o', 'kernel/time/clocksource.o', 'kernel/time/jiffies.o', 'kernel/time/tick-common.o', 'kernel/time/clockevents.o', 'kernel/time/timer.o', 'kernel/time/hrtimer.o',
    'kernel/time/time.o', 'kernel/time/timeconv.o', 'fs/char_dev.o', 'fs/init.o', 'fs/file.o', 'fs/exec.o', 'fs/read_write.o', 'kernel/fork.o', 'kernel/cpu.o', 'lib/parser.o', 'kernel/locking/mutex.o', 'kernel/locking/semaphore.o', 'kernel/locking/rwsem.o', 'mm/percpu.o', 'mm/mm_init.o', 'mm/memblock.o', 'kernel/kthread.o', 'mm/mmzone.o', 'mm/interval_tree.o', 'lib/kasprintf.o', 'mm/page_alloc.o', 'mm/page_frag_cache.o', 'mm/nommu.o', 'mm/vma_init.o', 'kernel/rcu/tiny.o', 'kernel/rcu/update.o', 'kernel/rcu/sync.o', 'kernel/rcu/srcutiny.o', 'kernel/locking/percpu-rwsem.o', 'mm/slab_common.o', 'mm/show_mem.o', 'kernel/power/qos.o', 'kernel/irq/handle.o', 'mm/list_lru.o', 'mm/workingset.o', 'mm/debug.o', 'mm/gup.o', 'kernel/irq/manage.o', 'kernel/irq/spurious.o', 'kernel/irq/resend.o', 'kernel/irq/devres.o', 'kernel/irq/kexec.o', 'fs/rw_scalar.o', 'fs/open.o', 'fs/open_flags.o', 'fs/file_table.o', 'fs/fs_struct.o', 'kernel/signal.o', 'kernel/ptrace.o', 'kernel/umh.o', 'kernel/workqueue.o',
    'kernel/ucount.o', 'lib/rcuref.o', 'kernel/async.o', 'kernel/smpboot.o', 'mm/vmstat.o', 'kernel/groups.o', 'mm/util.o', 'mm/shmem.o', 'mm/vmscan.o', 'mm/shrinker.o', 'kernel/reboot.o', 'kernel/notifier.o', 'kernel/ksysfs.o', 'kernel/sys_ni.o', 'kernel/params.o', 'kernel/task_work.o', 'kernel/extable.o', 'lib/extable.o', 'lib/bsearch.o', 'lib/sort.o', 'kernel/sys.o', 'lib/strncpy_from_user.o', 'lib/strnlen_user.o', 'kernel/regset.o', 'lib/flex_proportions.o', 'mm/page-writeback.o', 'mm/backing-dev.o', 'kernel/restart_syscall.o', 'kernel/exit.o', 'kernel/time/sleep_timeout.o', 'kernel/irq/dummychip.o',
    'kernel/irq/irqdesc.o', 'kernel/irq/chip.o', 'kernel/softirq.o',
    'kernel/printk/printk.o', 'kernel/printk/printk_ringbuffer.o', 'kernel/printk/nbcon.o',
    'kernel/panic.o', 'lib/sys_info.o', 'lib/is_single_threaded.o', 'lib/bust_spinlocks.o', 'lib/cmdline.o', 'lib/find_bit.o',
    'kernel/printk/printk_safe.o', 'lib/refcount.o', 'lib/dump_stack.o', 'lib/irq_regs.o', 'lib/ctype.o', 'lib/string.o', 'lib/string_helpers.o', 'kernel/up.o', 'kernel/irq_work.o', 'kernel/iomem.o', 'lib/ratelimit.o', 'mm/mempool.o',
    'lib/scatterlist.o',
    'fs/remap_range.o',
    'lib/uuid.o', 'lib/earlycpio.o', 'lib/base64.o',
    'lib/iomem_copy.o', 'lib/iomap_copy.o', 'lib/memweight.o', 'lib/clz_ctz.o',
    'fs/statfs.o', 'fs/kernel_read_file.o',
    'lib/math/gcd.o', 'lib/math/lcm.o', 'lib/math/div64.o',
    'drivers/base/property.o', 'drivers/base/swnode.o',
    'lib/bitmap-str.o',
    'drivers/base/cpu.o', 'drivers/base/cacheinfo.o', 'drivers/base/platform.o', 'lib/devres.o',
    'drivers/base/core.o', 'drivers/base/syscore.o', 'drivers/base/bus.o',
    'drivers/base/class.o', 'drivers/base/component.o', 'lib/klist.o',
    'drivers/base/devres.o', 'lib/usercopy.o', 'lib/kobject.o', 'lib/kobject_uevent.o',
    'drivers/base/driver.o', 'drivers/base/firmware.o', 'drivers/base/container.o', 'drivers/base/faux.o',
    'mm/folio-compat.o', 'kernel/time/timer_list.o', 'drivers/base/init.o', 'drivers/base/map.o', 'drivers/base/dd.o', 'drivers/char/random.o', 'arch/k3/lib/random_linux.o',
]


def selected_objects(out):
    targets = TARGETS.copy()
    config = set((out / '.config').read_text().splitlines())
    # Linux still implements clock_gettime and relative/absolute sleeps
    # in the reduced time provider when per-process timers are disabled.
    targets.append('kernel/time/posix-timers.o' if 'CONFIG_POSIX_TIMERS=y' in config
                   else 'kernel/time/posix-stubs.o')
    if 'CONFIG_K3_INITRAMFS=y' in config:
        targets.extend('arch/k3/kernel/' + name + '.o' for name in
                       ('console', 'binfmt', 'unpack', 'archive'))
    if 'CONFIG_MODULES=y' in config:
        targets.append('arch/k3/kernel/k3_ksyms.o')
    if 'CONFIG_BLK_DEV_INITRD=y' not in config:
        targets.append('init/noinitramfs.o')
    # Include primitives even if their earlier standalone probe failed.
    # Kbuild must refresh their headers and command lines before the audit.
    for _, directory, objects in PROVIDER_STAGES:
        for name in objects:
            target = directory + '/' + name
            if target not in targets:
                targets.append(target)
    return targets


def audit(work, build, large_image=False, jobs=1):
    out = work / 'out'
    report_path = work / 'kernel-report.json'
    if report_path.exists():
        report = json.loads(report_path.read_text())
    else:
        # A selected image needs a successful prepare. It need not run
        # the independent full vmlinux diagnostic first.
        report = json.loads((work / 'report.json').read_text())
        if not report['stages'] or report['stages'][-1]['stage'] != 'prepare' or any(
                stage['exit'] for stage in report['stages']):
            raise ValueError('incomplete Kbuild prepare')
    targets = selected_objects(out)
    for stage in report.get('kernel_objects', []):
        for item in stage['objects']:
            path = Path(item['path']).relative_to(out).as_posix()
            if path not in targets:
                raise ValueError('unexpected object in kernel report: '+path)
    # Use the same native toolchain and build rules as the real vmlinux job.
    if build:
        if 'upstream_targets' in report:
            job = next(s for s in report['upstream_targets'] if s['stage'] == 'vmlinux')
            if job['command'][-1] != 'vmlinux':
                raise ValueError('unexpected Kbuild target')
        else:
            job = report['stages'][-1]
        if Path(job['command'][2]).resolve() != work / 'source':
            raise ValueError('unexpected Kbuild directory or target')
        # Do not replay arbitrary command lines from a report.
        # Default to serial for reproducible failure logs.
        command = ['make', '-C', str(work/'source'), 'O='+str(out), 'ARCH=k3',
                   'CC='+str(ROOT/'tools/k3-linux-cc'), 'LD='+str(ROOT/'tools/k3-linux-ld'),
                   f'-j{jobs}', '-k', *targets]
        with (work/'boot-inputs.log').open('w') as log:
            status = subprocess.run(command, stdout=log, stderr=subprocess.STDOUT,
                                    timeout=300, check=False).returncode
    else:
        status = None
    digests = {}
    inputs = {}
    missing = []
    sections = defaultdict(int)
    exports = defaultdict(list)
    imports = defaultdict(list)
    for target in targets:
        path = out / target
        if not path.is_file():
            missing.append(target)
            continue
        with path.open('rb') as stream:
            digests[target] = hashlib.file_digest(stream, 'sha256').hexdigest()
        obj = read_object(path)
        inputs[target] = obj
        for section in obj.get('sections', []):
            sections[section['name']] += section['size']
        for symbol in obj['symbols']:
            if symbol['global']:
                exports[symbol['name']].append(target)
        if initial_stack(obj):
            for name in ('g_init_stack','g_init_thread_union','g___start_init_stack','g___end_init_stack'):
                exports[name].append(target)
        local = {s['name'] for s in obj['symbols']} | set(obj.get('weak', []))
        for name in sorted({r['symbol'] for r in obj['relocations'] if r['symbol']} - local):
            imports[name].append(target)
    kernel = kernel_layout(inputs.values())
    if kernel:
        exports['g__stext'].append('<linker>')
    for _, layout in active_sets(sections,kernel):
        for name in layout[1:]:
            if name is not None:
                exports[name].append('<linker>')
    unresolved = {key: values for key, values in imports.items() if key not in exports}
    conflicts = {key: strong for key, values in exports.items()
                 if len(strong := [t for t in values if key not in inputs.get(t, {}).get('weak', [])]) > 1}
    error = None
    footprint = {}
    try:
        _, _, layout = link(list(inputs.values()), 3**13, 'start', footprint=footprint, large_image=large_image)
    except ValueError as exc:
        error = str(exc)
        layout = None
    if 'contributions' in footprint:
        # Names follow the same input order used for relocation and pooling.
        rows = footprint.pop('contributions')
        if len(rows) != len(inputs):
            raise ValueError('incomplete input accounting')
        footprint['by_object'] = dict(zip(inputs, rows))
    summary = dict(scope='selected upstream boot dependencies', kbuild_exit=status,
                   objects=list(inputs), object_sha256=digests, missing_objects=missing, section_cells=sections,
                   unresolved=unresolved, duplicate_strong=conflicts, exports=exports,
                   link_error=error, layout=layout, pre_relocation_footprint=footprint)
    path = work / ('boot-link.json' if build else 'boot-link-inspect.json')
    path.write_text(json.dumps(summary, indent=2, sort_keys=True)+'\n')
    print(f'{len(inputs)} objects, {len(missing)} missing, {len(unresolved)} unresolved, '
          f'{len(conflicts)} conflicting symbols, link error {error!r}')
    return int(bool(status or missing or unresolved or conflicts or error))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--workdir', type=Path, required=True)
    parser.add_argument('--large-image', action='store_true', help='measure the enlarged final image for a 128 MiB VM')
    parser.add_argument('--build', action='store_true', help='request production objects through make -k')
    parser.add_argument('-j', '--jobs', type=int, default=1, help='Kbuild parallelism with --build')
    parser.add_argument('--list-targets', action='store_true',
                        help='print the complete ordered Kbuild object list without building')
    args = parser.parse_args()
    if args.jobs < 1:
        parser.error('expected positive Kbuild parallelism')
    if args.list_targets:
        if args.build:
            parser.error('--list-targets and --build are mutually exclusive')
        print(*selected_objects(args.workdir.resolve()/'out'), sep='\n')
        sys.exit(0)
    sys.exit(audit(args.workdir.resolve(), args.build, args.large_image, args.jobs))
