#!/usr/bin/env python3
"""Pinned formatter policy: clang-format 18; unavailable tool is a failed gate."""
import pathlib,subprocess,sys
root=pathlib.Path(__file__).resolve().parents[1]
check='--check' in sys.argv
exe=next((a for a in sys.argv[1:] if a!='--check'),'clang-format-18')
try:
 version=subprocess.check_output([exe,'--version'],text=True)
 if 'version 18.' not in version: raise RuntimeError('Requires clang-format 18: '+version)
 files=[str(p) for directory in ['include','src','samples','templates','benchmarks','tests','tools'] for p in (root/directory).rglob('*') if p.suffix in ['.cpp','.hpp']]
 sys.exit(subprocess.call([exe,*(['--dry-run','--Werror'] if check else ['-i']),*files]))
except (OSError,RuntimeError) as error:
 print('BLOCKED:',error,file=sys.stderr);sys.exit(2)
