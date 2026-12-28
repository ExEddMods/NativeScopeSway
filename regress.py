"""Read local PE samples into memory for the extended tests."""

import re
import struct
import subprocess
import sys
from pathlib import Path


def code_section(path):
    with path.open("rb") as stream:
        stream.seek(60)
        stream.seek(int.from_bytes(stream.read(4), "little"))
        header = stream.read(24)
        stream.seek(int.from_bytes(header[20:22], "little"), 1)
        for _ in range(int.from_bytes(header[6:8], "little")):
            name, _, rva, size, start = struct.unpack_from("<8sIIII", stream.read(40))
            if name.rstrip(b"\0") == b".text":
                stream.seek(start)
                return rva, stream.read(size)
    raise ValueError(f"Missing .text section in {path}")


base = Path(__file__).resolve().parent
game = Path(sys.argv[1]).resolve()
plugins = game / "Data/F4SE/Plugins"
images = {
    "game": code_section(game / "Fallout4.exe"),
    "tts": code_section(plugins / "TrueThroughScope.dll"),
    "mwb": code_section(plugins / "MWB.dll"),
}
samples = []
pattern = r"\{\s*([^,]+),\s*0x([0-9a-f]+),"
for module, offset in re.findall(pattern, (base / "sites.inc").read_text()):
    start, data = images[module.split(":")[-1].strip()]
    index = int(offset, 16) - start
    assert 0 <= index <= len(data) - 12
    samples.append(data[index:index + 12].hex())

assert len(samples) == 34
subprocess.run([base / "tests.exe"], input="".join(samples).encode(), cwd=base, check=True)
subprocess.run([base / "profiletest.exe", plugins], cwd=base, check=True)
