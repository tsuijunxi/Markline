#!/usr/bin/env python3
#
#  verify_native.py
#  Markline
#
#  Created by tsuijunxi on 12/20/2026.
#  Copyright © 2026 tsuijunxi. All rights reserved.
#

"""Verify device ELF libraries; host .node tests are a separate gate."""
import argparse
import json
import tarfile
import tempfile
import zipfile
from pathlib import Path
import re
import subprocess


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--readelf', required=True)
    parser.add_argument('--bridge', type=Path)
    parser.add_argument('--engine', type=Path)
    parser.add_argument('--har', type=Path, help='Verify libraries inside the actual HAR')
    parser.add_argument('--hap', type=Path, help='Also verify license resources in a consuming HAP')
    parser.add_argument('--release', action='store_true', help='Reject debug HAR metadata')
    parser.add_argument('--machine', default='AArch64')
    args = parser.parse_args()
    if args.hap and not args.har:
        parser.error('--hap requires --har')
    if bool(args.har) == bool(args.bridge or args.engine):
        parser.error('Use --har or --bridge (with optional separate --engine)')
    if not args.har and not args.bridge:
        parser.error('--bridge is required without --har')
    # Read named members only: no archive paths are extracted to the filesystem.
    with tempfile.TemporaryDirectory(prefix='markline-har-check-') as directory:
        if args.har:
            with tarfile.open(args.har) as archive:
                names = set(archive.getnames())
                prefix = 'package/libs/arm64-v8a/'
                required = ['package/LICENSE', 'package/Index.d.ets', 'package/ets/modules.abc',
                            'package/types/libmarkline/Index.d.ts',
                            prefix + 'libmarkline.so',
                            prefix + 'libc++_shared.so']
                if any(name not in names for name in required):
                    raise RuntimeError('Incomplete HAR: ' + str(set(required) - names))
                expected_license = Path(__file__).resolve().parents[1] / 'LICENSE'
                expected_text = expected_license.read_bytes()
                if archive.extractfile('package/LICENSE').read() != expected_text:
                    raise RuntimeError('HAR license texts differ from the module license file')
                runtime_licenses = [name for name in names if name.endswith('/rawfile/markline/LICENSE')]
                if len(runtime_licenses) != 1 or archive.extractfile(runtime_licenses[0]).read() != expected_text:
                    raise RuntimeError('HAR is missing the complete runtime license resource')
                if any(name.endswith(('.p12', '.pfx', '.keystore', '.cer')) for name in names):
                    raise RuntimeError('Signing material must not be bundled in the HAR')
                metadata = json.load(archive.extractfile('package/oh-package.json5'))
                if args.release and metadata.get('metadata', {}).get('debug', True):
                    raise RuntimeError('Expected release HAR metadata')
                libraries = [('bridge', 'libmarkline.so')]
                if prefix + 'libmarkline_ffi.so' in names:
                    libraries.append(('engine', 'libmarkline_ffi.so'))
                for field, name in libraries:
                    target = Path(directory) / name
                    target.write_bytes(archive.extractfile(prefix + name).read())
                    setattr(args, field, target)
            print('HAR verified: licenses, public declarations, bytecode, native runtime and C++ runtime')
            if args.hap:
                with zipfile.ZipFile(args.hap) as app:
                    if app.read('resources/rawfile/markline/LICENSE') != expected_text:
                        raise RuntimeError('HAP license resource differs from its HAR')
                print('HAP verified: complete portable license resource')
        verify_elf(args)


def verify_elf(args):

    def read(library, option):
        return subprocess.run([args.readelf, option, '--wide', str(library)],
                              check=True, capture_output=True, text=True).stdout

    dependencies = {}
    for library in ([args.bridge, args.engine] if args.engine else [args.bridge]):
        header = read(library, '--file-header')
        if not re.search(r'Machine:\s*' + re.escape(args.machine) + r'\s*$', header, re.M):
            raise RuntimeError(f'{library.name}: wrong target machine')
        dynamic = read(library, '--dynamic')
        names = re.findall(r'\(NEEDED\).*?\[([^]]+)\]', dynamic)
        if any('/' in name or '\\' in name for name in names):
            raise RuntimeError(f'{library.name}: build-directory path in DT_NEEDED: {names}')
        soname = re.search(r'\(SONAME\).*?\[([^]]+)\]', dynamic)
        if soname is None or soname.group(1) != library.name:
            raise RuntimeError(f'{library.name}: missing or incorrect SONAME')
        dependencies[library.name] = names
    if args.engine and args.engine.name not in dependencies[args.bridge.name]:
        raise RuntimeError('Bridge does not depend on the packaged engine')
    if 'libace_napi.z.so' not in dependencies[args.bridge.name]:
        raise RuntimeError('Bridge does not reference the target Native API runtime')
    if args.engine is None:
        required = {'libnative_drawing.so', 'libace_ndk.z.so'}
        if required - set(dependencies[args.bridge.name]):
            raise RuntimeError('Native Drawing/ArkUI dependency missing')
        if 'libmarkline_ffi.so' in dependencies[args.bridge.name]:
            raise RuntimeError('Unpackaged separate engine dependency')
    header = Path(__file__).resolve().parents[2] / 'common/markline.h'
    expected = set(re.findall(r'MARKLINE_API\s+[^;]*?\b(markline_\w+)\(', (header.read_text() + header.with_name('markline_custom_element.h').read_text())))
    actual = set(re.findall(r'\b(markline_\w+)\b', read(args.engine or args.bridge, '--dyn-syms')))
    if expected - actual:
        raise RuntimeError(f'Missing C ABI exports: {sorted(expected - actual)}')
    print(f'Device ELF verified: {args.machine}; {len(expected)} C API exports; stable SONAME/dependencies')
    print('This does not verify installation, ArkUI, or target execution.')


if __name__ == '__main__':
    main()
