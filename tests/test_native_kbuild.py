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
HARNESS='''#include <k3/math.h>
#include <k3/page.h>
#include <k3/bitmap.h>
int main(void){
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
        with tempfile.TemporaryDirectory(prefix='k3-kbuild-') as directory:
            scratch=Path(directory);source=scratch/'source';source.mkdir()
            shutil.copytree(upstream/'include',source/'include')
            shutil.copytree(upstream/'scripts',source/'scripts')
            shutil.copy2(upstream/'Makefile',source/'Makefile')
            (source/'init').mkdir();shutil.copyfile(upstream/'init/Kconfig',source/'init/Kconfig')
            shutil.copytree(ROOT/'linux/arch/k3/include',source/'arch/k3/include')
            shutil.copytree(ROOT/'linux/native/include',scratch/'native/include')
            original=(source/'include/linux/compiler_types.h').read_bytes()
            run(['git','apply','--check',patch],cwd=source)
            run(['git','apply','--whitespace=error',patch],cwd=source)
            run(['git','apply','--check',version_patch],cwd=source)
            run(['git','apply','--whitespace=error',version_patch],cwd=source)
            run(['git','apply','--check',abi_patch],cwd=source)
            run(['git','apply','--whitespace=error',abi_patch],cwd=source)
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
                ' -I'+str(scratch/'native/include'),*('component/'+name+'.o' for name in names),'V=1']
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
                'KBUILD_CFLAGS=--k3-object-format=elf -O0 -ffreestanding -fno-builtin',
                'KBUILD_CPPFLAGS=-D__KERNEL__',
                'LINUXINCLUDE=-I'+str(source/'include')+' -I'+str(source/'arch/k3/include')+
                ' -I'+str(scratch/'native/include')+' -I'+str(source/'include/uapi')+' -I'+str(source/'arch/k3/include/uapi'),'scripts/mod/elfconfig.h','V=1']
            run(elf_command,cwd=scratch,name='elfconfig-build')
            empty=scratch/'scripts/mod/empty.o';elfconfig=scratch/'scripts/mod/elfconfig.h'
            if not empty.read_bytes().startswith(b'\x7fELF') or elfconfig.read_text().strip()!='#define KERNEL_ELFCLASS ELFCLASS64':
                raise ValueError('actual upstream ELF class generation mismatch')
            shutil.copyfile(empty,args.output/'empty.elf.o');shutil.copyfile(elfconfig,args.output/'elfconfig.h')
            rejected=subprocess.run([str(scratch/'scripts/mod/mk_elfconfig')],input=b'{"format":"K3O"}'+b' '*32,
                capture_output=True,timeout=30,check=False)
            if rejected.returncode==0:raise ValueError('upstream mk_elfconfig accepted a non-ELF object')
            modpost_command=[str(x) for x in elf_command]
            modpost_command[modpost_command.index('scripts/mod/elfconfig.h')]='scripts/mod/modpost'
            modpost=subprocess.run(modpost_command,cwd=scratch,capture_output=True,text=True,timeout=180,check=False)
            (args.output/'modpost-build.log').write_text(modpost.stdout+modpost.stderr)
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
                'native_objects':names,'native_upstream_offset_markers_verified':expected_offsets,'real_upstream_kbuild_object_rule':True,
                'dependency_rebuild_verified':True,'unchanged_build_skipped':True,
                'upstream_headers_compiled':['compiler_types.h (native selector only)',
                    'compiler_attributes.h','compiler-context-analysis.h'],
                'compiler_selector_patch_sha256':hashlib.sha256(patch.read_bytes()).hexdigest(),
                'tool_version_patch_sha256':hashlib.sha256(version_patch.read_bytes()).hexdigest(),
                'native_abi_patch_sha256':hashlib.sha256(abi_patch.read_bytes()).hexdigest(),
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
        print('Three upstream compiler headers compiled with a native selector; no configured kernel, ELF or boot claimed.')
        print('Patched native compiler identity:',identity.stdout.strip(),'; unpatched identity exit:',unpatched_identity.returncode)
        return 0
    except (OSError,ValueError,subprocess.SubprocessError) as error:
        print('test_native_kbuild: '+str(error),file=sys.stderr);return 1

if __name__=='__main__':sys.exit(main())
