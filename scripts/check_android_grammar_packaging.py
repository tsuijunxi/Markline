#!/usr/bin/env python3
"""Verify that a lazy-grammar Android AAR packages every language without eager linkage."""
import argparse
import re
import subprocess
import tempfile
import zipfile
from pathlib import Path

LANGUAGES = ("json", "javascript", "typescript", "python", "c", "cpp")


def check(archive, readelf):
    with zipfile.ZipFile(archive) as aar, tempfile.TemporaryDirectory() as tmp:
        library = Path(tmp) / "library.so"
        abis = [name.split("/")[1] for name in aar.namelist()
                if re.fullmatch(r"jni/[^/]+/libmarkline\.so", name)]
        if not abis:
            raise ValueError("No Markline JNI library in AAR")
        for abi in abis:
            prefix = f"jni/{abi}/"
            library.write_bytes(aar.read(prefix + "libmarkline.so"))
            dynamic = subprocess.check_output([readelf, "-dW", library], text=True)
            if any("NEEDED" in line and "libmarkline_ts_" in line for line in dynamic.splitlines()):
                raise ValueError(f"{abi} links a grammar at startup")
            for language in LANGUAGES:
                library.write_bytes(aar.read(prefix + f"libmarkline_ts_{language}.so"))
                symbols = subprocess.check_output([readelf, "--dyn-syms", "-W", library], text=True)
                if not re.search(rf"\bFUNC\s+GLOBAL\s+DEFAULT\s+\d+\s+tree_sitter_{language}$", symbols, re.M):
                    raise ValueError(f"{abi} missing public grammar factory for {language}")
            print(f"PASS {abi}: {len(LANGUAGES)} grammar factories, no eager dependencies")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("aar", type=Path)
    parser.add_argument("--readelf", default="llvm-readelf", help="Path to NDK llvm-readelf")
    args = parser.parse_args()
    check(args.aar, args.readelf)
