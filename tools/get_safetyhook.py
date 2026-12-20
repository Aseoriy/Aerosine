"""Prepare the same pinned vehicle audio sources as the Windows build."""

import hashlib
from pathlib import Path
import re
import sys
import urllib.request
import zipfile


def prepare(archive, dest):
    script = Path(__file__).with_suffix(".cmd").read_text(encoding="utf-8")
    pin = dict(re.findall(r'set "AUDIO_(URL|HASH)=([^"]+)"', script))
    dest.mkdir(parents=True, exist_ok=True)
    if not archive.is_file():
        archive = dest / "safetyhook.zip"
        if not archive.is_file():
            with urllib.request.urlopen(pin["URL"], timeout=60) as response:
                data = response.read()
            if hashlib.sha256(data).hexdigest() != pin["HASH"]:
                sys.exit("SafetyHook download hash mismatch")
            archive.write_bytes(data)
    if hashlib.sha256(archive.read_bytes()).hexdigest() != pin["HASH"]:
        sys.exit(f"SafetyHook archive hash mismatch in {archive}")
    with zipfile.ZipFile(archive) as source:
        for name in ("safetyhook.hpp", "safetyhook.cpp", "Zydis.c", "Zydis.h"):
            (dest / name).write_bytes(source.read(name))


if __name__ == "__main__":
    prepare(Path(sys.argv[1]), Path(sys.argv[2]))
