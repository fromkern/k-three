#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Compiler staging respects host TMPDIR and preserves outputs on failure."""
from pathlib import Path
import os,subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[1]
CC=os.environ.get('K3CC',str(ROOT/'build/k3cc'))
class CompilerScratch(unittest.TestCase):
    def test_explicit_scratch_and_semantic_failure_cleanup(self):
        with tempfile.TemporaryDirectory(prefix='k3-scratch-') as directory:
            work=Path(directory);scratch=work/'scratch with spaces';scratch.mkdir()
            source=work/'probe.c';output=work/'probe.s'
            # Repeated function stages plus nested GNU expression stages.
            text='int first(void){return ({int x=21;({x*2;});});}\n'
            for i in range(32):text+=f'int f{i}(void){{return first();}}\n'
            text+='int main(void){return f31();}'
            source.write_text(text);env=dict(os.environ,TMPDIR=str(scratch))
            p=subprocess.run([CC,str(source),'-o',str(output)],env=env,capture_output=True,text=True,timeout=60)
            self.assertEqual(p.returncode,0,p.stderr);self.assertIn('fn_main:',output.read_text());self.assertEqual(list(scratch.iterdir()),[])
            output.write_text('preserve');source.write_text('int main(void){return missing;}')
            p=subprocess.run([CC,str(source),'-o',str(output)],env=env,capture_output=True,text=True,timeout=60)
            self.assertNotEqual(p.returncode,0);self.assertIn('undeclared variable',p.stderr)
            self.assertEqual(output.read_text(),'preserve');self.assertEqual(list(scratch.iterdir()),[])
    def test_invalid_explicit_directory_does_not_fallback(self):
        with tempfile.TemporaryDirectory(prefix='k3-scratch-invalid-') as directory:
            work=Path(directory);source=work/'probe.c';output=work/'probe.s'
            source.write_text('int main(void){return 42;}');output.write_text('preserve')
            for scratch in [work/'missing',source]:
                env=dict(os.environ,TMPDIR=str(scratch))
                p=subprocess.run([CC,str(source),'-o',str(output)],env=env,capture_output=True,text=True,timeout=60)
                self.assertNotEqual(p.returncode,0);self.assertIn('cannot stage assembly output:',p.stderr)
                self.assertEqual(output.read_text(),'preserve')
if __name__=='__main__':unittest.main(verbosity=2)
