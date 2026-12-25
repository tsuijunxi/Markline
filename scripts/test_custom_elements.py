#!/usr/bin/env python3
"""Small C++14 contract gate; no UI runtime or third-party font build needed."""
from pathlib import Path
import os
import shlex
import subprocess
import tempfile

root = Path(__file__).resolve().parent.parent
manifest = (root / 'config/markline_production_files.txt').read_text().splitlines()
includes = sorted({str(root / Path(name).parent) for name in manifest} | {str(root / 'src/base')})
compiler = shlex.split(os.environ.get('CXX', 'c++'))
flags = ['-std=c++14', '-O2', '-UNDEBUG', '-pthread']
if os.uname().sysname == 'Darwin':
    flags += ['-isysroot', subprocess.check_output(['xcrun', '--sdk', 'macosx', '--show-sdk-path'], text=True).strip()]
for directory in includes:
    flags += ['-I', directory]
with tempfile.TemporaryDirectory(prefix='markline-custom-element-') as temporary:
    binary = str(Path(temporary) / 'registry-test')
    sources = ['scripts/tests/custom_element_registry_test.cpp', 'src/base/core/CustomElement.cpp', 'src/base/core/CustomElementRegistry.cpp']
    subprocess.run(compiler + flags + [str(root / name) for name in sources] + ['-o', binary], check=True)
    subprocess.run([binary], check=True)
