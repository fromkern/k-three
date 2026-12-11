#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Actual native semantic diagnostics, option ordering and staged publication."""
from pathlib import Path
import os
import subprocess
import tempfile
import unittest
ROOT=Path(__file__).resolve().parents[1]
CC=os.environ.get('K3CC',str(ROOT/'build/k3cc'))
class Diagnostics(unittest.TestCase):
    def setUp(self):self.tmp=tempfile.TemporaryDirectory();self.path=Path(self.tmp.name)
    def tearDown(self):self.tmp.cleanup()
    def compile(self,text,flags,good=True):
        source=self.path/'unit.c';out=self.path/'unit.s';source.write_text(text);out.write_text('preserved')
        result=subprocess.run([CC,'--no-startup',*flags,str(source),'-o',str(out)],capture_output=True,text=True,timeout=30)
        self.assertEqual(result.returncode==0,good,result.stderr)
        if not good:self.assertEqual(out.read_text(),'preserved')
        return result.stderr
    def test_wall_uses_native_symbol_and_return_analysis(self):
        message=self.compile('int f(int used){int orphan;{int used=42;putc(used);}if(used)return 42;}', ['-Wall'])
        self.assertIn('unused variable \'orphan\'',message);self.assertIn('[-Wunused-variable]',message)
        self.assertIn('[-Wreturn-type]',message);self.assertNotIn('unused variable \'used\'',message)
        self.assertEqual(self.compile('int f(int n){int x=n;if(x)return 1;else return 2;}', ['-Wall','-Werror']),'')
    def test_extra_and_per_warning_error_overrides(self):
        source='int f(int unused){return 42;}'
        self.assertEqual(self.compile(source,['-Wall']),'')
        self.assertIn('[-Wunused-parameter]',self.compile(source,['-Wextra']))
        self.assertIn('[-Werror=unused-parameter]',self.compile(source,['-Wextra','-Werror'],False))
        self.assertIn('warning:',self.compile(source,['-Wextra','-Werror','-Wno-error=unused-parameter']))
        self.assertEqual(self.compile(source,['-Wextra','-Wno-unused-parameter','-Werror']),'')
    def test_prototypes_calls_and_native_frame_limit(self):
        source='int f(){return later();} int later(void){return 42;}'
        message=self.compile(source,['-Wall','-Wmissing-prototypes'])
        for name in ['strict-prototypes','implicit-function-declaration','missing-prototypes']:self.assertIn('[-W'+name+']',message)
        self.compile(source,['-Werror=implicit-function-declaration'],False)
        self.assertEqual(self.compile('int f(void);int f(void){return 42;}', ['-Wmissing-prototypes','-Werror']),'')
        self.assertIn('native frame',self.compile('int f(void){int cells[3];return sizeof(cells);}', ['-Wframe-larger-than=2']))
        self.compile('int f(void){int cells[3];return sizeof(cells);}', ['-Wframe-larger-than=2','-Werror'],False)
    def test_native_entry_pointer_views_and_overridden_initializers(self):
        self.assertIn('[-Wmain]',self.compile('void main(void){return;}', ['-Wmain']))
        self.assertEqual(self.compile('void main(void){return;}', ['-Wmain','-Wno-main','-Werror']),'')
        self.assertIn('[-Wpointer-sign]',self.compile('int f(void){unsigned n=42;int *p=&n;return *p;}', ['-Wpointer-sign']))
        self.assertIn('[-Woverride-init]',self.compile('int a[1]={[0]=1,[0]=42};int f(void){return a[0];}', ['-Woverride-init']))
        self.assertEqual(self.compile('int a[1]={[0]=1,[0]=42};int f(void){return a[0];}', ['-Woverride-init','-Wno-override-init','-Werror']),'')
    def test_native_ranges_partial_fields_and_ternary_shift(self):
        source='struct S{int a;int b;};struct S value={1};int f(short n){return n>300000000;}int g(void){return (-1)<<1;}'
        message=self.compile(source,['-Wextra'])
        for name in ['missing-field-initializers','type-limits','shift-negative-value']:self.assertIn('[-W'+name+']',message)
        self.assertEqual(self.compile(source,['-Wextra','-Wno-missing-field-initializers','-Wno-type-limits','-Wno-shift-negative-value','-Werror']),'')
        self.assertIn('[-Wsign-compare]',self.compile('int f(int s,unsigned u){return s<u;}', ['-Wsign-compare']))
        self.assertEqual(self.compile('int f(int s,unsigned u){return s<u;}', ['-Wsign-compare','-Wno-sign-compare','-Werror']),'')
        self.assertEqual(self.compile('struct S{int a;int b;};struct S a={0};struct S b={.a=1};int f(void){return 42;}', ['-Wmissing-field-initializers','-Werror']),'')
    def test_driver_diagnostics_and_preprocessor_undef(self):
        out=self.path/'unit.o';out.write_bytes(b'preserved')
        result=subprocess.run([str(ROOT/'tools/k3-linux-cc'),'-c','-Wall','-Werror','-xc','-','-o',str(out)],input='int f(void){int unused;return 42;}',text=True,capture_output=True)
        self.assertNotEqual(result.returncode,0);self.assertIn('[-Werror=unused-variable]',result.stderr);self.assertEqual(out.read_bytes(),b'preserved')
        result=subprocess.run([str(ROOT/'tools/k3-linux-cc'),'-E','-Wundef','-Werror','-xc','-'],input='#if UNKNOWN_NATIVE_MACRO\n#endif\n',text=True,capture_output=True)
        self.assertNotEqual(result.returncode,0);self.assertIn('UNKNOWN_NATIVE_MACRO',result.stderr)
        result=subprocess.run([str(ROOT/'tools/k3-linux-cc'),'-c','-Werror=date-time','-xc','-','-o',str(out)],input='const char *stamp=__DATE__;',text=True,capture_output=True)
        self.assertNotEqual(result.returncode,0);self.assertIn('__DATE__',result.stderr);self.assertEqual(out.read_bytes(),b'preserved')
if __name__=='__main__':unittest.main(verbosity=2)
