#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Build and execute native components via actual pinned upstream Kbuild rules.

This is an isolated Kbuild object recipe, not a configured kernel or vmlinux.
Upstream compiler_types.h gets one native selector branch; its declarations
and its compiler_attributes/context-analysis includes are actually compiled.
"""
from pathlib import Path
import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile

ROOT=Path(__file__).resolve().parents[1]
EXPECTED={'include/linux/compiler_types.h': '28bbd658a20cf4b72eb0759f2ff095a8cd317f719d8aa94c9298d6d0e2e77268', 'include/linux/compiler_attributes.h': '860f32920502426b1d840969071dfdabf09e3b9e083cfa8393422bc373fba6ad', 'include/linux/compiler-context-analysis.h': '148e1930ffcfe5c7b390dce3099cd064c757ea3e6e3a6041fbe43ec39e39dcdd', 'scripts/Makefile.build': 'ea0b43d9b8558a990d7f45ae7443fa437208a335e5ece957b6b241eb9e1e73e5', 'scripts/Makefile.lib': 'e5c03aa54c5d4fb594072da0bef8682ea962935f31cfe5edf17d2f92efac8f52', 'scripts/Makefile.compiler': '3de828ba8ace97964d3b6ceec8a98d570c6a1c5738d52344199a78add66e01be', 'scripts/Kbuild.include': '1953e3cb531ea8d93dfd0de7779e89dd4243f550e070d99356887e0121a70de9', 'scripts/basic/fixdep.c': '512a85c24ca2cdd44d1d652e071abc6650cf4776e21979e0a08b421178f59590', 'scripts/include/xalloc.h': 'c69a8c5116bd0aac41088990401ddcfaffc1b28fe7d649117b7452b8fb5af7fa', 'scripts/cc-version.sh': '2e7a69d846a36a3aa79db0e3d4910a38d1d1d4627bd69f7498b446b52069ca73'}
EXPECTED.update({'scripts/min-tool-version.sh': '6c71a37dccde47bc2e7ea27776f0a37128d0d3a9742235dd59ec55b918332f02', 'init/Kconfig': '00174d6e1b53b78c172eade5de31166a450bb730189927ae79c18f0d363af65e'})
EXPECTED.update({'scripts/as-version.sh': '431def986dc25a7228c54f0be86bb6e787bf0b0b85f361baa8fcba38320b779d', 'scripts/ld-version.sh': '2760ed371a6465b365a0a251a879c14d5de21451d6fe99c6090be69845c23c8a'})
EXPECTED.update({'scripts/mod/empty.c': '9a2fad63f50d07687241e8cecbfcce91deea91d9ae908410c363347731f5c6e1', 'scripts/mod/Makefile': 'fcc2e332ab0779d2cde0ea4a2236818c090d87e26a81c1d5ef79e42f914d1287', 'scripts/mod/mk_elfconfig.c': '60e4fc325ff1b035e614e42246a507383679154eea4cd8ec7902e9ff6a459359', 'scripts/mod/modpost.c': '669dc2916360744bf1c7bb8c478b6774e3e3e6084b993afe872876daf339927b', 'scripts/mod/modpost.h': '380a674864c5729ae81f802e486bc0c257137a78458fccd49443f7eddab3d2ce', 'scripts/mod/file2alias.c': 'a498965061e8c93156225412b047165561a81e776d7c7a06068c409761f3c3fe', 'scripts/mod/symsearch.c': 'f3a9410d9892b8fa7d96dd3c6a135168eb8dc65e5f83dcadd73a871e5347a190', 'scripts/mod/sumversion.c': '5d87b4a90d49573edd17f9d7dba4b0730f5cdbf7842a4fdbe13508c10cf9213d', 'scripts/mod/devicetable-offsets.c': '1280e082e21fa00490d9470398d8bdf17b675804fbf901113b35f13a5b5dfb46'})
EXPECTED['Makefile']='4a0497e1e4cc3facbfdbe6ab4696cad579a8678321e899668abe15c42c12af6f'
EXPECTED['include/linux/kbuild.h']='a54a367e1316f26d7db2ea6d80eaea9e380e2fe0398c50e36a84ffd4c2c49ac7'
EXPECTED.update({'include/linux/uuid.h': 'a7c5418fa73f15fc23a1c04a1580fbe48559a9394254c8b396ec2df6924e029e', 'include/linux/mod_devicetable.h': '557c5bf1c421783f41af9b5e0e1527505d7cc63a95a22de394aa5db381a443ad', 'include/linux/types.h': 'a03b3d471b24744121f708d536649d93beede2e7990864e7d2c452b3583ec9e2', 'include/uapi/linux/types.h': 'f22c5bf977c0bb939577ce7aaa3f69c74e2f5cfa4cd42ff6fb768ce119c9c6fd', 'include/uapi/linux/posix_types.h': 'bc68636a383418f235d3457e4b21cf27cefc7c7f3edea4c1f6706f1018db196f'})
EXPECTED.update({'include/linux/bitops.h': '227976be35dcb5dbd33ec602c9b5affbb678e1c8c0ce8465b1bc7dd5fcd32801', 'include/linux/log2.h': '7d9ebbffb69b781e5cb75fc768f44dfcf743bbcbafc0e7d12139c3d71e61bfb5', 'include/linux/atomic.h': '4d53d1ce680486a9b9bd97ad529c2382509827784e8afee4835c2bfffa1691ad', 'include/linux/page-flags.h': '1b9097d3f1a12d18c851b1d0b3ebd48934ef36be4e26708bb0a9cf3139601bae', 'include/linux/spinlock_types_up.h': '26eed04f00f6f6df75c31e9200791b48554ea8034393594e08e8b17a49673931'})
EXPECTED.update({'include/uapi/asm-generic/signal.h': '936247c76acb82e5c82c58c2cddfe45fcb71230465f6c137966a8a285a3dc04c', 'include/uapi/asm-generic/signal-defs.h': '6b3e6cb49936df8565f3adce214586d423cc9e5cba4af5ba29b90d3e1f9d9c31', 'include/linux/signal_types.h': 'cb4773aeeaf5521855e63b4449bc41a09d00f59650cf678868ac96755c2f5dba', 'include/uapi/linux/signal.h': '4744021d82b90e0dd5bbad5283c98361aad73510127d19c2bd4103c7d21234d8', 'include/linux/math.h': 'b5438e316556c1c62286f066117ffad8f0117f222a751ce4aa37d724123b740d', 'include/linux/minmax.h': 'b8238217810a9f69b0f44961fba61f346b6fd9d7037a4c083ee65afd5264a777'})
EXPECTED.update({'include/linux/preempt.h': '9cc25405f07889e8e221b98b4944e6038a791fb1ab4238bca272df75c2defb26', 'include/linux/mm_types_task.h': 'dbe5d4b227842a1c54f23ac3278adf0a30cc749237eb134a184ac4b3c312a615', 'include/linux/pfn.h': '3b9a212b275177f0cabbf6d33378c0a5eb2251b78755861f89c123edf59171c8', 'include/uapi/linux/const.h': '7c7e4ca1e5b509688d5cd246c23271c12824b43abc40ef5cbbda24c40d5ddfd9', 'include/vdso/align.h': '8e7ce9486c193d4a46395d4f14d56c01a0f9e06e95fd4d5bdd9b35a236d98ff8', 'include/linux/mm.h': '506351dfd7b61246fdc94794bd3ce7cf7fae0a723603cef4e7a51a464841c130', 'include/linux/io.h': 'f29a80797eefafbac9a9a63365d1fe1df01b78be1e23ef908f27425dda93dae5', 'include/linux/overflow.h': 'b802da0ae323a3e428e2e535fa65838c276a4eac256d0d7ef3b380c671933a2a', 'include/linux/limits.h': '0ed7dfdba324e0ce1fc732cd580338a2535727cc6a2103af9fbe027601092e33', 'include/vdso/limits.h': '653708a73389bd7a9ef4dd85acf45f19227ac60f2dc133d6285af29cff774544', 'include/uapi/linux/swab.h': 'ff86981a34dd0092b9ac98549e133f725eef9e6021e0ddf98759e7fe2575207a'})
EXPECTED.update({'include/uapi/linux/perf_event.h': '5777f85432702288a7d1fd5b429884eb712223c5830831b32cc9473b3bbc62ab', 'include/linux/perf_event.h': '013dabb0329e1093d7d9f4f401ffa6dcfeea095b826ecef42e4e0c835f986478', 'include/linux/page-flags-layout.h': '997aaa25c0560598d630936080a584e4db5f49b10e2f65a959ffab0a33d0fe42', 'include/linux/hash.h': '3619d01cd90fdaa882cccd85e1dfefe200de0578f7e2f5ccccb8cda9add4629c', 'include/linux/mmzone.h': '64c74dda7cc19924b97da2577f06fcf8feb238acfbf32c7063361334066037ad', 'include/linux/gfp.h': 'a6fe8c1754daf501a8408cea321557c96e068cbd1636e03cea3c62bc36113b43', 'include/linux/gfp_types.h': '679394be954668ab8e1d104df064495e4a1f1acf637884ea27d53f1f3c97f46b'})
EXPECTED['include/linux/find.h']='b8b91218c4f7b48ff780e3b1df65f2adc3193775798febea29a2b7c6d73fd000'
EXPECTED.update({'include/linux/bitmap.h': '69b7f73e5bf226cffb7f8621bd0549154f432edae996d2a366b984ca9a96a16b', 'lib/bitmap.c': 'c616e82207126892621e6285f1d29690b1da0c8f167cab3b9ec898b559942806'})
EXPECTED['include/linux/random.h']='0e21fe7e448d2c3497b3ae8d3ae902312ab71bb40123540ea7068ceb4ee3c6f9'
EXPECTED['include/linux/smp_types.h']='10b6d7896fc9aa4ac4e7d41e91a476b4e83aa492e88493866488c6646c9fefcc'
EXPECTED['drivers/char/random.c']='891e174cb149eadf26f42453b1fefeb943a2146b18655cca738fbe4de3ed202f'
EXPECTED['include/linux/sched.h']='80e8375a72e3763d6b69c383206dd0779121917d72ca9f27c767a3912bf874c9'
EXPECTED['include/linux/prandom.h']='5d5a73c9be7356957341e5908c54f30510db8d29a41fffff2f1d4a69845e8b6c'
EXPECTED['include/uapi/linux/types.h']='f22c5bf977c0bb939577ce7aaa3f69c74e2f5cfa4cd42ff6fb768ce119c9c6fd'
EXPECTED['include/linux/rcupdate.h']='3162164dd021f8f3880de7c188cb5cde34908b1fcfeaebe9554b91b2622849a5'
EXPECTED['include/linux/sched/jobctl.h']='a75580ee0688850fdccdb862f4996e4b355b406d77a63803a34a036d0bea41c6'
EXPECTED['include/linux/sched/mm.h']='d6146e280957c672e4168c8f332967c75a9f1890b9d4fcc505715f0218f8d4ae'
EXPECTED['include/linux/sched/signal.h']='3487251ee8ce14006690d6736d9e99b12ef904011a3d3ac4ea961ade416d8346'
HARNESS='''#include <uapi/linux/perf_event.h>
#include <linux/mod_devicetable.h>
#include <k3/math.h>
#include <k3/page.h>
#include <k3/bitmap.h>
int main(void){
 if(sizeof(struct perf_event_attr)!=176 || sizeof(struct perf_event_query_bpf)!=8 || sizeof(struct perf_branch_entry)!=24 || sizeof(union perf_mem_data_src)!=8 || sizeof(union perf_sample_weight)!=8)return -17;
 if(__builtin_offsetof(struct perf_event_attr,k3_flags)!=40 || PERF_SAMPLE_TIME!=4 || PERF_SAMPLE_WEIGHT_TYPE!=16793600UL || PERF_EVENT_IOC_PERIOD!=1074275332UL)return -18;
 struct pci_device_id pci;
 pci.vendor.octets[0]=255;pci.driver_data=7625597484986UL;
 if(sizeof(pci)!=29 || pci.vendor.octets[0]!=255 || pci.driver_data!=7625597484986UL)return -12;
 struct usb_device_id usb;usb.idVendor.octets[1]=171;usb.bDeviceClass.octets[0]=42;
 if(sizeof(usb)!=18 || usb.idVendor.octets[1]!=171 || usb.bDeviceClass.octets[0]!=42)return -13;
 struct dmi_strmatch match;match.slot=127;match.exact_match=42;
 if(sizeof(match)!=81 || match.slot!=127 || match.exact_match!=1)return -14;
 struct input_device_id input;input.evbit[0]=0;input.evbit[1]=0;int state=0;
 if(sizeof(input)!=56 || !k3t_map_set((int *)input.evbit,54,31,1) || !k3t_map_get((int *)input.evbit,54,31,&state) || state!=1 || k3t_map_count((int *)input.evbit,54,1)!=1)return -15;
 phys_addr_t physical=7625597484986UL;dma_addr_t dma=4294967296UL;
 if(sizeof(physical)!=1 || sizeof(dma)!=1 || sizeof(fd_set)!=38 || physical!=7625597484986UL || dma!=4294967296UL)return -16;
 struct ftrace_branch_data trace;
 trace.correct=20;trace.incorrect=22;
 if(sizeof(trace)!=5 || trace.miss+trace.hit!=42)return -10;
 if(__builtin_offsetof(struct ftrace_likely_data,constant)!=5)return -11;
 if(k3t_gcd(7625597484986UL,7625597484985UL)!=1UL)return -1;
 k3_addr result=0;
 if(!k3t_addr_add(3812798742493,1,&result) || result!=-3812798742493)return -2;
 int map[2]={0,0};
 if(!k3t_map_set(map,54,0,1) || !k3t_map_set(map,54,53,-1))return -3;
 if(k3t_map_count(map,54,0)!=52 || k3t_map_find_next_zero(map,54,0)!=1)return -4;
 return 42;
}
'''

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--upstream',type=Path,required=True)
    parser.add_argument('--output',type=Path,default=ROOT/'build/native-kbuild')
    args=parser.parse_args()
    try:
        upstream=args.upstream.resolve()
        for name,digest in EXPECTED.items():
            if hashlib.sha256((upstream/name).read_bytes()).hexdigest()!=digest:
                raise ValueError('pinned upstream source mismatch: '+name)
        args.output.mkdir(parents=True,exist_ok=True)
        commands=[]
        def run(command,cwd=None,name=None):
            result=subprocess.run(list(map(str,command)),cwd=cwd,capture_output=True,text=True,timeout=180,check=False)
            commands.append({'command':list(map(str,command)),'exit':result.returncode})
            if name:(args.output/(name+'.log')).write_text(result.stdout+result.stderr)
            if result.returncode:raise ValueError(str(command)+'\n'+result.stdout+'\n'+result.stderr)
            return result
        driver=ROOT/'tools/k3-linux-cc'
        asm=os.environ.get('K3ASM',str(ROOT/'build/k3asm'))
        vm=os.environ.get('K3VM',str(ROOT/'build/k3vm'))
        patch=ROOT/'linux/native/patches/0002-native-compiler-selector.patch'
        version_patch=ROOT/'linux/native/patches/0003-native-compiler-version.patch'
        abi_patch=ROOT/'linux/native/patches/0004-native-character-abi.patch'
        uuid_patch=ROOT/'linux/native/patches/0005-uuid-type-dependencies.patch'
        types_patch=ROOT/'linux/native/patches/0006-native-kernel-types.patch'
        device_patch=ROOT/'linux/native/patches/0007-native-device-layout.patch'
        modpost_patch=ROOT/'linux/native/patches/0008-modpost-transport-contract.patch'
        bitops_patch=ROOT/'linux/native/patches/0009-native-bitops-selection.patch'
        bounds_patch=ROOT/'linux/native/patches/0010-bounds-enum-dependencies.patch'
        native_deps_patch=ROOT/'linux/native/patches/0011-native-signal-math-dependencies.patch'
        geometry_patches=[ROOT/'linux/native/patches'/name for name in ['0001-native-gcd.patch','0012-native-page-irq-geometry.patch','0013-native-align-pfn.patch','0014-native-size-limits.patch','0015-native-swab-boundary.patch','0016-native-perf-wire-fields.patch','0017-native-allocation-metadata.patch','0018-native-bitmap-scans.patch','0019-native-bitmap-operations.patch','0020-native-random-interface.patch','0021-native-call-irq-flags.patch','0022-native-task-flags.patch','0023-native-prandom-boundary.patch','0024-native-record-alignment-rcu.patch','0025-native-job-control-storage.patch','0026-native-task-flag-scopes.patch','0027-native-maple-flag-metadata.patch','0028-native-fork-kthread-flags.patch','0029-native-wide-arithmetic-selection.patch','0030-native-time.patch','0031-native-printk-geometry.patch','0032-native-thread-reads.patch','0033-native-sched-cputime.patch','0034-native-error-identities.patch','0035-native-guard-errors.patch','0036-native-hex-octets.patch','0037-native-kstrtox.patch','0038-native-scale.patch','0039-native-nodemask-dependencies.patch','0040-native-random-bit.patch','0041-native-cpumask.patch','0042-native-preempt-model.patch','0043-native-rseq-dependency.patch','0044-native-trace-dependencies.patch','0045-native-scheduler-layout.patch','0046-native-reschedule.patch','0047-native-deadline.patch','0048-native-maple-init.patch','0049-native-timex.patch','0050-native-jiffies.patch','0051-native-timekeeping.patch','0052-native-untraced-reschedule.patch','0053-native-page-batches.patch','0054-native-mm-inherit.patch','0055-srcu-index.patch','0056-native-mm-counters.patch','0057-native-folio-layout.patch','0058-native-mm-atomics.patch','0059-native-seqcount.patch','0060-native-notifier.patch','0061-native-tiny-srcu.patch','0062-native-signal-sets.patch','0063-native-rq-layout.patch','0064-native-capability.patch','0065-native-netns-dependencies.patch','0066-native-preempt-guards.patch','0067-native-vtime-flags.patch','0068-native-xarray-entries.patch','0069-native-folio-unlock.patch','0070-native-boot-deps.patch','0071-native-console.patch','0072-native-kdev.patch','0073-native-workqueue.patch','0074-native-unmasked-addresses.patch','0075-native-ida-limits.patch','0076-native-rate-clock.patch','0077-native-radix-iterator.patch','0078-native-uevent-sequence.patch','0079-native-debug.patch','0080-native-printk-range.patch','0081-native-rootfs.patch','0082-native-mount.patch','0083-native-namespace.patch','0084-native-ring.patch','0085-native-clone-args.patch','0086-native-hrtimer.patch','0087-native-vma.patch','0088-native-sections.patch','0089-native-signal-time.patch','0090-native-ioport.patch','0091-native-ioprio.patch','0092-native-slab.patch','0093-native-wakeup.patch','0094-native-qtree.patch','0095-native-kernfs.patch','0096-native-cell-search.patch','0097-native-inode-time.patch','0098-native-mode.patch','0099-native-fmode.patch','0100-native-file-ref.patch','0101-native-fd.patch','0102-native-inode-block.patch','0103-native-file-offsets.patch','0104-native-exec.patch','0105-native-nommu.patch','0106-native-epoll.patch','0107-native-inet.patch','0108-native-seq.patch','0109-native-init-task.patch','0110-native-security.patch','0111-native-head.patch','0112-native-syscall-trace.patch','0113-native-memblock-pfn.patch','0114-native-highmem.patch','0115-native-init-acpi.patch','0116-native-sched-clock.patch','0117-native-printk-tty.patch','0118-native-init-tracing.patch','0119-native-security-net.patch','0120-native-init-mm.patch','0121-native-bvec.patch','0122-native-context-switches.patch','0123-native-builtin-boot.patch','0124-native-pagemap.patch','0125-native-log-header.patch','0126-native-irqd.patch','0127-native-clocksource.patch','0128-native-sched-deps.patch','0129-native-devkmsg.patch','0130-native-dummychip.patch','0131-native-stats.patch','0132-native-rq-clock.patch','0133-native-irq-deps.patch','0134-native-log-migration.patch','0135-native-boot-task-flags.patch','0136-native-root-cgroup.patch','0137-native-scoped-guard.patch','0138-native-memcg-id.patch','0139-native-sched-probes.patch','0140-native-rmap.patch','0141-native-builtin-params.patch','0142-native-log-time.patch','0143-native-sched-runtime.patch','0144-native-printk-store.patch','0145-native-boot-config.patch','0146-native-console-seq.patch','0147-native-nbcon-owner.patch','0148-native-boot-net-perf.patch','0149-native-printk-workers.patch','0150-native-worker-flags.patch','0151-native-builtin-main.patch','0152-native-rq-avg.patch','0153-native-sched-rng.patch','0154-native-rq-clock-flags.patch','0155-native-entropy-block.patch','0156-native-initcall-time.patch','0157-native-param-level.patch','0158-native-util-marker.patch','0159-native-sched-workers.patch','0160-native-ramfs-deps.patch','0161-native-ratelimit-string.patch','0162-native-version-notes.patch','0163-native-mman.patch','0164-native-nommu-pmd.patch','0165-native-vma-recency.patch','0166-native-page-consumers.patch','0167-native-softirq-flags.patch','0168-native-fs-refs.patch','0169-native-disabled-deps.patch','0170-native-pid-marker.patch','0171-native-boot-events.patch','0172-native-tty-config.patch','0173-native-optional-services.patch','0174-native-bpf-events.patch','0175-native-sg-links.patch','0176-native-sg-callbacks.patch','0177-native-nommu-folio.patch','0178-native-page-siblings.patch','0179-native-nommu-walk.patch','0180-native-irq-owner.patch','0181-native-pidfd-lifetime.patch','0182-native-mempool.patch','0183-native-cache-alloc.patch','0184-native-mempool-deps.patch','0185-native-cache-interfaces.patch','0186-native-percpu-scalar.patch','0187-native-builtin-strings.patch','0188-native-irq-regs.patch','0189-native-cell-compare.patch','0190-native-char-classes.patch','0191-native-credential-flags.patch','0192-native-security-context-length.patch','0193-native-restart-block.patch','0194-native-jobctl.patch','0195-native-signal-selectors.patch','0196-native-siginfo-sentinels.patch','0197-native-signal-diagnostics.patch','0198-native-sigchld.patch','0199-native-exec-generation.patch','0200-native-signal-lifetimes.patch','0201-native-hrtimeout.patch','0202-native-sleep-range.patch','0203-native-altstack.patch','0204-native-fork-selectors.patch','0205-native-clone-args.patch','0206-native-unshare-selectors.patch','0207-native-fork-dependencies.patch','0208-native-fork-builtin.patch','0209-native-fork-rss.patch','0210-native-nsproxy.patch','0211-native-ns-type.patch','0212-native-ns-cookie-init.patch','0213-native-nstree.patch','0214-native-rbtree.patch','0215-native-fdtable.patch','0216-native-fmode-release.patch','0217-native-block-operation.patch','0218-native-filemap-alignment.patch','0219-native-writeback-counters.patch','0220-native-cache-ranges.patch','0221-native-errseq.patch','0222-native-folio-read-range.patch','0223-native-read-batches.patch','0224-native-filemap-read.patch','0225-native-cache-io.patch','0226-native-filemap-seek.patch','0227-native-buffer-count.patch','0228-native-wait-flags.patch','0229-native-folio-order.patch','0230-native-wait-selectors.patch','0231-native-exit-dependencies.patch','0232-native-exit.patch','0233-native-vfs-notification-types.patch','0234-native-scalar-io.patch','0235-native-file-lifetime.patch','0236-native-pid-queries.patch','0237-native-mutex-owner.patch','0238-native-mm-release.patch','0239-native-thread-budget.patch','0240-native-fork-flags.patch','0241-native-parser.patch','0242-native-cpu-init.patch','0243-native-fadvise.patch','0244-native-resource-tree.patch','0245-native-oom-accounting.patch','0246-native-identity.patch','0247-native-capability.patch','0248-native-sched-capacity.patch','0249-native-sched-features.patch','0250-native-maccess.patch','0251-native-block-geometry.patch','0252-native-folio-compat.patch','0253-native-ptrace-selectors.patch','0254-native-ptrace-core.patch','0255-native-umh.patch','0256-native-writeback.patch','0257-native-readahead.patch','0258-native-user-string.patch','0259-native-process-control.patch','0260-native-swap-lru.patch','0261-native-printk-refcount.patch','0262-native-truncate.patch','0263-native-workqueue-core.patch','0264-native-exception-search.patch','0265-native-kernel-params.patch','0266-native-cond-syscall.patch','0267-native-notifiers-kernel-attributes.patch','0268-native-reboot-shrinker.patch','0269-native-vmscan.patch','0270-native-async-tiny-shmem.patch','0271-native-open-flags.patch','0272-native-ucount-rcuref.patch','0273-native-user-length-regset.patch','0274-native-mm-util.patch','0275-native-builtin-groups-vmstat.patch','0276-native-scheduler-yield.patch','0277-native-pelt.patch','0278-native-scheduler-accounting.patch','0279-native-runqueue-clock.patch','0280-native-wchan.patch','0281-native-slab-large.patch','0282-native-scheduler-classes.patch','0283-native-kmalloc-caches.patch','0284-native-eevdf.patch','0285-native-fair-placement.patch','0286-native-static-keys-semaphores.patch','0287-native-slub-transactions.patch','0288-native-scheduler-utility.patch','0289-native-blake2s.patch','0290-native-deadline-params.patch','0291-native-tick-accounting.patch','0292-native-deadline-accounting.patch','0293-native-sched-attributes.patch','0294-native-irq-pool.patch','0295-native-random-event-uapi.patch','0296-native-crng-chacha.patch','0297-native-rwsem.patch','0298-native-percpu.patch','0299-native-mm-init.patch','0300-native-percpu-locks-slab-common.patch','0301-native-memory-report-qos.patch','0302-native-irq-workingset.patch','0303-native-page-types-diagnostics.patch','0304-native-threaded-irq-gup.patch','0305-native-memblock-cursors.patch','0306-native-irq-detection-resend.patch','0307-native-nommu-vmas.patch','0308-native-rcu-grace-periods.patch','0309-native-initcall-ids.patch','0310-native-page-allocator.patch','0311-native-rwx-config.patch','0312-native-page-fragments.patch','0313-native-kernel-format-allocation.patch','0314-native-delay-calibration.patch','0315-native-exec.patch','0316-native-dma.patch','0317-native-string-helpers-up.patch','0318-native-vfs-offsets.patch','0319-native-clock-and-chardev.patch','0320-native-init-vfs.patch','0321-native-driver-model.patch','0322-native-device-resources.patch','0323-native-usercopy.patch','0324-native-irq-work.patch','0325-native-iomem.patch','0326-native-super.patch','0327-native-wheel.patch','0328-native-hrtimer.patch','0329-native-printf-core.patch','0330-native-timerqueue.patch','0331-native-simple-numbers.patch','0332-native-dcache.patch','0333-native-iversion.patch','0334-native-maple-links.patch','0335-native-radix-links.patch','0336-native-seq-positions.patch','0337-native-periodic-clockevents.patch','0338-native-jiffies-clock.patch','0339-native-clocksource.patch','0340-native-time-read.patch','0341-native-time-snapshots.patch','0342-native-time-writer.patch','0343-native-time-latch.patch','0344-native-time-correlation.patch','0345-native-time-init.patch','0346-native-time-advance.patch','0347-native-ntp.patch','0348-native-nsfs.patch','0349-native-pidfs.patch','0350-native-timer-list.patch','0351-native-inode.patch','0352-native-mount-flags.patch','0353-native-ramfs.patch','0354-native-timeconv.patch','0355-native-fs-context.patch','0356-native-namei-access.patch','0357-native-timecounter.patch','0358-native-driver-probe.patch','0359-native-alarmtimer.patch','0360-native-debug-keys.patch','0361-native-pipes.patch','0362-native-statx.patch','0363-native-basic-clocks.patch','0364-native-init-stat.patch','0365-native-commoncap.patch','0366-native-path-walk.patch','0367-native-format.patch','0368-native-scan.patch','0369-native-libfs.patch','0370-native-inode-operation-flags.patch','0371-native-file-types.patch','0372-native-fcntl.patch','0373-native-ioctl.patch','0374-native-d-path.patch','0375-native-idr.patch','0376-native-file-attr.patch','0377-native-readdir.patch','0378-native-writeback.patch','0379-native-iov-iter.patch','0380-native-select.patch','0381-native-setattr.patch','0382-native-static-exports.patch','0383-native-device-links.patch','0384-native-inode-timestamps.patch','0385-native-mount-propagation.patch','0386-native-configured-providers.patch','0387-native-xattr.patch','0388-native-xarray.patch','0389-native-splice.patch','0390-native-panic-diagnostics.patch','0391-native-sync.patch','0392-native-writeback-proportions.patch','0393-native-rlimit-provider.patch','0394-native-mount-ids.patch','0395-native-hex-seq.patch','0396-native-namespace.patch','0397-native-scatterlist.patch','0398-native-remap-range.patch','0399-native-uuid.patch','0400-native-fwnode.patch','0401-native-bitmap-str.patch','0402-native-platform-devices.patch','0403-native-extended-format.patch','0404-native-boot-memory.patch','0405-native-libmath.patch','0406-native-fs-sizes.patch','0407-native-archive-codecs.patch','0408-native-bulk-mmio.patch','0409-native-percpu-slots.patch','0410-native-zero-counts.patch','0411-native-clockevent.patch','0412-native-radix-node-identity.patch','0413-native-compound-page-link.patch','0414-native-objpool-sequences.patch','0415-native-kprobe-flags.patch','0416-native-xarray-conflict.patch','0417-native-system-queries.patch','0418-native-directory-syscalls.patch','0419-native-hwprobe.patch','0420-native-file-syscalls.patch','0421-native-vfs-error-pointers.patch','0422-native-list-sort-windows-pio-prandom.patch','0423-native-fifo-and-memory-devices.patch','0424-native-radix-and-fixed-point.patch','0425-native-wide-atomics-rhashtable.patch','0426-native-buildid-siphash.patch','0427-native-kernel-link-lifetimes.patch','0428-native-vmlinux-elf-contract.patch','0429-native-device-attribute-permissions.patch','0430-native-process-syscalls.patch','0431-native-uart-jobs.patch','0432-native-dup.patch']]
        with tempfile.TemporaryDirectory(prefix='k3-kbuild-') as directory:
            scratch=Path(directory);source=scratch/'source';source.mkdir()
            shutil.copytree(upstream/'include',source/'include')
            shutil.copytree(upstream/'scripts',source/'scripts',symlinks=True)
            shutil.copytree(upstream/'fs/ramfs',source/'fs/ramfs')
            (source/'fs/proc').mkdir(parents=True)
            shutil.copyfile(upstream/'fs/proc/base.c',source/'fs/proc/base.c')
            shutil.copyfile(upstream/'fs/proc/stat.c',source/'fs/proc/stat.c')
            shutil.copyfile(upstream/'fs/inode.c',source/'fs/inode.c')
            shutil.copyfile(upstream/'fs/libfs.c',source/'fs/libfs.c')
            for name in ('Makefile','read_write.c'):shutil.copyfile(upstream/'fs'/name,source/'fs'/name)
            shutil.copyfile(upstream/'fs/eventpoll.c',source/'fs/eventpoll.c')
            shutil.copyfile(upstream/'fs/seq_file.c',source/'fs/seq_file.c')
            for name in ['kernel_read_file.c','statfs.c','remap_range.c','fcntl.c','sync.c','splice.c','d_path.c','file_attr.c','readdir.c','fs-writeback.c','select.c','attr.c','bad_inode.c','utimes.c','stack.c','pnode.c','pnode.h','xattr.c','ioctl.c','fs_types.c','stat.c','anon_inodes.c','pipe.c','namei.c','filesystems.c','fs_context.c','fsopen.c','fs_parser.c','mnt_idmapping.c','dcache.c','mount.h','super.c','fhandle.c','nsfs.c','pidfs.c','namespace.c','init.c','char_dev.c','file.c','open.c','file_table.c','fs_struct.c','exec.c','internal.h']:shutil.copyfile(upstream/'fs'/name,source/'fs'/name)
            shutil.copyfile(upstream/'fs/signalfd.c',source/'fs/signalfd.c')
            (source/'security').mkdir()
            shutil.copyfile(upstream/'security/commoncap.c',source/'security/commoncap.c')
            (source/'mm').mkdir()
            for name in ['Makefile','dmapool.c','page_frag_cache.c','page_alloc.c','nommu.c','debug.c','gup.c','list_lru.c','workingset.c','show_mem.c','percpu.c','percpu-km.c','mm_init.c','slub.c','vma.h','shmem.c','vmscan.c','truncate.c','readahead.c','backing-dev.c','folio-compat.c','page-writeback.c','maccess.c','oom_kill.c','fadvise.c','filemap.c','shrinker.c','mempool.c','slab_common.c','util.c','vmstat.c','mmu_gather.c','swap.c','memblock.c','init-mm.c','swap_state.c','internal.h','slab.h']:shutil.copyfile(upstream/'mm'/name,source/'mm'/name)
            (source/'lib').mkdir()
            (source/'lib/math').mkdir()
            shutil.copyfile(upstream/'lib/math/gcd.c',source/'lib/math/gcd.c')
            (source/'lib/crypto').mkdir()
            shutil.copyfile(upstream/'lib/crypto/blake2s.c',source/'lib/crypto/blake2s.c')
            shutil.copyfile(upstream/'lib/crypto/chacha-block-generic.c',source/'lib/crypto/chacha-block-generic.c')
            for name in ['Makefile','devres.c','uuid.c','bitmap-str.c','flex_proportions.c','is_single_threaded.c','bust_spinlocks.c','sys_info.c','xarray.c','klist.c','iov_iter.c','idr.c','hexdump.c','seq_buf.c','debug_locks.c','lockref.c','timerqueue.c','usercopy.c','kobject.c','string_helpers.c','kasprintf.c','bsearch.c','sort.c','rcuref.c','strnlen_user.c','refcount.c','dump_stack.c','strncpy_from_user.c','parser.c','errseq.c','rbtree.c','string.c','irq_regs.c','ctype.c','scatterlist.c','cmdline.c','percpu-refcount.c','kobject_uevent.c','radix-tree.c','ratelimit.c','bitmap.c','maple_tree.c','kstrtox.c','math/Makefile','math/div64.c','objpool.c','clz_ctz.c','memweight.c','iomem_copy.c','iomap_copy.c','earlycpio.c','base64.c','vsprintf.c','find_bit.c']:shutil.copyfile(upstream/'lib'/name,source/'lib'/name)
            (source/'kernel/sched').mkdir(parents=True)
            shutil.copytree(upstream/'kernel/dma',source/'kernel/dma',symlinks=True)
            shutil.copytree(upstream/'kernel/locking',source/'kernel/locking',symlinks=True)
            shutil.copytree(upstream/'kernel/power',source/'kernel/power',symlinks=True)
            shutil.copytree(upstream/'kernel/rcu',source/'kernel/rcu',symlinks=True)
            (source/'kernel/time').mkdir()
            for name in ['posix-stubs.c','alarmtimer.c','timecounter.c','timeconv.c','timer_list.c','ntp.c','timekeeping.h','ntp_internal.h','timekeeping_internal.h','clocksource.c','jiffies.c','tick-common.c','clockevents.c','tick-internal.h','timer.c','sleep_timeout.c','hrtimer.c','posix-timers.c','time.c','sched_clock.c','timekeeping.c']:shutil.copyfile(upstream/'kernel/time'/name,source/'kernel/time'/name)
            shutil.copytree(upstream/'kernel/printk',source/'kernel/printk',symlinks=True)
            shutil.copytree(upstream/'kernel/irq',source/'kernel/irq',symlinks=True)
            for name in ['Makefile','iomem.c','irq_work.c','up.c','nsproxy.c','nscommon.c','nstree.c','params.c','panic.c','softirq.c','pid.c','sys.c','cred.c','sched/Makefile','sched/syscalls.c','sched/deadline.c','sched/topology.c','sched/loadavg.c','sched/cpudeadline.h','sched/cpudeadline.c','sched/rt.c','sched/sched-pelt.h','sched/pelt.c','sched/build_policy.c','sched/debug.c','sched/stats.h','sched/ext.h','sched/wait.c','sched/fair.c','sched/pelt.h','fork.c','exit.c','kthread.c','cpu.c','resource.c','sysctl.c','user.c','capability.c','signal.c','ptrace.c','umh.c','ksysfs.c','groups.c','regset.c','ucount.c','async.c','smpboot.c','reboot.c','notifier.c','range.c','task_work.c','extable.c','workqueue_internal.h','workqueue.c','sched/sched.h','sched/core.c','sched/idle.c','sched/build_utility.c','sched/clock.c','sched/cputime.c']:shutil.copyfile(upstream/'kernel'/name,source/'kernel'/name)
            shutil.copy2(upstream/'Makefile',source/'Makefile')
            (source/'init').mkdir()
            for name in ['calibrate.c','noinitramfs.c','Kconfig','init_task.c','main.c','version.c','do_mounts.c','do_mounts.h']:shutil.copyfile(upstream/'init'/name,source/'init'/name)
            shutil.copytree(ROOT/'linux/arch/k3/include',source/'arch/k3/include')
            shutil.copyfile(ROOT/'linux/arch/k3/Kconfig',source/'arch/k3/Kconfig')
            (source/'arch/k3/kernel').mkdir()
            for path in ('arch/k3/Makefile', 'arch/k3/kernel/vmlinux.lds.S', 'arch/k3/kernel/irq.c'):
                shutil.copyfile(ROOT/'linux'/path, source/path)
            shutil.copyfile(ROOT/'linux/arch/k3/kernel/time.c',source/'arch/k3/kernel/time.c')
            shutil.copyfile(ROOT/'linux/arch/k3/kernel/sys_k3.c',source/'arch/k3/kernel/sys_k3.c')
            shutil.copytree(ROOT/'linux/native/include',scratch/'native/include')
            (source/'drivers/base').mkdir(parents=True)
            for name in ['cpu.c','property.c','swnode.c','cacheinfo.c','platform.c','core.c','dd.c','base.h','map.c','devres.c']:
                shutil.copyfile(upstream/'drivers/base'/name,source/'drivers/base'/name)
            (source/'drivers/char').mkdir(parents=True)
            sources_0422 = ('drivers/base/topology.c', 'lib/logic_pio.c', 'lib/list_sort.c', 'lib/win_minmax.c', 'lib/random32.c')
            for relative in sources_0422:
                shutil.copyfile(upstream/relative,source/relative)
            sources_0423 = ('lib/kfifo.c', 'drivers/char/mem.c')
            for relative in sources_0423:
                shutil.copyfile(upstream/relative,source/relative)
            sources_0424 = ('lib/generic-radix-tree.c', 'lib/math/reciprocal_div.c', 'lib/math/int_log.c')
            for relative in sources_0424:
                shutil.copyfile(upstream/relative,source/relative)
            sources_0425 = ('lib/atomic64.c', 'lib/rhashtable.c')
            for relative in sources_0425:
                shutil.copyfile(upstream/relative,source/relative)
            sources_0426 = ('lib/buildid.c', 'lib/siphash.c')
            for relative in sources_0426:
                shutil.copyfile(upstream/relative,source/relative)
            shutil.copyfile(upstream/'drivers/char/random.c',source/'drivers/char/random.c')
            original=(source/'include/linux/compiler_types.h').read_bytes()
            run(['git','apply','--check',patch],cwd=source)
            run(['git','apply','--whitespace=error',patch],cwd=source)
            run(['git','apply','--check',version_patch],cwd=source)
            run(['git','apply','--whitespace=error',version_patch],cwd=source)
            run(['git','apply','--check',abi_patch],cwd=source)
            run(['git','apply','--whitespace=error',abi_patch],cwd=source)
            run(['git','apply','--check',uuid_patch],cwd=source)
            run(['git','apply','--whitespace=error',uuid_patch],cwd=source)
            run(['git','apply','--check',types_patch],cwd=source)
            run(['git','apply','--whitespace=error',types_patch],cwd=source)
            run(['git','apply','--check',device_patch],cwd=source)
            run(['git','apply','--whitespace=error',device_patch],cwd=source)
            run(['git','apply','--check',modpost_patch],cwd=source)
            run(['git','apply','--whitespace=error',modpost_patch],cwd=source)
            for patch_extra in (bitops_patch,bounds_patch,native_deps_patch,*geometry_patches):
                run(['git','apply','--check',patch_extra],cwd=source)
                run(['git','apply','--whitespace=error',patch_extra],cwd=source)
            component=scratch/'component';component.mkdir()
            names=['gcd','page','bitmap','harness']
            for name in names[:-1]:
                shutil.copyfile(ROOT/('linux/native/lib/'+name+'.c'),component/(name+'.c'))
            (component/'harness.c').write_text(HARNESS)
            (component/'Makefile').write_text('obj-y := '+' '.join(name+'.o' for name in names)+'\n'+
                'targets += native-offsets.s native-offsets.h\n'+
                '$(obj)/native-offsets.h: $(obj)/native-offsets.s FORCE\n'+
                '\t$(call filechk,offsets,__K3_NATIVE_OFFSETS_H__)\n')
            shutil.copyfile(ROOT/'tests/fixtures/native_offsets.c',component/'native-offsets.c')
            (scratch/'scripts/basic').mkdir(parents=True)
            # fixdep is an actual upstream host tool, never target guest code.
            run([os.environ.get('HOSTCC','cc'),'-std=gnu11','-O2','-I'+str(upstream/'scripts/include'),
                 upstream/'scripts/basic/fixdep.c','-o',scratch/'scripts/basic/fixdep'],name='host-fixdep')
            command=['make','-f',source/'scripts/Makefile.build','srctree='+str(source),
                'srcroot=.','objtree=.','obj=component','CC='+str(driver),'CONFIG_SHELL=/bin/sh',
                'KBUILD_CFLAGS=-O0 -ffreestanding -fno-builtin','KBUILD_CPPFLAGS=-D__KERNEL__',
                'LINUXINCLUDE=-I'+str(source/'include')+' -I'+str(source/'arch/k3/include')+
                ' -I'+str(scratch/'native/include')+' -I'+str(source/'include/uapi')+' -I'+str(source/'arch/k3/include/uapi'),*('component/'+name+'.o' for name in names),'V=1']
            run(command,cwd=scratch,name='build')
            objects=[component/(name+'.o') for name in names]
            for obj in objects:
                if json.loads(obj.read_text())['format']!='K3O':raise ValueError('not a native K3O object')
                saved=(component/('.'+obj.name+'.cmd')).read_text()
                if 'compiler_types.h' not in saved or 'k3/types.h' not in saved:raise ValueError('missing real tracked header dependency')
            offsets_command=[x for x in command if not str(x).startswith('component/')]
            offsets_command+=['component/native-offsets.h']
            run(offsets_command,cwd=scratch,name='native-offsets')
            generated=(component/'native-offsets.h').read_text()
            expected_offsets={'K3_FTRACE_WORDS':5,'K3_LIKELY_WORDS':6,'K3_FTRACE_FUNC':0,
                'K3_FTRACE_FILE':1,'K3_FTRACE_LINE':2,'K3_FTRACE_CORRECT':3,'K3_FTRACE_HIT':4,
                'K3_LIKELY_CONSTANT':5,'K3_POINTER_WORDS':1,'K3_WORD_MAX':3812798742493}
            import re
            for name,value in expected_offsets.items():
                match=re.search(r'^#define '+name+r' (-?\d+)(?: |$)',generated,re.M)
                if not match or int(match.group(1))!=value:raise ValueError('wrong native generated offset: '+name)
            shutil.copyfile(component/'native-offsets.s',args.output/'native-offsets.s')
            shutil.copyfile(component/'native-offsets.h',args.output/'native-offsets.h')
            # Unsupported perf scalar/PMU interfaces must fail explicitly and
            # preserve an existing output, rather than pretending to compile.
            rejected_perf=[]
            for label,body,needle in [
                ('context','return PERF_CONTEXT_KERNEL;','explicit binary64 context codec'),
                ('transaction','return PERF_TXN_ABORT_MASK;','bits 32..63'),
                ('mem-shift','return PERF_MEM_S(OP,NA);','external binary fields'),
                ('pmu','#define CONFIG_PERF_EVENTS 1\n#include <linux/perf_event.h>\nint main(void){return 0;}','do not implement PMU event execution')]:
                probe=component/('reject-'+label+'.c')
                text=body if label=='pmu' else '#include <uapi/linux/perf_event.h>\nint main(void){'+body+'}'
                probe.write_text(text);destination=component/('reject-'+label+'.o');destination.write_bytes(b'preserve-output')
                check=subprocess.run([str(driver),'-D__KERNEL__',
                    '-I'+str(source/'include'),'-I'+str(source/'arch/k3/include'),
                    '-I'+str(scratch/'native/include'),'-I'+str(source/'include/uapi'),
                    '-I'+str(source/'arch/k3/include/uapi'),'-c',str(probe),'-o',str(destination)],capture_output=True,text=True,timeout=180)
                (args.output/('perf-reject-'+label+'.log')).write_text(check.stdout+check.stderr)
                if check.returncode==0 or needle not in check.stderr or destination.read_bytes()!=b'preserve-output':
                    raise ValueError('native perf unsupported interface did not reject correctly: '+label+check.stderr)
                rejected_perf.append(label)
            stamps=[p.stat().st_mtime_ns for p in objects]
            run(command,cwd=scratch,name='unchanged')
            if stamps!=[p.stat().st_mtime_ns for p in objects]:raise ValueError('unchanged Kbuild inputs recompiled')
            os.utime(scratch/'native/include/k3/types.h',None)
            run(command,cwd=scratch,name='header-rebuild')
            if any(old>=p.stat().st_mtime_ns for old,p in zip(stamps,objects)):
                raise ValueError('changed native header did not rebuild all dependent objects')
            entry=component/'entry.s';entry.write_text('.global _start\n.extern fn_main\n_start: li r7,#2000000\ncall fn_main\nhalt\n')
            startup=component/'entry.o';run([driver,'-x','assembler','-c',entry,'-o',startup])
            executions=[]
            for index,base in enumerate([2**32+3,(3**27-1)//2-100]):
                image=args.output/f'kbuild-{index}.k3b'
                run([sys.executable,ROOT/'tools/k3ld.py','--assembler',asm,'--base',str(base),
                     startup,*objects,'-o',image])
                result=run([vm,'--stack','2000000','-s','1000000','-d',image],name='execution-'+str(index))
                if not all(x in result.stdout for x in ['r0 = 42\n','r7 = 2000000\n','status=halted']):
                    raise ValueError('Kbuild object execution result mismatch: '+result.stdout)
                executions.append({'base':base,'exit':result.returncode})
            # Actual upstream module-tool rule: native ELF empty.o feeds the
            # unchanged host mk_elfconfig. No synthetic elfconfig header.
            (scratch/'scripts/mod').mkdir()
            elf_command=['make','-f',source/'scripts/Makefile.build','srctree='+str(source),
                'srcroot='+str(source),'VPATH='+str(source),'building_out_of_srctree=1','objtree=.','obj=scripts/mod',
                'CC='+str(driver),'HOSTCC='+os.environ.get('HOSTCC','cc'),'CONFIG_SHELL=/bin/sh',
                'KBUILD_HOSTCFLAGS=-O2 -std=gnu11 -I'+str(source/'scripts/include'),
                'KBUILD_CFLAGS=--k3-object-format=elf-sections -O0 -ffreestanding -fno-builtin',
                'KBUILD_CPPFLAGS=-D__KERNEL__',
                'LINUXINCLUDE=-I'+str(source/'include')+' -I'+str(source/'arch/k3/include')+
                ' -I'+str(scratch/'native/include')+' -I'+str(source/'include/uapi')+' -I'+str(source/'arch/k3/include/uapi'),'scripts/mod/elfconfig.h','V=1']
            run(elf_command,cwd=scratch,name='elfconfig-build')
            empty=scratch/'scripts/mod/empty.o';elfconfig=scratch/'scripts/mod/elfconfig.h'
            if not empty.read_bytes().startswith(b'\x7fELF') or elfconfig.read_text().strip()!='#define KERNEL_ELFCLASS ELFCLASS64':
                raise ValueError('actual upstream ELF class generation mismatch')
            shutil.copyfile(empty,args.output/'empty.elf.o');shutil.copyfile(elfconfig,args.output/'elfconfig.h')
            sys.path.insert(0,str(ROOT/'tools'))
            from k3ld import read_object
            empty_object=read_object(empty)
            if empty_object['version']!=2 or not empty_object['sections']:raise ValueError('Kbuild did not emit real native ELF sections')
            rejected=subprocess.run([str(scratch/'scripts/mod/mk_elfconfig')],input=b'{"format":"K3O"}'+b' '*32,
                capture_output=True,timeout=30,check=False)
            if rejected.returncode==0:raise ValueError('upstream mk_elfconfig accepted a non-ELF object')
            modpost_command=[str(x) for x in elf_command]
            modpost_command[modpost_command.index('scripts/mod/elfconfig.h')]='scripts/mod/modpost'
            modpost=subprocess.run(modpost_command,cwd=scratch,capture_output=True,text=True,timeout=180,check=False)
            (args.output/'modpost-build.log').write_text(modpost.stdout+modpost.stderr)
            if modpost.returncode or not (scratch/'scripts/mod/modpost').is_file():
                raise ValueError('real upstream modpost build failed: '+modpost.stdout+modpost.stderr)
            device_header=(scratch/'scripts/mod/devicetable-offsets.h').read_text()
            device_values={name:int(value) for name,value in re.findall(r'^#define ((?:SIZE|OFF)_\w+) (-?\d+)',device_header,re.M)}
            definitions=(source/'scripts/mod/devicetable-offsets.c').read_text()
            marker_count=len(re.findall(r'^\s*DEVID(?:_FIELD)?\(',definitions,re.M))
            if len(device_values)!=marker_count:raise ValueError('missing or duplicate upstream device markers')
            selected={'SIZE_usb_device_id':18,'OFF_usb_device_id_idVendor':2,
                'OFF_usb_device_id_bDeviceClass':10,'OFF_usb_device_id_bInterfaceNumber':16,
                'SIZE_pci_device_id':29,'OFF_pci_device_id_override_only':25,
                'SIZE_ssb_device_id':6,'OFF_ssb_device_id_revision':4,
                'SIZE_bcma_device_id':6,'SIZE_input_device_id':56,
                'OFF_input_device_id_evbit':9,'OFF_input_device_id_keybit':11,
                'SIZE_dmi_system_id':327,'OFF_dmi_system_id_matches':2}
            for name,value in selected.items():
                if device_values.get(name)!=value:raise ValueError('wrong native device-table layout: '+name)
            for name in ['devicetable-offsets.s','devicetable-offsets.h']:
                shutil.copyfile(scratch/'scripts/mod'/name,args.output/name)
            module_probe=subprocess.run([str(scratch/'scripts/mod/modpost'),'-o',str(scratch/'Module.symvers'),str(empty)],
                capture_output=True,text=True,timeout=30,check=False)
            (args.output/'modpost-transport.log').write_text(module_probe.stdout+module_probe.stderr)
            legacy=scratch/'legacy-empty.o'
            run([driver,'--k3-object-format=elf','-c',source/'scripts/mod/empty.c','-o',legacy],name='legacy-transport')
            legacy_probe=subprocess.run([str(scratch/'scripts/mod/modpost'),str(legacy)],capture_output=True,text=True,timeout=30,check=False)
            (args.output/'modpost-legacy-transport.log').write_text(legacy_probe.stdout+legacy_probe.stderr)
            if not legacy_probe.returncode or 'K3 transport requires native module sections and device-table decoding' not in legacy_probe.stderr:
                raise ValueError('legacy transport ABI guard failed')
            if not module_probe.returncode or 'K3 transport requires native module sections and device-table decoding' not in module_probe.stderr:
                raise ValueError('modpost did not enforce the incomplete native module ABI boundary')

            # Only the built-in aggregate has octet-relative relocations for modpost.
            builtin = scratch/'vmlinux.o'
            run([ROOT/'tools/k3-linux-ld','-z','noexecstack','-r','-o',builtin,
                 '--whole-archive',empty,'--no-whole-archive','--start-group','--end-group'],
                cwd=scratch,name='native-relocatable-link')
            check = [str(scratch/'scripts/mod/modpost'),'-E','-o','vmlinux.symvers']
            run([*check,'vmlinux.o'],cwd=scratch,name='modpost-builtin')
            shutil.copyfile(builtin,scratch/'module.o')
            data = builtin.read_bytes()
            if data.count(b't27-word-v1\0') != 1:
                raise ValueError('expected one built-in T27 ABI note')
            builtin.write_bytes(data.replace(b't27-word-v1\0', b't27-word-v0\0'))
            for file,reason in [('module.o','unsupported K3 built-in ELF context'),
                                ('vmlinux.o','invalid K3 built-in ABI note')]:
                bad = subprocess.run([*check,file],cwd=scratch,capture_output=True,
                                     text=True,timeout=30,check=False)
                if not bad.returncode or reason not in bad.stderr:
                    raise ValueError('modpost ABI check failed for '+file+': '+bad.stderr)

            for name in names:
                shutil.copyfile(component/(name+'.o'),args.output/(name+'.o'))
                shutil.copyfile(component/('.'+name+'.o.cmd'),args.output/('.'+name+'.o.cmd'))
            identity=run(['sh',source/'scripts/cc-version.sh',driver],name='native-compiler-identity')
            if identity.stdout.strip()!='K3CC 100':raise ValueError('native compiler identity mismatch')
            as_identity=run(['sh',source/'scripts/as-version.sh',driver],name='native-assembler-identity')
            ld_identity=run(['sh',source/'scripts/ld-version.sh',ROOT/'tools/k3-linux-ld'],name='native-linker-identity')
            if as_identity.stdout.strip()!='K3AS 100' or ld_identity.stdout.strip()!='K3LD 100':raise ValueError('native assembler/linker identity mismatch')
            for script,tool in [('cc-version.sh',os.environ.get('HOSTCC','cc')),
                                ('as-version.sh',os.environ.get('HOSTCC','cc')),
                                ('ld-version.sh',os.environ.get('HOSTLD','ld'))]:
                before=subprocess.run(['sh',str(upstream/'scripts'/script),tool],capture_output=True,text=True,timeout=30,check=False)
                after=subprocess.run(['sh',str(source/'scripts'/script),tool],capture_output=True,text=True,timeout=30,check=False)
                if (before.returncode,before.stdout)!=(after.returncode,after.stdout):
                    raise ValueError('existing host tool identity changed: '+script)
            for patch_extra in (*reversed(geometry_patches),native_deps_patch,bounds_patch,bitops_patch):
                run(['git','apply','--reverse','--check',patch_extra],cwd=source)
                run(['git','apply','--reverse',patch_extra],cwd=source)
            if (source/'kernel/restart_syscall.c').exists():raise ValueError('restart_syscall.c survived overlay reversal')
            if (source/'fs/rw_scalar.c').exists():raise ValueError('rw_scalar.c survived overlay reversal')
            for extra in ('lib/hex_tables.c','lib/k3_dump.h','fs/namei_access.c','kernel/sched/runtime.c','kernel/sched/rt_policy.c','kernel/sched/wchan.c','mm/kmalloc_boot.c','mm/slab_large.c','kernel/sched/features.c','kernel/sched/yield.c','kernel/sched/rq_lock.c','fs/open_flags.c','mm/slab_report.h','fs/close_path.inc','kernel/pid_query.inc'):
                if (source/extra).exists():raise ValueError(extra+' survived overlay reversal')
            for path in ('arch/k3/Makefile', 'arch/k3/kernel/vmlinux.lds.S', 'arch/k3/kernel/irq.c'):
                if (source/path).read_bytes() != (ROOT/'linux'/path).read_bytes():
                    raise ValueError('kernel link patch reverse mismatch: ' + path)
            if (source/'arch/k3/kernel/time.c').read_bytes()!=(ROOT/'linux/arch/k3/kernel/time.c').read_bytes():
                raise ValueError('native timer patch reverse mismatch')
            if (source/'arch/k3/kernel/sys_k3.c').read_bytes()!=(ROOT/'linux/arch/k3/kernel/sys_k3.c').read_bytes():
                raise ValueError('native syscall patch reverse mismatch')
            for header in ('asm/unistd.h', 'uapi/asm/unistd.h'):
                rel = Path('arch/k3/include') / header
                if (source/rel).read_bytes() != (ROOT/'linux'/rel).read_bytes():
                    raise ValueError(f'{header} reverse mismatch')
            if (source/'arch/k3/Kconfig').read_bytes()!=(ROOT/'linux/arch/k3/Kconfig').read_bytes():
                raise ValueError('native Kconfig reverse mismatch')
            for relative in ['include/linux/socket.h','lib/uuid.c','include/linux/phy.h','drivers/base/property.c','drivers/base/swnode.c',
                             'lib/bitmap-str.c','drivers/base/cpu.c','drivers/base/cacheinfo.c','drivers/base/platform.c',
                             'include/linux/kprobes.h','include/linux/objpool.h','lib/objpool.c','lib/memweight.c','lib/clz_ctz.c','lib/iomap_copy.c','lib/iomem_copy.c','include/linux/io.h','lib/earlycpio.c','lib/base64.c','lib/math/gcd.c','lib/math/div64.c','include/linux/platform_device.h','lib/devres.c','fs/kernel_read_file.c','fs/statfs.c','include/linux/statfs.h','fs/remap_range.c','fs/fcntl.c','fs/ioctl.c','drivers/base/core.c','include/linux/fwnode.h','include/linux/klist.h','lib/klist.c','include/linux/cma.h','include/linux/export.h','include/linux/fileattr.h','fs/fs_types.c','fs/d_path.c','fs/file_attr.c','fs/readdir.c','fs/fs-writeback.c','fs/select.c','fs/attr.c','fs/bad_inode.c','fs/utimes.c','fs/stack.c','fs/pnode.c','fs/pnode.h','fs/sync.c','fs/splice.c','include/linux/splice.h','fs/xattr.c','include/linux/statfs.h','include/linux/stringhash.h','security/commoncap.c','kernel/time/posix-stubs.c','fs/stat.c','fs/anon_inodes.c','include/linux/stat.h','fs/pipe.c','include/linux/pipe_fs_i.h','include/linux/watch_queue.h','lib/Makefile','lib/idr.c','lib/hexdump.c','lib/seq_buf.c','lib/debug_locks.c','kernel/time/alarmtimer.c','include/linux/alarmtimer.h','include/linux/rtc.h','drivers/base/dd.c','include/linux/pm_domain.h','kernel/time/timecounter.c','include/linux/timecounter.h','fs/namei.c','fs/filesystems.c','fs/fs_context.c','fs/fsopen.c','fs/fs_parser.c','fs/mnt_idmapping.c','lib/lockref.c','include/linux/fs_parser.h','include/linux/fs_context.h','kernel/time/timeconv.c','fs/ramfs/inode.c','fs/ramfs/file-nommu.c','include/linux/mount.h','include/trace/events/timestamp.h','fs/nsfs.c','fs/pidfs.c','fs/fhandle.c','include/uapi/linux/nsfs.h','include/uapi/linux/pidfd.h','include/linux/pid.h','kernel/time/ntp.c','kernel/time/timekeeping.h','kernel/time/ntp_internal.h','include/linux/timekeeper_internal.h','kernel/time/timekeeping_internal.h','kernel/time/timekeeping.c','kernel/time/clocksource.c','kernel/time/jiffies.c','kernel/time/tick-common.c','kernel/time/clockevents.c','kernel/time/tick-internal.h','fs/libfs.c','include/linux/iversion.h','fs/dcache.c','include/uapi/linux/mount.h','fs/mount.h','lib/timerqueue.c','include/linux/restart_block.h','include/linux/hrtimer.h','include/linux/timer_types.h','include/linux/timer.h','include/trace/events/timer.h','kernel/time/timer.c','fs/super.c','fs/namespace.c','kernel/iomem.c','kernel/irq_work.c','lib/usercopy.c','lib/kobject.c','drivers/base/devres.c','drivers/base/base.h','drivers/base/map.c','fs/init.c','fs/char_dev.c','include/linux/string_helpers.h','lib/string_helpers.c','kernel/up.c','kernel/dma/mapping.c','kernel/dma/direct.c','kernel/dma/direct.h','mm/dmapool.c','include/linux/dma-mapping.h','include/linux/dma-direct.h','include/linux/dma-map-ops.h','init/calibrate.c','lib/kasprintf.c','include/linux/page_frag_cache.h','mm/page_frag_cache.c','include/linux/pageblock-flags.h','include/linux/page_table_check.h','mm/page_alloc.c','include/linux/init.h','kernel/rcu/rcu.h','kernel/rcu/update.c','kernel/rcu/tiny.c','kernel/rcu/sync.c','kernel/rcu/srcutiny.c','mm/nommu.c','include/linux/irqdesc.h','kernel/irq/spurious.c','kernel/irq/resend.c','kernel/irq/devres.c','mm/debug.c','kernel/irq/manage.c','include/linux/memfd.h','mm/gup.c','kernel/irq/handle.c','mm/list_lru.c','mm/workingset.c','mm/show_mem.c','kernel/power/qos.c','kernel/locking/percpu-rwsem.c','include/linux/rwsem.h','kernel/locking/rwsem.c','include/linux/percpu.h','mm/percpu.c','mm/percpu-km.c','mm/mm_init.c','include/uapi/linux/ioctl.h','include/crypto/chacha.h','lib/crypto/chacha-block-generic.c','include/crypto/blake2s.h','lib/crypto/blake2s.c','kernel/sched/cpudeadline.h','kernel/sched/cpudeadline.c','include/linux/stackdepot.h','include/linux/sched/loadavg.h','kernel/sched/loadavg.c','include/linux/jump_label.h','kernel/locking/semaphore.c','include/linux/sched/topology.h','kernel/sched/deadline.c','mm/Makefile','mm/slub.c','include/linux/cpu.h','include/linux/cpuidle.h','include/trace/events/power.h','kernel/sched/topology.c','kernel/sched/rt.c','kernel/sched/sched-pelt.h','kernel/sched/pelt.c','kernel/sched/build_policy.c','kernel/sched/Makefile','kernel/sched/syscalls.c','kernel/groups.c','mm/vma.h','lib/strnlen_user.c','kernel/regset.c','include/linux/rcuref.h','kernel/ucount.c','lib/rcuref.c','include/linux/stat.h','include/linux/namei.h','include/linux/fcntl.h','include/linux/falloc.h','kernel/async.c','kernel/smpboot.c','mm/shmem.c','include/linux/nodemask.h','mm/vmscan.c','kernel/reboot.c','include/trace/events/vmscan.h','kernel/notifier.c','include/linux/linkage.h','kernel/task_work.c','kernel/extable.c','include/linux/bsearch.h','lib/bsearch.c','lib/sort.c','include/linux/hashtable.h','mm/truncate.c','lib/refcount.c','lib/dump_stack.c','kernel/printk/printk_safe.c','lib/strncpy_from_user.c','include/uapi/linux/prctl.h','include/uapi/linux/resource.h','include/uapi/linux/sysinfo.h','mm/readahead.c','include/linux/backing-dev-defs.h','mm/backing-dev.c','kernel/umh.c','include/uapi/linux/ptrace.h','mm/folio-compat.c','include/linux/bio.h','include/linux/sbitmap.h','mm/page-writeback.c','mm/maccess.c','kernel/sched/debug.c','kernel/sched/stats.h','kernel/sched/ext.h','kernel/sysctl.c','kernel/user.c','kernel/capability.c','include/linux/uidgid.h','include/linux/user_namespace.h','include/linux/compaction.h','mm/oom_kill.c','kernel/resource.c','mm/fadvise.c','lib/parser.c','include/linux/pm_qos.h','include/linux/pm_opp.h','include/linux/ring_buffer.h','include/linux/trace_events.h','include/linux/cpufreq.h','include/linux/posix-timers.h','include/linux/futex.h','kernel/locking/mutex.c','kernel/locking/mutex.h','kernel/locking/ww_mutex.h','include/linux/mutex.h','include/linux/mutex_types.h','fs/file_table.c','fs/open.c','kernel/sys.c','include/linux/fsnotify_backend.h','include/linux/fsnotify.h','fs/Makefile','fs/read_write.c','include/uapi/linux/wait.h','include/linux/tsacct_kern.h','include/linux/cn_proc.h','include/linux/io_uring.h','kernel/exit.c','include/linux/blk_types.h','include/linux/buffer_head.h','mm/filemap.c','include/linux/backing-dev.h','include/linux/errseq.h','lib/errseq.c','include/linux/wait.h','kernel/sched/wait.c','fs/internal.h','include/uapi/linux/close_range.h','kernel/nsproxy.c','include/linux/ns_common.h','kernel/nscommon.c','include/linux/nstree.h','kernel/nstree.c','include/linux/rbtree_types.h','include/linux/rbtree.h','include/linux/rbtree_augmented.h','lib/rbtree.c','kernel/Makefile','fs/exec.c','kernel/time/sleep_timeout.c','lib/irq_regs.c','include/linux/ctype.h','lib/ctype.c','mm/mempool.c','include/linux/dax.h','include/linux/mempool.h','mm/slab_common.c','include/linux/hugetlb.h','include/linux/scatterlist.h','include/linux/percpu-defs.h','kernel/softirq.c','fs/fs_struct.c','include/linux/audit.h','kernel/panic.c','kernel/pid.c','kernel/cred.c','fs/file.c','lib/scatterlist.c','mm/util.c','include/linux/userfaultfd_k.h','include/linux/mm_inline.h','include/uapi/asm-generic/hugetlb_encode.h','include/linux/mman.h','init/version.c','include/linux/blkdev.h','include/linux/root_dev.h','init/do_mounts.h','kernel/params.c','kernel/sched/pelt.h','kernel/sched/fair.c','include/linux/moduleparam.h','include/linux/kernel.h','include/linux/socket.h','kernel/printk/nbcon.c','include/linux/kmsg_dump.h','kernel/workqueue_internal.h','include/linux/u64_stats_sync.h','include/linux/msi.h','include/linux/of.h','kernel/irq/irqdesc.c','kernel/irq/chip.c','include/linux/kthread.h','include/linux/memcontrol.h','include/linux/async.h','include/linux/pagemap.h','include/linux/fs_context.h','include/linux/taskstats_kern.h','include/linux/dcache.h','include/linux/delayacct.h','include/linux/cgroup.h','kernel/printk/index.c','include/linux/irq.h','kernel/irq/internals.h','kernel/irq/settings.h','include/linux/clocksource.h','include/linux/clockchips.h','include/linux/tick.h','include/linux/kcov.h','kernel/sched/build_utility.c','kernel/sched/idle.c','include/linux/pm_runtime.h','kernel/irq/dummychip.c','kernel/irq/debug.h','include/linux/syscalls.h','include/linux/writeback.h','scripts/head-object-list.txt','include/trace/syscall.h','include/linux/memblock.h','mm/memblock.c','include/linux/highmem.h','include/linux/security.h','include/linux/eventpoll.h','fs/eventpoll.c','include/net/inet_dscp.h','include/linux/init_task.h','include/linux/ptrace.h','include/linux/seq_file.h','fs/seq_file.c','include/linux/fs_types.h','include/linux/binfmts.h','include/linux/cfi.h','include/uapi/linux/eventpoll.h','include/linux/poll.h','include/linux/huge_mm.h','include/linux/file_ref.h','include/linux/unicode.h','include/linux/quota.h','include/linux/file.h','fs/inode.c','include/linux/slab.h','include/linux/pm.h','include/linux/device.h','include/linux/pm_wakeup.h','include/linux/dqblk_qtree.h','include/linux/uaccess.h','lib/string.c','include/linux/fs.h','include/uapi/linux/stat.h','include/linux/ioport.h','include/uapi/linux/ioprio.h','include/asm-generic/sections.h','include/linux/interrupt.h','include/linux/sched/signal.h','include/linux/sched/cputime.h','include/linux/sched/task.h','include/linux/hrtimer_types.h','include/linux/hrtimer.h','kernel/time/hrtimer.c','include/linux/mm_types.h','include/linux/mm.h','mm/internal.h','include/linux/pgtable.h','init/do_mounts.c','include/linux/uts_namespace.h','include/linux/ipc_namespace.h','include/linux/pid_namespace.h','include/linux/time_namespace.h','include/net/net_namespace.h','include/linux/user_namespace.h','include/linux/nsproxy.h','include/linux/hrtimer_defs.h','kernel/printk/internal.h','kernel/printk/printk_ringbuffer.h','kernel/printk/printk_ringbuffer.c','include/linux/dynamic_debug.h','include/linux/string.h','lib/cmdline.c','include/linux/range.h','kernel/range.c','include/linux/percpu-refcount.h','lib/percpu-refcount.c','include/linux/shrinker.h','mm/shrinker.c','init/noinitramfs.c','kernel/ksysfs.c','lib/kobject_uevent.c','include/linux/kobject.h','include/linux/radix-tree.h','lib/radix-tree.c','include/linux/kernfs.h','lib/ratelimit.c','include/linux/ratelimit.h','include/linux/posix-timers.h','include/linux/posix-timers_types.h','kernel/time/posix-timers.c','include/linux/bitops.h','include/linux/log2.h','include/linux/atomic.h','include/linux/page-flags.h','include/uapi/asm-generic/signal.h','include/uapi/asm-generic/signal-defs.h','include/linux/signal_types.h','include/uapi/linux/signal.h','include/linux/math.h','include/linux/minmax.h','include/linux/preempt.h','include/linux/mm_types_task.h','include/linux/pfn.h','include/uapi/linux/const.h','include/vdso/align.h','include/linux/mm.h','include/linux/mm_types.h','include/linux/rmap.h','mm/internal.h','mm/slab.h','include/linux/percpu_counter.h','include/linux/srcu.h','include/linux/sched/coredump.h','fs/proc/base.c','include/asm-generic/tlb.h','include/linux/swap.h','mm/mmu_gather.c','mm/swap_state.c','mm/swap.c','include/linux/io.h','include/linux/overflow.h','include/linux/limits.h','include/vdso/limits.h','include/uapi/linux/swab.h','include/uapi/linux/perf_event.h','include/linux/perf_event.h','include/linux/page-flags-layout.h','include/linux/hash.h','include/linux/mmzone.h','include/linux/gfp.h','include/linux/gfp_types.h','include/linux/find.h','include/linux/bitmap.h','lib/bitmap.c','include/linux/random.h','include/linux/smp_types.h','include/linux/sched.h','include/linux/sched/deadline.h','include/linux/prandom.h','include/uapi/linux/types.h','include/linux/rcupdate.h','include/linux/sched/jobctl.h','include/linux/sched/mm.h','include/linux/sched/signal.h','drivers/char/random.c','include/linux/maple_tree.h','include/linux/spinlock_types.h','include/linux/math64.h','include/vdso/math64.h','include/linux/time64.h','include/linux/jiffies.h','kernel/time/time.c','include/linux/time32.h','include/linux/timex.h','include/uapi/linux/timex.h','include/linux/ktime.h','include/linux/timekeeping.h','include/uapi/linux/time_types.h','include/linux/printk.h','include/linux/thread_info.h','include/linux/err.h','include/linux/cleanup.h','include/linux/hex.h','include/linux/kstrtox.h','lib/kstrtox.c','lib/math/Makefile','lib/vsprintf.c','lib/find_bit.c','kernel/cpu.c','include/linux/cpumask.h','include/linux/smp.h','include/linux/numa.h','include/linux/tracepoint-defs.h','include/linux/sprintf.h','include/linux/sched/types.h','include/linux/sched/cputime.h','kernel/sched/core.c','kernel/sched/cputime.c','kernel/printk/printk.c','kernel/printk/printk_ringbuffer.c','kernel/printk/printk_ringbuffer.h','lib/maple_tree.c','init/init_task.c','kernel/fork.c','kernel/kthread.c','kernel/sched/sched.h','include/linux/stop_machine.h','include/linux/signal.h','kernel/signal.c','kernel/ptrace.c','fs/signalfd.c','include/linux/capability.h','include/net/net_namespace.h','include/linux/vtime.h','lib/flex_proportions.c','include/linux/flex_proportions.h','lib/is_single_threaded.c','lib/bust_spinlocks.c','lib/sys_info.c','include/linux/sys_info.h','lib/xarray.c','include/linux/xarray.h','include/linux/local_lock_internal.h','init/do_mounts.c','include/linux/vmstat.h','mm/vmstat.c','include/linux/codetag.h','include/linux/alloc_tag.h','include/linux/console.h','include/linux/kdev_t.h','include/linux/workqueue_types.h','include/linux/workqueue.h','kernel/workqueue.c','include/linux/nospec.h','include/linux/fdtable.h','include/linux/list_bl.h','include/linux/rculist_bl.h','include/linux/idr.h']:
                if (source/relative).read_bytes()!=(upstream/relative).read_bytes():raise ValueError('native flag patch reverse mismatch')
            for relative in sources_0422:
                if (source/relative).read_bytes() != (upstream/relative).read_bytes():
                    raise ValueError("native patch reverse mismatch: " + relative)
            for relative in sources_0423:
                if (source/relative).read_bytes() != (upstream/relative).read_bytes():
                    raise ValueError("native patch reverse mismatch: " + relative)
            for relative in sources_0424:
                if (source/relative).read_bytes() != (upstream/relative).read_bytes():
                    raise ValueError("native patch reverse mismatch: " + relative)
            for relative in sources_0425:
                if (source/relative).read_bytes() != (upstream/relative).read_bytes():
                    raise ValueError("native patch reverse mismatch: " + relative)
            for relative in sources_0426:
                if (source/relative).read_bytes() != (upstream/relative).read_bytes():
                    raise ValueError("native patch reverse mismatch: " + relative)
            run(['git','apply','--reverse','--check',modpost_patch],cwd=source)
            run(['git','apply','--reverse',modpost_patch],cwd=source)
            if (source/'scripts/mod/modpost.c').read_bytes()!=(upstream/'scripts/mod/modpost.c').read_bytes():raise ValueError('modpost patch reverse mismatch')
            run(['git','apply','--reverse','--check',device_patch],cwd=source)
            run(['git','apply','--reverse',device_patch],cwd=source)
            run(['git','apply','--reverse','--check',types_patch],cwd=source)
            run(['git','apply','--reverse',types_patch],cwd=source)
            for relative in ['init/main.c','include/linux/sched/clock.h','kernel/sched/clock.c','kernel/printk/printk.c','include/linux/types.h','include/uapi/linux/posix_types.h']:
                if (source/relative).read_bytes()!=(upstream/relative).read_bytes():raise ValueError('native types patch reverse mismatch')
            run(['git','apply','--reverse','--check',uuid_patch],cwd=source)
            run(['git','apply','--reverse',uuid_patch],cwd=source)
            for relative in ['init/main.c','include/linux/security.h','include/linux/folio_queue.h','include/linux/iov_iter.h','lib/iov_iter.c','include/linux/uio.h','kernel/printk/printk.c','mm/init-mm.c','include/linux/bvec.h','include/linux/kernel_stat.h','kernel/sched/core.c','fs/proc/stat.c','include/linux/uuid.h','include/linux/mod_devicetable.h']:
                if (source/relative).read_bytes()!=(upstream/relative).read_bytes():raise ValueError('UUID dependency patch reverse mismatch')
            run(['git','apply','--reverse','--check',abi_patch],cwd=source)
            run(['git','apply','--reverse',abi_patch],cwd=source)
            if (source/'Makefile').read_bytes()!=(upstream/'Makefile').read_bytes():raise ValueError('native ABI flag patch reverse mismatch')
            run(['git','apply','--reverse','--check',version_patch],cwd=source)
            run(['git','apply','--reverse',version_patch],cwd=source)
            for name in ['scripts/cc-version.sh','scripts/min-tool-version.sh','scripts/as-version.sh','scripts/ld-version.sh','init/Kconfig']:
                if (source/name).read_bytes()!=(upstream/name).read_bytes():raise ValueError('version patch reverse mismatch: '+name)
            run(['git','apply','--reverse','--check',patch],cwd=source)
            run(['git','apply','--reverse',patch],cwd=source)
            if (source/'include/linux/compiler_types.h').read_bytes()!=original:
                raise ValueError('compiler selector patch did not reverse byte-exactly')
            unpatched_identity=subprocess.run(['sh',str(upstream/'scripts/cc-version.sh'),str(driver)],
                capture_output=True,text=True,timeout=30,check=False)
            (args.output/'top-level-compiler-identity.log').write_text(unpatched_identity.stdout+unpatched_identity.stderr)
            report={'upstream_version':'6.18.67','source_hashes':EXPECTED,'commands':commands,
                'native_objects':names,'native_perf_layouts_verified':True,'perf_unsupported_rejections':rejected_perf,'native_upstream_offset_markers_verified':expected_offsets,'real_upstream_kbuild_object_rule':True,
                'dependency_rebuild_verified':True,'unchanged_build_skipped':True,
                'upstream_headers_compiled':['compiler_types.h (native selector only)',
                    'compiler_attributes.h','compiler-context-analysis.h'],
                'compiler_selector_patch_sha256':hashlib.sha256(patch.read_bytes()).hexdigest(),
                'tool_version_patch_sha256':hashlib.sha256(version_patch.read_bytes()).hexdigest(),
                'native_abi_patch_sha256':hashlib.sha256(abi_patch.read_bytes()).hexdigest(),
                'uuid_dependency_patch_sha256':hashlib.sha256(uuid_patch.read_bytes()).hexdigest(),
                'native_types_patch_sha256':hashlib.sha256(types_patch.read_bytes()).hexdigest(),
                'native_device_layout_patch_sha256':hashlib.sha256(device_patch.read_bytes()).hexdigest(),
                'modpost_transport_patch_sha256':hashlib.sha256(modpost_patch.read_bytes()).hexdigest(),
                'native_device_offset_markers':device_values,'independent_device_layout_checks':selected,
                'modpost_transport_rejection_exit':module_probe.returncode,'native_module_abi_complete':False,'module_object_format':'ELF64-K3-sections-v2',
                'module_sections':empty_object['sections'],'legacy_transport_rejection_exit':legacy_probe.returncode,
                'patch_reverse_byte_exact':True,'existing_host_tool_identity_preserved':True,'object_format':'K3O-v1','abi':'t27-word-v1',
                'patched_cc_version_exit':identity.returncode,'patched_cc_version_output':identity.stdout.strip(),
                'patched_as_version_output':as_identity.stdout.strip(),'patched_ld_version_output':ld_identity.stdout.strip(),
                'unpatched_cc_version_exit':unpatched_identity.returncode,
                'upstream_mk_elfconfig_exit':0,'upstream_modpost_build_exit':modpost.returncode,
                'modpost_executable_built':modpost.returncode==0,
                'host_modpost_core_object_built':(scratch/'scripts/mod/modpost.o').is_file(),'configured_kernel':False,'is_upstream_kernel_build':False,'is_linux_boot':False,
                'executions':executions}
            (args.output/'result.json').write_text(json.dumps(report,indent=2)+'\n')
        print('Actual upstream Kbuild object rule: 4 native objects, tracked header rebuild, 2 executions passed')
        print('Actual upstream mk_elfconfig passed; full modpost build exit:',modpost.returncode)
        print('Three upstream compiler headers compiled with a native selector; experimental ELF transport only; no kernel/module ABI or boot claimed.')
        print('Patched native compiler identity:',identity.stdout.strip(),'; unpatched identity exit:',unpatched_identity.returncode)
        return 0
    except (OSError,ValueError,subprocess.SubprocessError) as error:
        print('test_native_kbuild: '+str(error),file=sys.stderr);return 1

if __name__=='__main__':sys.exit(main())
