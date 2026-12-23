#!/usr/bin/env python3
#
#  check_android_debug_isolation.py
#  Markline
#
#  Created by tsuijunxi on 12/19/2026.
#  Copyright © 2026 tsuijunxi. All rights reserved.
#

"""Check packaged Debug/Release diagnostics, including an AAR without R8."""
import argparse
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
EXPORTS = (
    'MarklineEngine_nNativeHandleTelemetry',
    'nActiveBuilderHandleCount',
    'nActiveDocumentHandleCount',
    'MarklineJniGlyphBenchmarkTest_nJniStats',
)
CLASSES = (
    ('com.tsuijunxi.markline.native_.utils.Logger', r'invoke\w+.*android/util/Log'),
    ('com.tsuijunxi.markline.native_.runtime.DocumentBuildSession$Companion',
     r'invoke\w+.*nActive(?:Builder|Document)HandleCount'),
    ('com.tsuijunxi.markline.api.MarklineEngine', r'invoke\w+.*nNativeHandleTelemetry'),
    ('com.tsuijunxi.markline.api.MarklineDocument', r'invoke\w+.*SamplePaintDiagnostics'),
    ('com.tsuijunxi.markline.api.MarklinePlaybackView', r'invoke\w+.*SamplePaintDiagnostics'),
)
ABIS = {'armeabi-v7a', 'arm64-v8a', 'x86', 'x86_64'}


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--library-build', type=Path, default=ROOT / 'src/adapter/android/markline/build')
    parser.add_argument('--sample-build', type=Path, default=ROOT / 'sample/android/app/build')
    parser.add_argument('--sdk', type=Path, default=os.environ.get('ANDROID_HOME') or os.environ.get('ANDROID_SDK_ROOT'))
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    require(args.sdk is not None, 'Set ANDROID_HOME or ANDROID_SDK_ROOT, or pass --sdk')
    nm_candidates = list((args.sdk / 'ndk/21.3.6528147/toolchains/llvm/prebuilt').glob('*/bin/llvm-nm'))
    require(len(nm_candidates) == 1, 'Expected the pinned NDK llvm-nm in the Android SDK')
    javap = str(Path(os.environ['JAVA_HOME']) / 'bin/javap') if os.environ.get('JAVA_HOME') else shutil.which('javap')
    require(javap is not None, 'javap is required')
    report = {}
    with tempfile.TemporaryDirectory(prefix='markline-debug-isolation-') as directory:
        temp = Path(directory)
        for variant in ('debug', 'release'):
            debug = variant == 'debug'
            result = {'native': {}, 'bytecode': {}, 'sample': {}}
            aar = args.library_build / f'outputs/aar/markline-{variant}.aar'
            with zipfile.ZipFile(aar) as archive:
                libraries = [n for n in archive.namelist() if re.fullmatch(r'jni/[^/]+/libmarkline.so', n)]
                require({n.split('/')[1] for n in libraries} == ABIS, f'{variant}: incomplete packaged ABIs')
                for name in libraries:
                    target = temp / f'{variant}-{name.split("/")[1]}.so'
                    target.write_bytes(archive.read(name))
                    symbols = subprocess.check_output([str(nm_candidates[0]), '-D', '--defined-only', str(target)], text=True)
                    exports = {name: name in symbols for name in EXPORTS}
                    require(all(v == debug for v in exports.values()), f'{variant}/{name}: diagnostic export mismatch: {exports}')
                    require('MarklineEngine_nInit' in symbols, f'{variant}/{name}: functional JNI missing')
                    result['native'][name.split('/')[1]] = exports
                jar = temp / f'{variant}.jar'
                jar.write_bytes(archive.read('classes.jar'))
            for name, pattern in CLASSES:
                code = subprocess.check_output([javap, '-c', '-p', '-classpath', str(jar), name], text=True)
                calls = bool(re.search(pattern, code))
                require(calls == debug, f'{variant}/{name}: diagnostic calls mismatch')
                result['bytecode'][name] = {'diagnosticCalls': calls}
            apks = list((args.sample_build / f'outputs/apk/{variant}').glob('*.apk'))
            require(len(apks) == 1, f'{variant}: expected one sample APK')
            with zipfile.ZipFile(apks[0]) as archive:
                dex = b''.join(archive.read(n) for n in archive.namelist() if re.fullmatch(r'classes\d*\.dex', n))
                require(bool(dex), f'{variant}: sample DEX missing')
                for marker in ('check %.3f', 'paragraph %.2f', '%d samples'):
                    present = marker.encode() in dex
                    require(present == debug, f'{variant}: profiling UI marker mismatch: {marker}')
                    result['sample'][marker] = present
            report[variant] = result
    if args.output:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(json.dumps(report, indent=2) + '\n')
    print('PASS: Debug diagnostics retained; Release test JNI, logger calls and profiling UI isolated (four ABIs).')


if __name__ == '__main__':
    main()
