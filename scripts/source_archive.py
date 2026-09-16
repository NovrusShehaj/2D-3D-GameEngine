#!/usr/bin/env python3
"""Build a candidate source archive from explicit authored roots (no Git mutation)."""
import pathlib, tarfile
root=pathlib.Path(__file__).resolve().parents[1]
output=root/'build/GameEngine-0.1.0-source.tar.gz'
roots=['CMakeLists.txt','CMakePresets.json','README.md','.gitignore','.clang-format','include','src','samples','benchmarks','cmake','tests','scripts','docs','.github']
with tarfile.open(output,'w:gz') as archive:
 for item in roots:
  path=root/item
  files=sorted(path.rglob('*')) if path.is_dir() else [path]
  for file in files:
   if file.is_file() and file.suffix not in ['.pyc','.log'] and '__pycache__' not in file.parts:
    archive.add(file,arcname='GameEngine-0.1.0/'+str(file.relative_to(root)),recursive=False)
print(output)
