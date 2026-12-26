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
    def test_no_instrument_is_function_only(self):
        decl='long __attribute__((__no_instrument_function__)) copy(long n);long copy(long n){return n;}'
        self.compile(decl,['-Wall','-Werror'])
        self.compile(decl,['-finstrument-functions'],False)
        self.compile('int x __attribute__((no_instrument_function));',[],False)
    def test_pure_call_value_diagnostics(self):
        decl='extern int __attribute__((__pure__)) inspect(int);int inspect(int);'
        msg=self.compile(decl+'void f(void){inspect(2);}', ['-Wall','-Werror'],False)
        self.assertIn('[-Werror=unused-value]',msg)
        self.compile(decl+'int f(int n){(void)inspect(n++);return inspect(n);}', ['-Wall','-Werror'])
        self.compile(decl+'void f(void){inspect(1);}', ['-Wall','-Werror','-Wno-unused-value'])
        for bad in ['void f(void) __attribute__((pure));','int x __attribute__((pure));',
                    'int f(void) __attribute__((pure));int f(void) __attribute__((noreturn));']:
            self.compile(bad,[],False)

    def test_const_function_contract(self):
        for attr in ['__const__','const']:
            mark='__attribute__(('+attr+'))'
            decl='unsigned long gcd(unsigned long a,unsigned long b) '+mark+';'
            decl+='unsigned long gcd(unsigned long,unsigned long);'
            msg=self.compile(decl+'void f(void){gcd(2,3);}', ['-Wall','-Werror'],False)
            self.assertIn('discarded result of const function',msg)
            self.compile('int '+mark+' inspect(int);void f(int n){(void)inspect(n++);}', ['-Wall','-Werror'])
            for bad in ['int obj '+mark+';', 'void f(void) '+mark+';',
                        'int f(void) '+mark+';int f(void) __attribute__((noreturn));']:
                self.compile(bad,[],False)

    def test_allocation_and_pointer_contracts(self):
        contract=('extern void *alloc(unsigned long n,unsigned long width) __attribute__((__alloc_size__(1,2)));'
                  'extern void publish(int *p,int *q) __attribute__((nonnull(1,2)));')
        for call,warning in [('alloc(3812798742493UL,2UL)','alloc-size'),('publish((int *)0,(int *)1)','nonnull')]:
            message=self.compile(contract+'void f(void){'+call+';}',['-Wall','-Werror'],False)
            self.assertIn('[-Werror='+warning+']',message)
        self.compile(contract+'void f(int *p){publish(p,p);alloc(3812798742493UL,1UL);alloc(0,7625597484986UL);}', ['-Wall','-Werror'])
        for bad in ['int f(int) __attribute__((alloc_size(1)));',
                    'void *f(void *) __attribute__((alloc_size(1)));',
                    'void *f(int) __attribute__((alloc_size(2)));',
                    'void f(int) __attribute__((nonnull(1)));',
                    'void f(int *) __attribute__((nonnull(0)));',
                    'void *f(int,int) __attribute__((alloc_size(1)));void *f(int,int) __attribute__((alloc_size(2)));']:
            self.compile(bad,[],False)
    def test_format_contract_and_variadic_promotions(self):
        decl='__attribute__((__format__(printf, 2, 3))) void report(int n,const char *fmt,...);'
        self.compile(decl+'void f(void){report(0,"%*.*s %ld %u %hhu %%",1,2,"ok",3L,4U,(unsigned char)7);}', ['-Wall','-Werror'])
        for args,reason in [('"%s",2','mismatch'),('"%d"','missing'),('"%%",3','extra'),
                            ('"%*d",1L,2','width'),('"%ld",2','mismatch'),('"%f",1','unsupported')]:
            msg=self.compile(decl+'void f(void){report(0,'+args+');}', ['-Werror=format'],False)
            self.assertIn(reason,msg)
        self.compile(decl+'void f(char *s){report(0,s);}', ['-Werror=format-security'],False)
        self.compile(decl+'void f(char *s){report(0,s);}', ['-Wno-format-security'])
        self.compile('void logv(char *fmt,__builtin_va_list ap) __attribute__((format(printf,1,0)));'
                     'void v(__builtin_va_list ap){logv("%d",ap);}', ['-Wall','-Werror'])
        for bad in ['1,3','2,2','0,3','2,17']:
            self.compile(decl.replace('2, 3',bad),[],False)

    def test_scanf_writable_destination_diagnostics(self):
        decl='__attribute__((format(scanf,1,2))) int read(char *fmt,...);'
        self.compile(decl+'void f(void){int n;unsigned long u;short k;char s[8];void *p;'
                     'read("%d %lu %hd %7[^,] %% %*x %p",&n,&u,&k,s,&p);}', ['-Wall','-Werror'])
        for args,reason in [('"%d",1','writable'),('"%u",&n','writable'),('"%d",&c','writable'),
                            ('"%s","literal"','writable'),('"%ld",&n','writable'),
                            ('"%0d",&n','zero'),('"%d"','missing'),('"%*d",&n','extra'),
                            ('"%[abc",&n','unterminated'),('"%lld",&n','unsupported')]:
            msg=self.compile(decl+'void f(void){int n;const int c=0;read('+args+');}', ['-Werror=format'],False)
            self.assertIn(reason,msg)
        self.compile(decl+decl.replace('scanf','printf'),[],False)
        self.compile('int scanv(char *fmt,__builtin_va_list ap) __attribute__((format(scanf,1,0)));'
                     'void v(__builtin_va_list ap){scanv("%d",ap);}', ['-Wall','-Werror'])

    def test_allocator_attribute_requires_pointer_result(self):
        self.compile('__attribute__((__malloc__)) char *alloc(int size);'
                     'char *f(void){return alloc(42);}', ['-Wall','-Werror'])
        for decl in ('int alloc(int n);','int n;','void alloc(void);'):
            self.compile('__attribute__((malloc)) '+decl,[],False)

    def test_unused_storage_attributes_keep_other_checks(self):
        self.compile('static __attribute__((__unused__)) const int key=2;'
                     'int f(void){int *p __attribute__((unused))=0;return 42;}',
                     ['-Wall','-Werror'])
        msg=self.compile('static int key;static int used;int f(void){return used;}',
                         ['-Werror=unused-variable'],False)
        self.assertIn("unused static variable 'key'",msg)
        self.assertNotIn("'used'",msg)
        self.compile('int f(void){int x __attribute__((cold));return 0;}',[],False)
        self.compile('struct EmptyTail{int x; ;};_Static_assert(sizeof(struct EmptyTail)==1,"size");',[])

    def test_must_check_result_diagnostics(self):
        decl=('static inline __attribute__((__warn_unused_result__)) int check(int n){return n;}'
              'void * __attribute__((warn_unused_result)) get_ptr(void);')
        for stmt in ['check(1);','(void)check(1);','get_ptr();','check(1),x++;',
                     'x?check(1):check(2);','({check(1);});','({check(1);x;});',
                     'for(check(1);x;check(2))break;']:
            src=decl+'int f(int x){'+stmt+'return x;}'
            self.assertIn('unused-result',self.compile(src,['-Werror=unused-result'],False))
            self.compile(src,['-Wno-unused-result','-Werror'])
        self.compile(decl+'int f(int x){if(check(x))x=check(1);return ({check(x);});}',
                     ['-Wall','-Werror'])
        self.compile('void f(void) __attribute__((warn_unused_result));',[],False)

    def test_static_inline_printk_contract(self):
        decl=('static inline __attribute__((__gnu_inline__,__unused__,__no_instrument_function__)) '
              '__attribute__((__format__(printf,1,2))) __attribute__((__cold__)) '
              'void early_printk(const char *s,...){puts(s);}')
        self.compile(decl+'void f(void){early_printk("%s","ok");}', ['-Wall','-Werror'])
        self.assertIn('mismatch',self.compile(decl+'void f(void){early_printk("%s",3);}',
                                            ['-Wall','-Werror'],False))

    def test_noreturn_and_cold_contracts(self):
        decl='void fatal(void) __attribute__((__noreturn__)) __attribute__((__cold__));'
        self.compile(decl+'void fatal(void){__builtin_trap();} int run(void){fatal();}',
                     ['-Wall','-Werror'])
        code=(self.path/'unit.s').read_text()
        self.assertLess(code.index('fn_run:'),code.index('fn_fatal:'))
        self.assertIn('trap #-1',code[code.index('call fn_fatal'):code.index('fn_fatal:')])
        for body in ['return;','int n=1;']:
            self.assertIn('noreturn',self.compile(decl+'void fatal(void){'+body+'}',[],False))
        self.compile('__attribute__((cold)) int data;',[],False)
        self.compile('__attribute__((unknown)) int f(void);',[],False)

    def test_noreturn_infinite_loop_exits(self):
        decl='__attribute__((noreturn)) void stop(int n){'
        for body in ('while(1){}','do {continue;} while(1);',
                     'for(;;){while(n){break;}}','while(1){switch(n){case 1:break;}}'):
            self.compile(decl+body+'}',[])
        for body in ('while(n){}','while(0){}','for(;n;){}',
                     'for(;;){if(n)break;}','do {break;}while(1);',
                     'while(1){if(n)goto out;}out:n++;'):
            self.assertIn('noreturn',self.compile(decl+body+'}',[],False))

    def test_do_while_requires_a_path_to_the_condition(self):
        for body in ('return x;', '__builtin_trap();', 'do {__builtin_trap();} while(0);'):
            self.compile('int f(int x){do {'+body+'} while(x);}', ['-Werror=return-type'])
        for body in ('if(x)break;return x;', 'if(x)continue;return x;',
                     'switch(x){case 1:continue;default:return x;}', 'if(x)return x;'):
            self.compile('int f(int x){do {'+body+'} while(0);}', ['-Werror=return-type'],False)

    def test_switch_return_paths(self):
        self.compile('int f(int x){switch(x){case 1:return 7;default:return x;}}',
                     ['-Werror=return-type'])
        for body in ('case 1:return 7;', 'case 0:break;default:return x;',
                     'case 1:return 7;default:;', 'case 0:if(x)break;default:return x;'):
            self.compile('int f(int x){switch(x){'+body+'}}',['-Werror=return-type'],False)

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
    def test_checksyscalls_unused_macros(self):
        base=[str(ROOT/'tools/k3-linux-cc'),'-E','-xc','-','-Wunused-macros','-Werror']
        source='#define UNREFERENCED_SYSCALL 1\n'
        rejected=subprocess.run(base,input=source,text=True,capture_output=True)
        self.assertNotEqual(rejected.returncode,0)
        self.assertIn('UNREFERENCED_SYSCALL',rejected.stderr)
        accepted=subprocess.run(base+['-Wno-unused-macros'],input=source,text=True,capture_output=True)
        self.assertEqual(accepted.returncode,0,accepted.stderr)
        self.assertNotIn('UNREFERENCED_SYSCALL',accepted.stderr)
    def test_driver_diagnostics_and_preprocessor_undef(self):
        out=self.path/'unit.o';out.write_bytes(b'preserved')
        result=subprocess.run([str(ROOT/'tools/k3-linux-cc'),'-c','-Wall','-Werror','-xc','-','-o',str(out)],input='int f(void){int unused;return 42;}',text=True,capture_output=True)
        self.assertNotEqual(result.returncode,0);self.assertIn('[-Werror=unused-variable]',result.stderr);self.assertEqual(out.read_bytes(),b'preserved')
        result=subprocess.run([str(ROOT/'tools/k3-linux-cc'),'-E','-Wundef','-Werror','-xc','-'],input='#if UNKNOWN_NATIVE_MACRO\n#endif\n',text=True,capture_output=True)
        self.assertNotEqual(result.returncode,0);self.assertIn('UNKNOWN_NATIVE_MACRO',result.stderr)
        result=subprocess.run([str(ROOT/'tools/k3-linux-cc'),'-c','-Werror=date-time','-xc','-','-o',str(out)],input='const char *stamp=__DATE__;',text=True,capture_output=True)
        self.assertNotEqual(result.returncode,0);self.assertIn('__DATE__',result.stderr);self.assertEqual(out.read_bytes(),b'preserved')
if __name__=='__main__':unittest.main(verbosity=2)
